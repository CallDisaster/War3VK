"""Run or review the isolated native-film matrix. Only --sandbox-film launches Warcraft."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import cv2
import numpy as np
from PIL import Image,ImageDraw
from rt_stage_v_build import ART
from rt_stage_v_probe import label
from rt_stage_v_shots import read,write

def suite():
    yield "registration","nominal-r3",["--geometry"]
    yield "registration","comp-r3",["--geometry"]
    yield "registration","upright-r3",["--geometry"]
    for load in ("half","full"):
        for stem in ("continuous-from-stand","cut426","cut432"):
            yield f"{stem}-{load}","nominal-r3",[]
    for name in ("phase-1","phase-2","phase-3","control"):
        yield name,"nominal-r3",[]
    yield "control","nominal-r3",["--baseline-u"]
    for take in ("14s","18s"):
        for density in (0,35,100):
            yield f"mist-{take}-{density}","nominal-r3",["--geometry"]
    yield "missing","missing-r3",[]
    yield "slow","nominal-r3",[]
    yield "lost","nominal-r3",["--kill-host"]

def retain_check_frames(shot,root):
    if shot.startswith("continuous-from-stand"):
        keep={10091,10092,10355,10356,10224,10225,10226,10368,10369,10370}
    elif shot.startswith("phase-"):
        keep=set(np.rint(np.linspace(10092,10356,24)).astype(int))
    else:
        return
    cap=root/"capture"
    manifest=read(cap/"capture_manifest.json")
    if not manifest["complete"]:return
    rows=[]
    for i,row in enumerate(manifest["frames"],1):
        path=cap/f"frame_{i:06d}.png"
        if path.name!=row["file"] or path.is_symlink() or path.resolve().parent!=cap.resolve():
            raise ValueError("unexpected published frame path")
        rows.append(dict(file=path.name,absoluteFrame=row["absoluteFrame"],bytes=path.stat().st_size,
                         sha256=hashlib.sha256(path.read_bytes()).hexdigest(),retained=row["absoluteFrame"] in keep))
    write(root/"frame-hashes.json",rows)
    for r in rows:
        if not r["retained"]:(cap/r["file"]).unlink()

def run(prefix):
    for shot,model,flags in suite():
        name=prefix+"-"+shot+({"comp-r3":"-comp","upright-r3":"-upright"}.get(model,""))
        if "--baseline-u" in flags:name+="-u"
        path=ART/"runs"/name/"probe.json"
        expected_failure=shot in ("missing","slow","lost")
        created=not path.exists()
        if created:
            cmd=[sys.executable,"-B",str(Path(__file__).with_name("rt_stage_v_probe.py")),
                 "--sandbox-film","--name",name,"--map",model,"--shot",shot,*flags]
            code=subprocess.run(cmd).returncode
            if code!=(2 if expected_failure else 0):
                raise RuntimeError(f"{name}: unexpected probe exit {code}, inspect {path}")
        receipt=read(path)
        if expected_failure:
            validate_failure(shot,receipt,path.parent)
        elif not receipt["complete"]:
            raise ValueError(f"unfinished run {name}, inspect its receipt")
        elif created:
            retain_check_frames(shot,path.parent)
def validate_failure(shot,r,root):
    assert not r["complete"] and r["status"]=="incomplete"
    cap=read(root/"capture/capture_manifest.json")
    assert not cap["complete"]
    if shot=="lost":
        assert r.get("killedAfterCommit") and cap["frames"]
    else:
        assert not cap["frames"] and ("deadline" if shot=="slow" else "timed out") in cap["failure"]

def film(prefix,shot,suffix=""):
    root=ART/"runs"/(prefix+"-"+shot+suffix)
    r=read(root/"probe.json")
    if not r["complete"]:
        raise ValueError(f"no complete native capture: {root}")
    m=read(root/"capture/capture_manifest.json")
    if not m["complete"] or not m["frames"]:
        raise ValueError(f"missing committed frames: {root}")
    if shot=="control":
        assert not m.get("actorClock")
        return {}
    rows={}
    for i,row in enumerate(m["frames"]):
        f=round(24*m["startTime"])+i
        ms=f*1000//24
        if f<10092:seq,phase,begin=0,(ms-417500)%1500,1500
        elif f<10356:seq,phase,begin=22,ms-420500,340000
        else:seq,phase,begin=23,(ms-431500)%4000,352000
        assert row["absoluteFrame"]==f and row["actorDraws"]>0
        assert row["sequence"]==seq and row["phaseMs"]==phase and row["evaluatedStampMs"]==begin+phase
        assert row["poseAppliedGameFrame"]<row["gameFrame"]
        rows[f]=(root/"capture"/row["file"],row)
    return rows

def rgb(path):
    return np.asarray(Image.open(path).convert("RGB"))
def silhouette(image):
    # Fixed D2/14s study, fog off. Take the dark figure against bright sky
    # in the upper centre, clear of mountains and the lower letterbox.
    h,w=image.shape[:2]
    cropped=image[int(h*.19):int(h*.66),int(w*.22):int(w*.76)]
    luma=cropped@[.2126,.7152,.0722]
    mask=np.uint8(luma<65)
    count,labels,stats,centres=cv2.connectedComponentsWithStats(mask)
    valid=[i for i in range(1,count) if stats[i,4]>120 and
           abs(centres[i][0]-mask.shape[1]*.52)<mask.shape[1]*.4]
    if not valid:
        raise ValueError("no measurable silhouette in the fixed-camera region")
    result=np.uint8(np.isin(labels,valid))
    if not .002<result.mean()<.85:
        raise ValueError("silhouette is empty or covers the region")
    return result
def photograph(canvas,img,xy,width,height,title):
    p=Image.fromarray(img);p.thumbnail((width,height-18))
    canvas.paste(p,xy);ImageDraw.Draw(canvas).text((xy[0]+4,xy[1]+height-17),title,fill="white")

def arm_span(image):
    x=np.where(silhouette(image))[1]
    left,right=np.percentile(x,[.5,99.5])
    return float((right-left)/image.shape[1])

def phase_evidence(frames,reference,native):
    # Fit a constant offset and a positive amplitude. A positional difference
    # moves the silhouette in the frame, and the game's cloth has a different edge.
    x=np.asarray(frames)-frames[0]
    ref=np.asarray(reference)
    observed=np.asarray(native)
    variation=float(np.ptp(observed))
    scores={}
    for speed in (1.,2.5,10.):
        expected=np.interp(speed*x,x,ref)
        fit=np.linalg.lstsq(np.column_stack([expected,np.ones(len(x))]),observed,rcond=None)[0]
        rms=float(np.sqrt(np.mean((observed-(expected*fit[0]+fit[1]))**2)))
        scores[str(speed)]=dict(amplitude=float(fit[0]),rmsScreenWidths=rms)
    best=min(scores,key=lambda k:scores[k]["rmsScreenWidths"])
    return dict(spanRangeScreenWidths=variation,speedFits=scores,closestSpeed=float(best),
                resolvesRaise=bool(variation>=np.ptp(ref)*.25 and scores["1.0"]["amplitude"]>0 and best=="1.0"))

def reference_spans(frames):
    return [arm_span(rgb(ART/"final-reference"/f"F{f}"/"capture/frame_000001.png")) for f in frames]

def review(prefix):
    output=ART/(prefix+"-review");output.mkdir(exist_ok=True)
    sheet=Image.new("RGB",(960,4*185))
    seams=[];rownum=0
    for load in ("half","full"):
        full=film(prefix,"continuous-from-stand-"+load)
        for cut in (426,432):
            fresh=film(prefix,f"cut{cut}-{load}")
            for j,(f,(image,record)) in enumerate(fresh.items()):
                first=rgb(full[f][0]);second=rgb(image)
                m1,m2=silhouette(first),silhouette(second)
                union=np.logical_or(m1,m2).sum()
                overlap=float(np.logical_and(m1,m2).sum()/union)
                if j==0:
                    for col,(material,caption) in enumerate([(first,"continuous"),(second,"fresh chunk")]):
                        photograph(sheet,material,(col*320,rownum*185),320,185,f"{load} {cut}s / {caption}")
                    delta=np.stack((m1*255,m2*255,np.zeros_like(m2)),axis=2)
                    photograph(sheet,delta,(640,rownum*185),320,185,"red/green differ; yellow agrees")
                seams.append(dict(load=load,frame=f,iou=overlap,changedMaskPx=int((m1!=m2).sum()),
                                  fullImageEqual=bool(np.array_equal(first,second))))
            rownum+=1
    sheet.save(output/"seams.jpg",quality=91)
    rows={}
    for n in range(1,4):
        rows.update(film(prefix,f"phase-{n}"))
    seq=Image.new("RGB",(1200,6*157))
    samples=np.rint(np.linspace(10092,10356,24)).astype(int).tolist()
    spans=[]
    for i,f in enumerate(samples):
        photo,r=rows[f]
        frame=rgb(photo)
        spans.append(arm_span(frame))
        photograph(seq,frame,(300*(i%4),157*(i//4)),300,157,
                   f"F{f} / sequence {r['sequence']} / {r['phaseMs']} ms")
    seq.save(output/"d2-raise.jpg",quality=90)
    ref=reference_spans(samples)
    phase=phase_evidence(samples,ref,spans)
    write(output/"phase.json",dict(frames=samples,native=spans,reference=ref,**phase))
    fog=Image.new("RGB",(1200,2*221))
    for i,t in enumerate(("14s","18s")):
        for j,density in enumerate((0,35,100)):
            frame,_=next(iter(film(prefix,f"mist-{t}-{density}").values()))
            photograph(fog,rgb(frame),(400*j,221*i),400,221,f"native / {t} / density {density/100:g}")
    fog.save(output/"native-mist.jpg",quality=91)
    control=Image.new("RGB",(900,185))
    off=[]
    for col,(suffix,title) in enumerate([("-u","U normal playback"),("","V normal playback")]):
        film(prefix,"control",suffix)
        frame=rgb(ART/"runs"/(prefix+"-control"+suffix)/"capture/frame_000001.png")
        photograph(control,frame,(col*300,0),300,185,title)
        off.append(silhouette(frame))
    locked=next(iter(film(prefix,"cut426-half").values()))[0]
    photograph(control,rgb(locked),(600,0),300,185,"V / 426 s / sought pose")
    control.save(output/"off-control.jpg",quality=91)
    write(output/"off-control.json",dict(upperSilhouetteIoU=float(np.logical_and(*off).sum()/np.logical_or(*off).sum()),
                                         comparison="separate launches, ordinary wall-clock hold animation"))
    for case in ("missing","slow","lost"):
        path=ART/"runs"/(prefix+"-"+case)
        validate_failure(case,read(path/"probe.json"),path)
    write(output/"seams.json",seams)
    if min(r["iou"] for r in seams)<.995:
        raise ValueError("a fresh native silhouette differs; inspect seams.jpg")
    if not phase["resolvesRaise"]:
        raise ValueError("D2 arm-span motion does not resolve the authored raise; inspect d2-raise.jpg and phase.json")
    print(output,min(r["iou"] for r in seams))

if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action",choices=["run","review"])
    parser.add_argument("prefix")
    parser.add_argument("--sandbox-film",action="store_true")
    args=parser.parse_args()
    prefix=label(args.prefix)
    if args.action=="run":
        if not args.sandbox_film:
            parser.error("run requires --sandbox-film")
        run(prefix)
    review(prefix)
