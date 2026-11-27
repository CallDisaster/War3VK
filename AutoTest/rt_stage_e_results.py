"""Collect the stage E film fixture evidence from a named group of runs."""
import argparse
import hashlib
import json
import os
from pathlib import Path
from statistics import median
import subprocess
import sys

import numpy as np
from PIL import Image
from rt_stage_e import ART, FILM, TERMS, compare_png, rows, read, write


def term_spikes(path,extra_owner=None):
    with np.load(path) as data:
        own=data["owner"]
        if extra_owner is not None:own &= extra_owner
        lum=data["skySpecular"].astype("f4") @ np.array([.2126,.7152,.0722],"f4")
    middle=lum[1:-1,1:-1]
    neighbors=[]
    interior=own[1:-1,1:-1].copy()
    for y in range(3):
        for x in range(3):
            if (y,x)==(1,1):continue
            h,w=middle.shape
            neighbors.append(lum[y:y+h,x:x+w])
            interior &= own[y:y+h,x:x+w]
    reference=np.median(np.stack(neighbors),axis=0)
    return dict(eligible=int(interior.sum()),isolated=int(np.count_nonzero(interior & (middle>.01) & (middle>4*reference))),
                p99_linear=float(np.percentile(middle[interior],99)))


def view_cost(folder):
    timing=rows(folder/"capture/rt_film_timing.jsonl")
    times=rows(folder/"capture/fixture.jsonl")
    # Last two captured views give two actual consecutive intervals.
    steady=timing[-2:]
    if len(steady)!=2:raise ValueError("incomplete timing")
    def timing_stat(name,field):
        return median(row["passes"][name][field] for row in steady)
    result=dict(wall_ms=median(row["wall_ms"] for row in times[-2:]),
                process_cpu_ms=median(row["process_cpu_ms"] for row in times[-2:]),
                gpu_ms=timing_stat("frame","gpu_ms"),
                peak_logical=max(row["local_logical_bytes"] for row in timing),
                peak_reserved=max(row["local_reserved_bytes"] for row in timing))
    if (folder/"capture/rt_direct_budget.jsonl").is_file():
        budget=rows(folder/"capture/rt_direct_budget.jsonl")
        result.update(peak_logical=max(row["used_peak"] for row in budget), peak_reserved=max(row["reserved_peak"] for row in budget))
        for name in ("direct_scene","sky_capture","disc_probe","direct_rays","direct_restore","direct_protected_post"):
            result[name]={f:timing_stat(name,f) for f in ("gpu_ms","cpu_ms")}
    return result


def same_sky(paths):
    results={}
    for label,p in paths.items():
        with np.load(p) as sky:
            results[label]=hashlib.sha256(sky["linear"].tobytes()).hexdigest()
    return dict(sha256=results,identical=len(set(results.values()))==1)


def compare_frozen(production,frozen):
    checks={}
    for frame in (1900,2700,3053,3480):
        before=production/str(frame)
        after=frozen/str(frame)
        rgb=compare_png(before/"capture/frame_000001.png",after/"capture/frame_000001.png")
        with np.load(before/"terms.npz") as old,np.load(after/"terms.npz") as new:
            changed={key:int(np.count_nonzero(old[key]!=new[key])) for key in old}
        sky=same_sky({"measured":before/"environment.npz","frozen":after/"environment.npz"})
        checks[frame]={"picture":rgb,"changed_fp16_components":changed,"sky_identical":sky["identical"]}
        if any(changed.values()) or not sky["identical"]:raise ValueError(f"frozen transport changed: {checks[frame]}")
    return checks


def check_final_controls(path):
    checks={}
    for case,frame in (("warm-3480",3480),("gain",1900)):
        current=path(case)/str(frame)/"candidate"
        base=path("film")/str(frame)
        measured={}
        with np.load(base/"terms.npz") as old,np.load(current/"terms.npz") as new:
            if not np.array_equal(new["owner"],old["owner"]):raise ValueError("ownership changed in "+case)
            for term in TERMS:
                factor={"skyDiffuse":8.0,"skySpecular":.5}.get(term,1.) if case=="gain" else 1.
                expected=np.asarray(old[term],dtype="f4")*factor
                actual=np.asarray(new[term],dtype="f4")
                error=np.abs(expected-actual)
                measured[term]={"expected_gain":factor,"mean_absolute_error":float(error.mean()),
                                "changed_components":int(np.count_nonzero(error)),"max_error":float(error.max())}
                # Half-precision shader outputs round before and after reconstruction.
                tolerance=np.maximum(2e-6,0.002*np.abs(expected))
                if np.any(error>tolerance):raise ValueError(f"{case}/{term}: {measured[term]}")
                if factor==1 and np.any(error):raise ValueError(f"{case}/{term} changed at unity gain")
        measured["sky"]=same_sky({"production":base/"environment.npz","current":current/"environment.npz"})
        if not measured["sky"]["identical"]:raise ValueError("directional image changed in "+case)
        checks[case]=measured
    return checks


def radiance_summary(production,reference):
    result={}
    for frame in (1900,2700,3053,3480):
        folder=production/str(frame)
        with np.load(folder/"terms.npz") as archive:
            owner=archive["owner"]
            rgb=sum(archive[k][owner].astype("f4") for k in TERMS)
        peak=rgb.max(axis=1)
        a,b=[np.asarray(Image.open(root/str(frame)/"capture/frame_000001.png").convert("RGB"),dtype="i2") for root in (production,reference)]
        codes=np.abs(a-b)[owner]
        with np.load(folder/"environment.npz") as archive:
            env=archive["linear"][:,:,:3].astype("f4")
        lum=env @ np.array([.2126,.7152,.0722],"f4")
        z=(np.arange(256)+.5)/128-1
        band=lum[(z>np.sin(np.deg2rad(-3))) & (z<np.sin(np.deg2rad(12)))]
        az=int(np.argmax(band.mean(axis=0)))
        bins=np.arange(az-32,az+32)%512
        result[frame]=dict(pixels=len(peak),linear_max=float(peak.max()),peak_median=float(np.median(peak)),
            above_one=int((peak>1).sum()),below_first_srgb_code=int((peak<.5/(255*12.92)).sum()),
            sky_rgb=env.mean((0,1)).tolist(),horizon_ratio=float(band[:,bins].mean()/band[:,(bins+256)%512].mean()),
            display_mae=float(codes.mean()),display_p95=float(np.percentile(codes,95)),display_max=int(codes.max()))
    return result


def motion_bounds(files):
    # Jensen's inequality: any reconstruction preserving each tile's luminance
    # sum still has to account for the absolute change of those sums.
    sizes=(1,2,4,8,16,32,64)
    result={s:[] for s in sizes}
    previous=None
    for p in files:
        with Image.open(p) as image:
            frame=np.asarray(image.convert("L"),dtype="i4")[83:880]
        frame=frame[int(len(frame)*.45):]
        if previous is not None:
            delta=frame-previous
            for size in sizes:
                tiles=np.add.reduceat(np.add.reduceat(delta,np.arange(0,len(delta),size),axis=0),
                                      np.arange(0,delta.shape[1],size),axis=1)
                result[size].append(float(np.abs(tiles).sum()/delta.size))
        previous=frame
    return {s:sum(v)/len(v) for s,v in result.items()}


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--prefix",default="",help="prefix prepended to run names")
    args=parser.parse_args()
    if args.prefix and Path(args.prefix).name!=args.prefix:raise ValueError("run prefix must be a filename")
    def path(name):return ART/(args.prefix+name)
    out=path("measurements")
    out.mkdir(exist_ok=True)
    write(out/"final-controls.json",check_final_controls(path))
    if (path("frozen-film")/"3480/terms.npz").exists():
        write(out/"frozen-comparison.json",compare_frozen(path("film"),path("frozen-film")))
    write(out/"radiance.json",radiance_summary(path("film"),path("dense")))
    specs={}
    for f in (1900,2700):
        specs[f]={label:term_spikes(folder/"terms.npz") for label,folder in (
            ("D2",path("spec"+str(f))/str(f)/"candidate"),("E",path("film")/str(f)))}
    write(out/"specular.json",specs)
    set_only={}
    for f in (1900,2700):
        mask_path=path("migration")/str(f)/"owner.npz"
        if not mask_path.exists() and not args.prefix:
            mask_path=path("pictures")/str(f)/"terms.npz"
        with np.load(mask_path) as matte:
            set_only[f]={label:term_spikes(folder/"terms.npz",matte["owner"]) for label,folder in (
                ("D2",path("spec"+str(f))/str(f)/"candidate"),("E",path("film")/str(f)))}
    write(out/"specular-set.json",set_only)
    sky=same_sky(dict(A=path("film")/"2700/environment.npz",B=path("reflected")/"2700/candidate/environment.npz",
                      M=path("matte")/"2700/candidate/environment.npz"))
    write(out/"sky-views.json",sky)
    # M's authored matte is a saturated green sentinel. Give it its own denominator;
    # the rest of the image includes cloud, sky and borrowed native colour.
    ma=path("matte")/"2700/candidate"
    with np.load(ma/"terms.npz") as archive:owner=archive["owner"]
    with Image.open(ma/"capture/frame_000001.png") as pic:a=np.asarray(pic.convert("RGB"))
    with Image.open(path("migration")/"2700-D2/capture/frame_000001.png") as pic:b=np.asarray(pic.convert("RGB"))
    ref=b.astype("i2")
    protected=(ref[:,:,1]>2*(np.maximum(ref[:,:,0],ref[:,:,2])+5)) & (ref[:,:,1]>40)
    write(out/"matte.json",dict(matte=int(protected.sum()),assigned_to_transport=int((owner&protected).sum()),
                                  differing=int(np.any(a[protected]!=b[protected],axis=1).sum())))
    costs={}
    for f in (1900,2700,3480):
        for view in ("M","B"):
            k=f"{f}-{view}"
            by_term={t:view_cost(path("budget")/(k+"-"+t)) for t in ("off","all","sun","fires","skyDiffuse","skySpecular","bounce","emission")}
            final=path("final-budget")/(k+"-all")
            if final.is_dir():
                by_term["two_warmup_all"]=by_term["all"]
                by_term["all"]=view_cost(final)
            off,lit=by_term["off"],by_term["all"]
            costs[k]=dict(by_term=by_term,added_wall_ms=lit["wall_ms"]-off["wall_ms"],
                          added_gpu_ms=lit["gpu_ms"]-off["gpu_ms"],added_process_cpu_ms=lit["process_cpu_ms"]-off["process_cpu_ms"],
                          added_logical=lit["peak_logical"]-off["peak_logical"],added_reserved=lit["peak_reserved"]-off["peak_reserved"])
    write(out/"budget.json",costs)
    throughput={}
    for term,counter in (("shadowCost","shadow"),("nearestCost","nearest")):
        p=path("budget")/("2700-M-"+term)
        counts=read(p/"rays.json")
        time=rows(p/"capture/rt_film_timing.jsonl")[-1]["passes"]["direct_rays"]["gpu_ms"]
        throughput[term]=dict(**counts,dispatch_ms=time,million_rays_s=counts[counter]/(time*1000))
    write(out/"throughput.json",throughput)
    # Use the film author's script over the join, including pair 48/49.
    import tempfile
    for label,tag in (("shore-96","shore-"),("shore-author-96","shore-author-"),("shore-no-flicker-96","shore-steady-"),("shore-unfiltered-96","unfiltered-")):
        if tag!="shore-" and not (path(tag+"b")/"shimmer.txt").exists():continue
        with tempfile.TemporaryDirectory(dir=out) as tmp:
            for i in range(96):
                p=path(tag+("a" if i<48 else "b"))/"window/capture"/f"frame_{i%48+1:06}.png"
                os.link(p,Path(tmp)/f"{i:06}.png")
            result=subprocess.run([sys.executable,"-B",str(FILM/"shimmer.py"),tmp],check=True,capture_output=True,text=True)
            (out/(label+".txt")).write_text(result.stdout)
            if label=="shore-96":write(out/"motion-bounds.json",motion_bounds(sorted(Path(tmp).glob("*.png"))))
    if not sky["identical"]:raise ValueError("A/M/B linear environments differ")
    matte=read(out/"matte.json")
    if not matte["matte"] or matte["assigned_to_transport"] or matte["differing"]:
        raise ValueError(f"protected film matte changed: {matte}")
    print(out)


if __name__=="__main__":main()
