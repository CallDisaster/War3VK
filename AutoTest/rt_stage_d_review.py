"""Reproduce the Stage D no-game comparisons, render budget and owner contact sheet."""
import argparse
import hashlib
import json
import subprocess
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont
from rt_stage_d import ART, ROOT, checked_name

FRAMES = (1900,2700,3053,3480)
TAKE = {1900:0,2700:1,3053:1,3480:2}
FROZEN = ROOT/"AutoTest/artifacts/rt_stage_c/accepted-host/warvk-d3d9-host-dev.exe"
FILM = Path("E:/Work/War3MapDev/GurreLieder_Showcase/film")


def require(ok,reason):
    if not ok:raise ValueError(reason)


def rows(path):
    return [json.loads(s) for s in path.read_text().splitlines()]


def image(folder,index=1):
    return np.array(Image.open(folder/"capture"/f"frame_{index:06d}.png").convert("RGB"))


def terms(folder,w=320,h=192,index=0):
    file=sorted(folder.glob("terms_*.rgba16f"),key=lambda f:int(f.stem.split("_")[1]))[index]
    data=np.fromfile(file,dtype="<f2").reshape(h,w,4).astype("f4")
    require(np.isfinite(data).all(),"nonfinite lighting term")
    return data


def lighting_controls(path):
    clear=terms(path("control-clear"));block=terms(path("control-block"))
    # Top-down left-handed camera at z=12. Project the ray from the floor to the
    # light at (-4,0,4) onto the opaque square at z=2. Exclude the silhouette
    # and the primary camera footprint of the card from the reference interiors.
    yy,xx=np.mgrid[:192,:320]
    scale=12*np.tan(np.deg2rad(30))/96
    x,y=(160-xx)*scale,(96-yy)*scale
    floor=(np.maximum(abs(x),abs(y))<7.9)&(np.maximum(abs(x),abs(y))>3.7)&(clear[:,:,2]>.001)
    floor_xyz=np.stack([x,y,np.zeros_like(x)],axis=2)
    center=np.array([-4.,0.,4.]);directions=center-floor_xyz
    directions/=np.linalg.norm(directions,axis=2,keepdims=True)
    basis=np.zeros_like(directions);basis[:,:,2]=1
    basis[abs(directions[:,:,2])>=.9]=[1,0,0]
    right=np.cross(basis,directions);right/=np.linalg.norm(right,axis=2,keepdims=True)
    up=np.cross(directions,right);hits=[]
    for i in range(16):
        a=i*2.39996323;r=.45*np.sqrt((i+.5)/16)
        emitter=center+r*(np.cos(a)*right+np.sin(a)*up)
        cross=floor_xyz+(emitter-floor_xyz)*(2/emitter[:,:,2:3])
        hits.append(np.max(abs(cross[:,:,:2]),axis=2))
    dark=floor&(np.max(hits,axis=0)<2.88);light=floor&(np.min(hits,axis=0)>3.12)
    require(dark.sum()>200 and light.sum()>200,"shadow control has no tested interiors")
    shadow=block[:,:,2];free=clear[:,:,2]
    require(not np.any(shadow[dark]),"finite fire leaked through blocker")
    require(np.allclose(shadow[light],free[light],atol=1e-5),"unoccluded fire changed")
    partial=floor&(shadow>free*.05)&(shadow<free*.95)
    require(partial.sum()>10,"missing finite-radius fire penumbra")
    require(np.max(abs(block[:,:,0]))==0,"full solar disc below horizon contributed")
    require(np.array_equal(block,terms(path("control-legacy-sun"))),"legacy elevation changed direct terms")
    for i,k in enumerate((3,4)):
        full=terms(path("control-four"),index=i)
        require(np.allclose(full[light,2],free[light]*k,rtol=.002,atol=.0001),"four-light timeline intensity")
    native=image(path("control-native"));stock=image(path("control-native-off"));set_only=image(path("control-block"))
    inside=(abs(xx-160)<28)&(yy>65)&(yy<109)
    require(np.any(native[inside]!=set_only[inside]),"stock draw failed to cover owned receivers")
    require(np.array_equal(native[inside],stock[inside]),"legacy native interior was overwritten")
    grazing=terms(path("control-grazing"));owned=grazing[:,:,3]>0
    require(owned.sum()>30000 and np.all(grazing[owned,1]==1),"large grazing receiver self-shadow")
    thin=terms(path("control-backleaf"));covered=terms(path("control-backleaf-blocked"));leaf=thin[:,:,3]>0
    require(leaf.sum()>30000 and np.all(thin[leaf,1]==1) and np.min(thin[leaf,0])>0,"backlit leaf self-shadow or missing transmission")
    umbra=leaf&(covered[:,:,1]==0)
    require(umbra.sum()>500 and np.all(covered[umbra,0]==0),"two-sided leaf failed to receive blocker shadow")
    unseen=terms(path("control-offscreen"));open_floor=terms(path("control-offscreen-clear"))
    region=open_floor[:,:,3]>0
    require(region.sum()>50000 and np.min(open_floor[region,2])>0 and np.all(unseen[region,2]==0),
            "culled off-camera card did not shadow the lit floor")
    beyond=terms(path("control-behind"))
    require(np.array_equal(unseen[:,:,3],open_floor[:,:,3]) and np.array_equal(beyond[region,2],open_floor[region,2]),
            "fire traced beyond the emitter")
    # Exact disk area clipped by the horizontal or by the top edge of x=3 wall.
    # Its retaining face spans the entire ROI in y. The production launch offset is 0.002 here.
    def fraction(lo):
        y=np.clip(lo,-1,1)
        return (np.arccos(y)-y*np.sqrt(np.maximum(0.,1.-y*y)))/np.pi
    r=np.tan(np.deg2rad(.44));roi=(abs(x)<1.5)&(abs(y)<1.5)
    plane_error=ridge_error=0.
    for i,e in enumerate(np.linspace(-2,2,17)):
        theta=np.deg2rad(e)
        plane=terms(path("control-disc"),index=i)[:,:,1]
        face=terms(path("control-ridge"),index=i)[:,:,1]
        expected=fraction(-np.tan(theta)/r)
        plane_error=max(plane_error,abs(float(np.mean(plane[roi]))-expected))
        # The film viewport includes the D3D9 half-pixel shift in x and y.
        bound=np.arctan2(.08-.002,3.-x)
        expected=float(np.mean(fraction(np.tan(bound[roi]-theta)/r)))
        if expected>.2:ridge_error=max(ridge_error,abs(float(np.mean(face[roi]))-expected)/expected)
    require(plane_error<.001 and ridge_error<.02,"finite-disc ridge reference")
    return dict(disc_abs=float(plane_error),ridge_rel=float(ridge_error),behind=int(region.sum()),off_camera=int(region.sum()),blocked=int(dark.sum()),lit=int(light.sum()),penumbra=int(partial.sum()),native=int(inside.sum()),
                grazing=int(owned.sum()),backlit=int(leaf.sum()),backlit_blocked=int(umbra.sum()))


def fault_checks(path):
    # Deliberately substitute a single broken readback in memory. Original evidence stays intact.
    from unittest.mock import patch
    original_terms=terms
    original_image=image
    failures={}
    for kind in ("blocker","radius","native","legacy","timeline","origin","backlight","offscreen","behind","ridge"):
        def mutate(folder,*args,**kwargs):
            a=original_terms(folder,*args,**kwargs)
            if kind=="blocker" and folder==path("control-block"):
                return original_terms(path("control-clear"))
            if kind=="radius" and folder in (path("control-block"),path("control-legacy-sun")):
                free=original_terms(path("control-clear"))
                a[:,:,2]=np.where(a[:,:,2]>free[:,:,2]*.5,free[:,:,2],0)
            if kind=="legacy" and folder==path("control-legacy-sun"):a[96,160,0]+=.1
            if kind=="timeline" and folder==path("control-four"):a[:,:,2]*=.5
            if kind=="origin" and folder==path("control-grazing"):a[96,160,1]=0
            if kind=="backlight" and folder==path("control-backleaf"):a[:,:,0]=0
            if kind=="offscreen" and folder==path("control-offscreen"):return original_terms(path("control-offscreen-clear"))
            if kind=="behind" and folder==path("control-behind"):return original_terms(path("control-offscreen"))
            if kind=="ridge" and folder==path("control-ridge"):a[:,:,1]=1
            return a
        def native(folder,*args,**kwargs):
            return original_image(path("control-block") if kind=="native" and folder==path("control-native") else folder,*args,**kwargs)
        with patch(__name__+".terms",mutate),patch(__name__+".image",native):
            try:lighting_controls(path)
            except ValueError as err:failures[kind]=str(err)
            else:raise AssertionError("validator missed "+kind)
    a=np.array([[[0,250,0]]]);b=a.copy();b[0,0,0]+=1
    for kind,broken in (("compaction",lambda:check_compaction(rows(path("control-block")/"capture/rt_direct_budget.jsonl")[0])),
                        ("parity",lambda:check_picture(a,b,"single pixel differs")),
                        ("matte",lambda:matte_check(a,b)),("horizon",lambda:check_horizon([.0008,.008,.00081]))):
        try:broken()
        except ValueError as err:failures[kind]=str(err)
        else:raise AssertionError("validator missed "+kind)
    return failures


def render_group(group,run):
    if group=="parity":
        for f in FRAMES:
            for view in ("M","B"):
                run("shot",f"base-{f}-{view}","--center",f,"--view",view,"--frames",3)
                run("shot",f"frozen-{f}-{view}","--center",f,"--view",view,"--host",FROZEN)
    if group=="cpu":
        for f in (1900,2700,3480):
            for view in ("M","B"):
                for state in ("base","rt"):
                    run("shot",f"cpu-{state}-{f}-{view}","--center",f,"--view",view,"--frames",4,
                        *(["--lit"] if state=="rt" else []),*(["--fire"] if f==1900 and state=="rt" else []))
    if group=="steady":
        # Reverse the short pair's arm order. Allow the startup uploads, pipeline
        # warming and compact copies to retire before comparing the final eight.
        for f in (1900,2700,3480):
            for view in ("M","B"):
                for state in ("rt","base"):
                    run("shot",f"steady-{state}-{f}-{view}","--center",f,"--view",view,"--frames",12,
                        *(["--lit"] if state=="rt" else []),*(["--fire"] if f==1900 and state=="rt" else []))
    if group=="rays":
        for f in (1900,2700,3480):
            for v in ("M","B"):
                flags=["--fire"] if f==1900 else []
                if (f,v)==(2700,"M"):flags+=["--terms"]
                if (f,v)==(3480,"M"):flags+=["--start",3456,"--frames",48]
                run("shot",f"count-{f}-{v}","--center",f,"--view",v,"--lit","--audit","--validation",*flags)
        run("control","cross-light","--case","two-lights","--validation")
        run("shot","fire-dark","--center",1900,"--lit","--fire","--dark-fire","--audit","--validation")
    if group=="controls":
        for case in ("clear","block","native","native-off","legacy-sun","four","grazing","backleaf","backleaf-blocked","offscreen","offscreen-clear","behind","disc","ridge"):
            run("control","control-"+case,"--case",case,"--validation")
    if group=="frames":
        for f in FRAMES:
            for view in ("M","B"):
                run("shot",f"rt-{f}-{view}","--center",f,"--view",view,"--lit","--frames",4,
                    *(["--fire"] if f==1900 else []))
        run("shot","horizon","--lit","--audit","--center",3053,"--start",3029,"--frames",48)
        for start,count in ((3005,24),(3077,25)):
            run("shot","wing-"+str(start),"--lit","--audit","--center",3053,"--start",start,"--frames",count)
        run("shot","horizon-off","--center",3053,"--start",3029,"--frames",48)
        run("shot","repeat","--center",3480,"--lit","--no-timers")
        run("shot","env-on","--center",3480,"--override","on")
        run("shot","env-off","--center",3480,"--lit","--override","off")
        for f in (1900,3480):
            for quality in ("sparse","normal","dense"):
                run("shot",f"quality-{f}-{quality}","--center",f,"--lit","--audit","--terms","--quality",quality,
                    *(["--fire"] if f==1900 else []))
        for f,view in ((1900,"M"),(2700,"M"),(3480,"B")):
            run("shot",f"sync-{f}-{view}","--lit","--validation","--audit","--center",f,"--view",view,"--frames",4,
                *(["--fire"] if f==1900 else []))


def check_compaction(receipt):
    require(receipt["blas_before"]>receipt["blas_after"]>0 and receipt["rt_live"]<receipt["rt_peak"],
            "compaction did not retire")


def check_picture(a,b,reason):
    require(np.array_equal(a,b),reason)


def check_horizon(values):
    delta=np.abs(np.diff(values))
    require(np.isfinite(values).all() and min(values)>0 and max(delta)<.12*np.median(values),"abrupt direct-sun step")
    return float(max(delta))


def matte_check(before,after):
    a=before.astype(int)
    mask=(a[:,:,1]>2*(np.maximum(a[:,:,0],a[:,:,2])+5))&(a[:,:,1]>40)
    changed=int((a[mask]!=after[mask]).any(axis=1).sum())
    require(changed==0,"protected water key changed")
    return dict(tested=int(mask.sum()),changed=changed)


def compare_parity(path):
    require(hashlib.sha256(FROZEN.read_bytes()).hexdigest()=="e36e09b501d0628df64a49bd8b7d72d116880bc525600fde44362fd851728c3a",
            "accepted Stage C host hash differs")
    leaf=Path("tools/render_host/dxvk_core")
    accepted=ROOT/"build64_render_host_f16_20261119_a"/leaf
    from rt_stage_b import BUILD
    for shader in ("pbr_vert","pbr_frag","shadow_vert","shadow_frag"):
        name=f"war3_gltf_{shader}.h"
        require((accepted/name).read_bytes()==(BUILD/leaf/name).read_bytes(),"legacy SPIR-V differs: "+name)
    for f in FRAMES:
        for v in ("M","B"):
            folder=path(f"base-{f}-{v}")
            require(not (folder/"capture/rt_direct_budget.jsonl").exists() and not any(
                "direct_rays" in r["passes"] for r in rows(folder/"capture/rt_film_timing.jsonl")),"direct path ran with switch off")
            check_picture(image(path(f"frozen-{f}-{v}")),image(path(f"base-{f}-{v}")),f"off pixel mismatch at {f} {v}")


def measures(path,control_path=None):
    out={"budget":{},"sampling":{},"controls":lighting_controls(control_path or path)}
    compare_parity(path)
    for f in FRAMES:
        for view in ("M","B"):
            key=f"{f}-{view}";ref,lit=(path(k+"-"+key) for k in ("base","rt"))
            if f in (1900,2700,3480):
                adjacent=[path(f"cpu-{state}-{key}") for state in ("base","rt")]
                for before,after in zip((ref,lit),adjacent):
                    check_picture(image(before),image(after),"paired timing capture differs")
                ref,lit=adjacent
            a,b=[rows(s/"capture/rt_film_timing.jsonl") for s in (ref,lit)]
            require([s["t"] for s in a[:3]]==[s["t"] for s in b[:3]] and round(a[0]["t"]*24)==f,"budget camera time mismatch")
            steady_delta=float(np.median([r["passes"]["frame"]["gpu_ms"] for r in b[1:3]])-
                               np.median([r["passes"]["frame"]["gpu_ms"] for r in a[1:3]]))
            upper=max(r["local_logical_bytes"] for r in b)-max(r["local_logical_bytes"] for r in a)
            following_wall=[float(np.median([s["passes"]["frame"]["cpu_ms"] for s in samples[1:3]])) for samples in (a,b)]
            compact=max(b,key=lambda s:s["passes"]["direct_scene"]["cpu_ms"])["passes"]["direct_scene"]
            # First captured frame has the requested exact camera, time, flicker and wind.
            a,b=a[:1],b[:1]
            require(all(x["camera_hash"]==y["camera_hash"] and y["declined_draws"]==0 for x,y in zip(a,b)),"camera or draw coverage")
            metrics=rows(lit/"capture/rt_direct_budget.jsonl");steady=metrics[-1]
            check_compaction(steady)
            def median(rs,name,metric):
                return float(np.median([s["passes"][name][metric] for s in rs]))
            stock_frames=rows(ref/"capture/rt_film_timing.jsonl")
            out["budget"][key]=dict(base_gpu=median(a,"frame","gpu_ms"),lit_gpu=median(b,"frame","gpu_ms"),
                base_wall=median(a,"frame","cpu_ms"),lit_wall=median(b,"frame","cpu_ms"),
                record_cpu=sum(median(b,k,"cpu_ms") for k in ("direct_scene","direct_rays","direct_restore")),
                added_record_cpu=sum(median(b,k,"cpu_ms") for k in ("set_inclusive","direct_scene","direct_rays","direct_restore"))-median(a,"set_inclusive","cpu_ms"),
                scene_gpu=median(b,"direct_scene","gpu_ms"),rays_gpu=median(b,"direct_rays","gpu_ms"),
                restore_gpu=median(b,"direct_restore","gpu_ms"),raw_peak=steady["rt_peak"],raw_steady=steady["rt_live"],
                following_base_wall=following_wall[0],following_lit_wall=following_wall[1],
                peak_scene_record_cpu=compact["cpu_ms"],paired_scene_gpu=compact["gpu_ms"],
                steady_gpu_delta=steady_delta,upper_added_logical=upper+steady["rt_peak"],
                added_peak_used=steady["used_peak"]-max(x["local_logical_bytes"] for x in stock_frames),
                added_peak_reserved=steady["reserved_peak"]-max(x["local_reserved_bytes"] for x in stock_frames),
                blas_before=steady["blas_before"],blas_after=steady["blas_after"])
            if f in (1900,2700,3480):
                def cpu(state):
                    capture=path(f"cpu-{state}-{key}")/"capture/fixture.jsonl"
                    if not capture.exists():
                        capture=path(f"{state}-{key}")/"capture/fixture.jsonl"
                    return np.mean([s["process_cpu_ms"] for s in rows(capture)[2:5]])
                record=out["budget"][key]
                record["startup_process_delta"]=float(cpu("rt")-cpu("base"))
                longer=[path(f"steady-{state}-{key}") for state in ("base","rt")]
                frames=[rows(s/"capture/rt_film_timing.jsonl")[-8:] for s in longer]
                require(len(frames[0])==len(frames[1])==8 and [s["t"] for s in frames[0]]==[s["t"] for s in frames[1]],"steady budget times")
                for s,r in zip(longer,(ref,lit)):check_picture(image(s),image(r),"reversed pair camera differs")
                def med(field,rs):return float(np.median([s["passes"]["frame"][field] for s in rs]))
                record["steady_stock_gpu"],record["steady_lit_gpu"]=[med("gpu_ms",rs) for rs in frames]
                record["steady_stock_wall"],record["steady_lit_wall"]=[med("cpu_ms",rs) for rs in frames]
                proc=[np.mean([e["process_cpu_ms"] for e in rows(s/"capture/fixture.jsonl")[-8:]]) for s in longer]
                record["added_process_cpu_ms"]=float(proc[1]-proc[0])
                def gpu(rs,k):return float(np.mean([s["passes"][k]["gpu_ms"] for s in rs]))
                profile=path("post-"+key)
                if profile.is_dir():
                    check_picture(image(profile),image(lit),"final protected post altered the capture")
                    final=rows(profile/"capture/rt_film_timing.jsonl")
                    record["validated_protected_post"]=gpu(final[-2:],"direct_protected_post")
                if "direct_protected_post" in frames[1][0]["passes"]:
                    record["steady_protected_post"]=gpu(frames[1],"direct_protected_post")
                record["steady_set_delta"]=gpu(frames[1],"set_inclusive")-gpu(frames[0],"set_inclusive")
                record["steady_sky_cloud_delta"]=sum(gpu(frames[1],k)-gpu(frames[0],k) for k in ("sky","clouds"))
    check_picture(image(path("repeat")),image(path("rt-3480-M")),"duplicate picture differs")
    check_picture(image(path("env-on")),image(path("rt-3480-M")),"environment failed to enable rays")
    check_picture(image(path("env-off")),image(path("base-3480-M")),"environment failed to disable rays")
    for f in (1900,3480):
        channel=2 if f==1900 else 0
        dense=terms(path(f"quality-{f}-dense"),1902,963)
        active=(dense[:,:,3]>0)&(dense[:,:,channel]>.0001)
        require(active.sum()>100,"empty quality reference")
        result={}
        for mode in ("sparse","normal","dense"):
            where=path(f"quality-{f}-{mode}")
            raw=terms(where,1902,963)[:,:,channel]
            d=raw-dense[:,:,channel]
            bias=float(np.mean(raw[active],dtype=np.float64)/np.mean(dense[:,:,channel][active],dtype=np.float64)-1)
            result[mode]=dict(mean_bias=bias,rmse=float(np.sqrt(np.mean(d[active]**2))),p99_abs=float(np.percentile(abs(d[active]),99)),
                 gpu_ms=rows(where/"capture/rt_film_timing.jsonl")[0]["passes"]["direct_rays"]["gpu_ms"])
        require(result["normal"]["rmse"]<result["sparse"]["rmse"],"denser production sampling did not improve convergence")
        require(abs(result["normal"]["mean_bias"])<.02,"lit ROI mean differs from dense reference")
        check_picture(image(path(f"quality-{f}-normal")),image(path(f"rt-{f}-M")),"audit altered the film capture")
        out["sampling"][str(f)]=result
    hor=rows(path("horizon")/"direct.jsonl")
    require([round(r["t"]*24) for r in hor]==list(range(3029,3077)),"missing horizon frame")
    values=[r["sun_mean"] for r in hor]
    out["horizon"]={str(round(r["t"]*24)):r["sun_mean"] for r in hor}
    out["horizon_max_delta"]=check_horizon(values)
    full=rows(path("wing-3005")/"direct.jsonl")+hor+rows(path("wing-3077")/"direct.jsonl")
    require([round(r["t"]*24) for r in full]==list(range(3005,3102)),"missing outer crossing frames")
    out["full_crossing"]={str(round(r["t"]*24)):r["sun_mean"] for r in full}
    out["matte"]={}
    for f in FRAMES:
        a,b=[image(path(f"{k}-{f}-M")).astype(int) for k in ("base","rt")]
        # Include keyed boundary pixels; spatial bloom can reach well inside the water.
        out["matte"][str(f)]=matte_check(a,b)
    out["rays"]={}
    for f in (1900,2700,3480):
        for v in ("M","B"):
            where=path(f"count-{f}-{v}");line=next(s for s in rows(where/"direct.jsonl") if round(s["t"]*24)==f)
            if f==3480 and v=="M":
                require(len(rows(where/"direct.jsonl"))==48,"missing sun and wind window")
                isolated=rows(path("quality-3480-normal")/"direct.jsonl")[0]
                require(line["owned"]==isolated["owned"] and abs(line["sun_mean"]-isolated["sun_mean"])<1e-7,
                        "wind-window lighting disagrees with isolated film time")
            else:
                check_picture(image(where),image(path(f"rt-{f}-{v}")),"validated and production captures differ")
            require((line["sun_rays"]>0)==(f==3480) and (line["fire_rays"]>0)==(f==1900 and line["fire_pixels"]>0),
                    "unexpected light or missing traversal")
            out["rays"][f"{f}-{v}"]={k:line[k] for k in ("owned","sun_rays","fire_rays","fire_pixels")}
    mask=terms(path("count-2700-M"),1902,963)[:,:,3]>0
    twilight={}
    for state in ("base","rt"):
        color=image(path(state+"-2700-M")).astype(float)
        display=color@np.array([.2126,.7152,.0722])
        twilight[state]={"median_code":float(np.median(display[mask])),"below_10":float(np.mean(display[mask]<10))}
    out["twilight_owned_pixels"]=twilight
    cross=terms(path("cross-light"));night=terms((control_path or path)("control-block"))
    lit=cross[:,:,3]>0
    require(np.array_equal(cross[lit,2],night[lit,2]) and np.max(cross[lit,0])>0 and np.any((cross[:,:,1]==0)&(cross[:,:,2]>.0001)),
            "sun occlusion leaked into fire")
    out["fire_in_sun_shadow"]=int(np.sum((cross[:,:,1]==0)&(cross[:,:,2]>.0001)))
    nofire=rows(path("fire-dark")/"direct.jsonl")[0]
    require(nofire["fire_rays"]==0 and nofire["sun_mean"]==0,"disabled night fire emitted light")
    change=image(path("rt-1900-M")).astype(int)-image(path("fire-dark")).astype(int)
    out["fire_only_pixels_gt2"]=int(np.sum(np.max(change,axis=2)>2))
    require(out["fire_only_pixels_gt2"]>1000,"fixture fire did not illuminate the set")
    return out


def preview(path,dest):
    # Use the film's read-only water key, camera reflection, leaf overlay and flare.
    sys.path.insert(0,str(FILM))
    import film
    panel=Image.new("RGB",(1440,4*387+48),(20,21,23));draw=ImageDraw.Draw(panel)
    font=ImageFont.truetype("C:/Windows/Fonts/segoeui.ttf",22)
    for col,title in enumerate(("Legacy receiver","Ray-traced direct light")):
        draw.text((col*720+15,8),title,font=font,fill="white")
    for i,f in enumerate(FRAMES):
        for j,state in enumerate(("base","rt")):
            passes={v:path(f"{state}-{f}-{v}")/"capture/frame_000001.png" for v in ("M","B")}
            result=film._picture(TAKE[f],passes,f)
            pic=Image.fromarray(np.uint8(np.clip(result*255+.5,0,255)))
            pic.save(dest/f"{f}-{state}.png")
            pic.thumbnail((716,362),Image.Resampling.LANCZOS)
            ox,oy=j*720,48+i*387
            panel.paste(pic,(ox,oy))
            draw.text((ox+12,oy+354),str(f),font=font,fill=(206,207,207))
    panel.save(dest/"owner-preview.jpg",quality=90,optimize=True)
    require((dest/"owner-preview.jpg").stat().st_size<2_000_000,"preview exceeds 2 MB")
    crop=(1080,84,1760,309);cliff=Image.new("RGB",(680,450))
    for i,k in enumerate(("base","rt")):cliff.paste(Image.open(dest/f"3480-{k}.png").crop(crop),(0,i*225))
    cliff.save(dest/"cliff-3480.png")
    # Put all requested horizon before/after pairs by actual film frame number.
    for f in range(3040,3067):
        sheet=Image.new("RGB",(1520,385))
        for i,k in enumerate(("horizon-off","horizon")):
            src=Image.fromarray(image(path(k),f-3029+1));src.thumbnail((760,385),Image.Resampling.LANCZOS)
            sheet.paste(src,(760*i,0))
        sheet.save(dest/f"horizon-{f}.jpg",quality=88)


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("group",choices=("parity","controls","frames","cpu","steady","rays","report"))
    ap.add_argument("prefix");ap.add_argument("--lock",type=Path)
    ap.add_argument("--controls-prefix",help="use receipts from a separately named validation run")
    args=ap.parse_args();prefix=checked_name(args.prefix)
    def path(k):return ART/(prefix+"-"+k)
    partial=False
    def run(action,key,*flags):
        nonlocal partial
        if not args.lock:ap.error("--lock required for GPU work")
        cmd=[sys.executable,"-B",str(Path(__file__).with_name("rt_stage_d.py")),"--lock",str(args.lock),action,"--name",path(key).name,*map(str,flags)]
        rc=subprocess.call(cmd)
        if rc==2 and "--validation" in flags:partial=True
        elif rc:raise SystemExit(rc)
    if args.group=="report":
        dest=path("review");dest.mkdir(exist_ok=True)
        control=(lambda k:ART/(checked_name(args.controls_prefix)+"-"+k)) if args.controls_prefix else path
        result=measures(path,control);result["negative_controls"]=fault_checks(control);(dest/"results.json").write_text(json.dumps(result,indent=2));preview(path,dest)
        print(dest)
    else:
        render_group(args.group,run)
        if args.group=="parity":compare_parity(path)
        if args.group=="controls":print(lighting_controls(path))
    return 2 if partial else 0


if __name__=="__main__":
    sys.exit(main())
