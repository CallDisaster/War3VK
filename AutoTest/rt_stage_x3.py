"""Offline Sonne exposure authoring and no-game fixture measurements."""
import argparse
from functools import lru_cache
import hashlib
import json
import math
import os
from pathlib import Path
import subprocess
import sys
from unittest.mock import patch

import cv2
import numpy as np

import rt_stage_x2 as x2
from rt_stage_x2 import e, views, read, write

ARCHIVE = x2.ART.parent/"rt_stage_x3"
ART = ARCHIVE
HOST = ARCHIVE/"host-x3"/e.HOST.name
FILM_SET = views.SCENE.parent/"summit_arete.json"
FPS = 24
LAST = 142*FPS
MIDDLE = x2.LOOKS["middle"]
WEIGHTS = np.array([.0722,.7152,.2126])
STILLS = [0,480,1128,1502,1920,2400,3216]


@lru_cache(maxsize=1)
def film():
    sys.dont_write_bytecode=True
    os.environ.update(GURRE_SUN="v3",GURRE_STARS="catalog",GURRE_CAM1="core")
    sys.path.insert(0,str(x2.FILM))
    import shots
    return shots, shots.gl.LookBank()


def state(view, frame, exposure):
    shots, bank=film()
    t=frame/FPS
    if view=="film":
        take=shots.TAKES[int(frame>=round(shots.CHORUS*FPS))]
        row=shots.frame_state(bank,take,frame)
        row["camera"]["farZ"]=240000
        row["clouds"].update(baseZ=-3940,topZ=-1540,realScaleSea=True,
            billowSizeM=115,billowReliefM=46,seaExtinctionPerM=.22,seaFringeHeightM=23,
            seaFringeExtinctionPerKm=.18,noiseScale=.00008,coverage=.84,cirrusCoverage=0,
            **shots.gl.QUALITY["draft"])
        row["atmosphere"].update(baseAltitudeKm=3.5325,worldToKmScale=.000025,groundAlbedo=.8)
    else:
        row={"stars":{},"atmosphere":{},"sun":{}}
    sidereal=row["stars"]["localSiderealTimeHours"] if view=="film" else shots.CLOCK.lst(t)
    row["stars"].update(MIDDLE,model="catalog",intensity=1.,localSiderealTimeHours=sidereal,
                        northAzimuthDeg=shots.STARS_NORTH_AZ,epochYear=shots.sky_clock.EPOCH_YEAR,
                        photographicExposure=False)
    if view!="film":
        row["sun"].update(elevationDeg=shots.CLOCK.sun_elevation(t),azimuthDeg=shots.sun_az(t))
    atmosphere=row["atmosphere"]
    atmosphere.update(model="spectral",measure=True,nightFloorCdM2=0,exposureMode="illuminance",
                      referenceIlluminanceLux=1006.5,anchorEV100=12.,adaptationFraction=.5)
    if exposure is not None:
        atmosphere.update(anchorEV100=float(exposure),adaptationFraction=0.)
    return shots.gl._round(row) if view=="film" else row


def capture(p, view, frames, exposures, size=(480,244), actual_times=False,host=HOST,
            scene=None,star_keys=None):
    e.available()
    p.mkdir()
    shots,_=film()
    cfg=views.config(p, (90 if view=="east" else 180)+90-shots.STARS_NORTH_AZ,
        5 if view=="east" else 20,88,[0]*len(frames),stars=MIDDLE,meter=True,warmup=1)
    if view=="film":
        cfg["scene"]=str(FILM_SET)
    if scene is not None:
        cfg["scene"]=str(scene)
    cfg["fixtureLongExposureSeries"]=len(frames)>48
    start=frames[0]/FPS
    cfg["capture"]["startTime"]=start
    keys=[]
    if actual_times and list(frames)!=list(range(frames[0],frames[0]+len(frames))):
        raise ValueError("continuous capture requires contiguous frames")
    for i,(f,ev) in enumerate(zip(frames,exposures,strict=True)):
        row=state(view,int(f),ev)
        if star_keys:
            row["stars"].update(star_keys[i] if isinstance(star_keys,list) else star_keys)
        row["t"]=start+i/FPS
        keys.append(row)
    write(p/"timeline.json",keys)
    write(p/"config.json",cfg)
    views.render(p,host,size)
    photos=sorted((p/"capture").glob("frame_*.png"))
    stats=e.rows(p/"capture/spectral.jsonl")
    if len(stats)!=len(frames) or len(photos)!=len(frames):
        raise ValueError("incomplete fixture capture")
    for i,row in enumerate(stats):
        z=keys[i]["sun"]["elevationDeg"]
        if abs(row["time"]-keys[i]["t"])>1e-5 or abs(row["sun_deg"]-z)>.00005:
            raise ValueError(("wrong sample",keys[i]["t"],z,row))
        expected=exposures[i]
        if expected is None:
            expected=12+.5*math.log2(max(1.e-6,row["meter_lux"])/1006.5)
        if abs(row["ev100"]-expected)>.0001:
            raise ValueError(("wrong exposure",row["ev100"],expected))
    return zip(frames,photos,stats,strict=True)


@lru_cache(maxsize=1)
def calibration():
    return np.array(read(x2.ART/"final-meter/calibration.json")["knots"]).T


def approx_lux(z):
    zs,ls=calibration()
    return np.exp2(np.interp(z,zs,np.log2(ls)))


def probe(root):
    shots,_=film()
    join=next(f for f in range(LAST+1) if shots.CLOCK.sun_elevation(f/FPS)>=-3.3)
    # The same exposure is used on both sides of the former eastward dip.
    fixed=12+.5*math.log2(approx_lux(shots.CLOCK.sun_elevation(76.625))/1006.5)
    frames=[0,480,1080,1128,1260,1380,1502,1656,1752,1839,1920,1980,2050,join,
            2136,2220,2280,2352,2400,2460,2510,2553,2554,2600,2880,3072,3216,3360,3408]
    for view in ("east","south","film"):
        pairs=[]
        for f in frames:
            z=shots.CLOCK.sun_elevation(f/FPS)
            middle=x2.exposure(approx_lux(z),MIDDLE)
            cases=[("middle",middle),("stageT",None)] if f>=join else [("night",-6.1),("middle",middle)]
            if f in (1839,2050):
                cases.extend([("controlEV",fixed),("x2Law",x2.exposure(approx_lux(z),x2.DEFAULT_METER_LOOK))])
            pairs.extend((f,k,ev) for k,ev in cases)
        p=root/view
        samples=capture(p,view,[f for f,_,_ in pairs],[ev for _,_,ev in pairs])
        result=[]
        for (_,key,_),(f,path,r) in zip(pairs,samples,strict=True):
            image=cv2.imread(str(path))
            result.append(dict(frame=f,time=f/FPS,arm=key,**x2.image_stats(image),
                ev=r["ev100"],lux=r["meter_lux"],rawLogMean=r["frame_log_mean_cd_m2"]))
            path.unlink()
        write(p/"probe.json",result)


def night_checks(root):
    # Make the approved colour and a single lower-green control available at
    # identical camera, time, exposure, and display grade.
    for frame in (480,1128):
        for green in (300,200):
            p=root/f"f{frame}-green{green}"
            with patch.dict(os.environ,{"WARVK_CATALOG_PHOTOMETRY":"1"}):
                _,photo,r=next(capture(p,"film",[frame],[-6.1],(1280,648),star_keys={"greenRayleigh":green}))
            write(p/"background.json",night_sample(photo,frame,r["ev100"]))
    frames=[0,480,1080]
    cases=[-6.3,-6.2,-6.1,-6.,-5.9,-5.8,-5.7]
    p=root/"south-bracket"
    result=[]
    for (f,im,s),ev in zip(capture(p,"south",[f for f in frames for _ in cases],
                                 cases*len(frames),(1280,648)), cases*len(frames),strict=True):
        result.append(dict(frame=f,ev=ev,**x2.image_stats(cv2.imread(str(im)))))
        im.unlink()
    write(p/"limits.json",result)


@lru_cache(maxsize=1)
def join_frame():
    shots,_=film()
    return next(f for f in range(LAST+1) if shots.CLOCK.sun_elevation(f/FPS)>=-3.3)


def response_probe(root):
    # Calibrate the fixed eastern composition. Consecutive verification renders
    # below use real frame time for clouds, wind and camera, including between knots.
    shots,_=film()
    join=join_frame()
    frames=sorted(set([*range(0,1080,48),*range(1080,join,8),join]))
    offsets=[-3.,-2.,-1.,0.,1.,2.]
    pairs=[]
    for f in frames:
        z=shots.CLOCK.sun_elevation(f/FPS)
        centre=x2.exposure(approx_lux(z),MIDDLE)
        pairs.extend((f,max(-8.,centre+b)) for b in offsets)
    rows=[]
    for first in range(0,len(pairs),360):
        samples=pairs[first:first+360]
        p=root/f"batch-{first:04d}"
        for (f,path,r),(_,ev) in zip(capture(p,"east",[f for f,ev in samples],[ev for f,ev in samples]),
                                    samples,strict=True):
            y=float(cv2.imread(str(path)).mean(axis=(0,1))@WEIGHTS)
            rows.append(dict(frame=f,ev=ev,mean=y,lux=r["meter_lux"]))
            path.unlink()
    write(root/"response.json",rows)


def make_track(root):
    from scipy.interpolate import PchipInterpolator
    response=read(ART/"east-response/response.json")
    knots=sorted({r["frame"] for r in response})
    witness=read(ART/"endpoint-probe/east/probe.json")
    join=join_frame()
    dawn=next(r for r in witness if r["frame"]==join and r["arm"]=="stageT")
    night=next(r for r in witness if r["frame"]==0 and r["arm"]=="night")
    # A film exposure decision: keep the slowly rising eastern sky as the key.
    # The final knot belongs to the unchanged astronomical daylight meter.
    target=PchipInterpolator([0,45,65,80,join/FPS],
             [night["mean"],night["mean"]+1.4,dawn["mean"]-1.5,dawn["mean"]-.9,dawn["mean"]])
    ev=[]
    slope=[]
    for frame in knots:
        curve={s["ev"]:s["mean"] for s in response if s["frame"]==frame}
        by_ev=sorted(curve,reverse=True)
        ordered=[]
        for x in by_ev:
            if not ordered or curve[x]>ordered[-1][0]+.001:
                ordered.append((curve[x],x))
        y,x=np.array(ordered).T
        goal=float(target(frame/FPS))
        if goal<y.min() or goal>y.max():
            raise ValueError(("exposure bracket",frame,goal,y.min(),y.max()))
        inv=PchipInterpolator(y,x)
        ev.append(float(inv(goal)))
        slope.append(float(inv.derivative()(goal)))
    ev[0]=-6.1
    ev[-1]=dawn["ev"]
    idx=np.arange(join)
    write(root/"fit.json",dict(keys=[dict(frame=k,ev=v,derivative=s) for k,v,s in zip(knots,ev,slope)],
                               target=target(idx/FPS).tolist()))
    write_track(root,PchipInterpolator(knots,ev)(idx),join)


def write_track(root,stops,join):
    write(root/"exposure-track.json",dict(fps=FPS,firstFrame=0,stageTFromFrame=join,
        stars={**MIDDLE,"photographicExposure":False},atmosphere=dict(exposureMode="illuminance",
        referenceIlluminanceLux=1006.5),beforeJoin=dict(adaptationFraction=0),
        anchorEV100=[round(float(x),7) for x in stops],afterJoin=dict(anchorEV100=12,adaptationFraction=.5)))


def refine(root,previous,measurement):
    from scipy.ndimage import gaussian_filter1d
    # Convert the remaining difference in full-frame display luma to an exposure
    # correction using the independently bracketed response of this camera.
    # The table is baked once. Runtime exposure has no feedback or frame history.
    fit=read(ART/"draft-track/fit.json")
    table=read(previous/"exposure-track.json")
    keys=fit["keys"]
    join=table["stageTFromFrame"]
    rows=read(measurement/"series.json")
    if len(rows)<=join or [r["frame"] for r in rows[:join+1]]!=list(range(join+1)):
        raise ValueError("refinement requires a continuous measured take through handover")
    expected=np.array(fit["target"])
    f=np.arange(join)
    response=np.interp(f,[k["frame"] for k in keys],[k["derivative"] for k in keys])
    # Match the real-time cloud state at the handover to avoid imposing an
    # artificially bright/dark final knot from the sparse probe.
    w=np.clip((f-(join-2*FPS))/(2*FPS),0,1)
    expected+=(rows[join]["mean"]-expected[-1])*w*w*(3-2*w)
    diff=expected-np.array([r["mean"] for r in rows[:join]])
    correction=gaussian_filter1d(response*diff,.9,mode="nearest")
    correction*=np.minimum(1.,f/FPS)
    exposures=np.array(table["anchorEV100"])+correction
    write_track(root,exposures,join)
    write(root/"fit-receipt.json",dict(minCorrectionEV=float(correction.min()),
                                       maxCorrectionEV=float(correction.max()),joinFrame=join))


def strip(root,view,track,stop):
    if not 0<stop<=LAST+1: raise ValueError(stop)
    table=read(track/"exposure-track.json")
    fixed=table["anchorEV100"]
    if (table["fps"]!=FPS or table["firstFrame"]!=0 or
            table["stageTFromFrame"]!=join_frame() or len(fixed)!=join_frame()):
        raise ValueError("track does not cover this film clock up to the Stage T handover")
    chunk=360
    size=(480,244)
    movie=cv2.VideoWriter(str(root/"ramp.mp4"),cv2.VideoWriter_fourcc(*"mp4v"),FPS,size)
    if not movie.isOpened():raise RuntimeError("video encoder unavailable")
    series=[]
    stills=[]
    try:
        for start in range(0,stop,chunk):
            frames=range(start,min(start+chunk,stop))
            p=root/f"chunk-{start:04d}"
            evs=[fixed[i] if i<len(fixed) else None for i in frames]
            for f,path,r in capture(p,view,frames,evs,size,actual_times=True):
                im=cv2.imread(str(path))
                movie.write(im)
                y=float(im.mean(axis=(0,1))@WEIGHTS)
                row=dict(frame=f,time=f/FPS,mean=y,ev=r["ev100"],lux=r["meter_lux"],
                         sun=r["sun_deg"],sceneLogY=r["frame_log_mean_cd_m2"])
                if view=="south" and f<=45*FPS:
                    row.update(x2.image_stats(im))
                series.append(row)
                if f in STILLS:
                    stills.append((path,f"{view}   {f/FPS:.2f} s    Sun {r['sun_deg']:.2f}"))
                else:path.unlink()
            write(root/"series.json",series)
    finally:
        movie.release()
    views.panel([stills[i:i+3] for i in range(0,len(stills),3)],root/"strip.jpg",360)
    result=metrics(series)
    write(root/"result.json",result)
    print(view,{k:v for k,v in result.items() if k!="negativeFrames"},flush=True)


def metrics(rows):
    y=np.array([s["mean"] for s in rows])
    ev=np.array([s["ev"] for s in rows])
    d=np.diff(y)
    draw=np.maximum.accumulate(y)-y
    end=int(draw.argmax())
    peak=int(y[:end+1].argmax())
    return dict(frames=len(y),first=y[0],last=y[-1],maxAdjacentEV=float(max(abs(np.diff(ev)))),
                worstStep=float(d.min()),worstFrame=rows[d.argmin()+1]["frame"],maxAdjacentMean=float(max(abs(d))),
                stepsBelowQuarter=int(np.sum(d<-.25)),negativeFrames=[rows[i+1]["frame"] for i in np.flatnonzero(d<-.25)],
                largestDecline=float(draw[end]),peakFrame=rows[peak]["frame"],troughFrame=rows[end]["frame"],
                passed=bool(min(d)>=-.25 and max(draw)<=.5))


def assess(root,track):
    from PIL import Image,ImageDraw
    table=read(track/"exposure-track.json")
    baseline=read(x2.ART/"dawn-24fps/east/series.json")
    full={}
    digest=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
    shots,_=film()
    inputs=[Path(shots.__file__),Path(shots.sky_clock.__file__),Path(shots.gl.__file__),
            shots.gl.GEMINI_TIMELINE,FILM_SET,views.SCENE,HOST]
    write(root/"sources.json",{str(p):digest(p) for p in inputs})
    im=Image.new("RGB",(1050,490),"white")
    d=ImageDraw.Draw(im)
    for level in range(0,161,20):
        y=428-level*2.4
        d.line((55,y,1018,y),fill="#dddddd")
        d.text((20,y-6),str(level),fill="#252525")
    for t in range(0,143,10):
        x=55+t*960/142
        d.text((x-5,435),str(t),fill="#252525")
    for t in [table["stageTFromFrame"]/FPS,shots.CHORUS]:
        x=55+t*960/142
        d.line((x,38,x,428),fill="#bbbbbb")
    for v,color in (("film","#8d2f65"),("east","#b97500"),("south","#257797")):
        rows=read(ART/v/"series.json")
        if [r["frame"] for r in rows]!=list(range(LAST+1)):raise ValueError((v,"incomplete series"))
        stats=metrics(rows)
        join=table["stageTFromFrame"]
        stats["maxAfterJoinStageTEvError"]=max(abs(r["ev"]-(12+.5*math.log2(max(r["lux"],1e-6)/1006.5))) for r in rows[join:])
        stats["beforeJoin"]=metrics(rows[:join+1])
        stats["afterJoin"]=metrics(rows[join:])
        if v=="film":
            cut=round(shots.CHORUS*FPS)
            stats["cutStep"]=rows[cut]["mean"]-rows[cut-1]["mean"]
            stats["take1AfterJoin"]=metrics(rows[join:cut])
            stats["take2"]=metrics(rows[cut:])
        if v=="south":
            night=rows[:45*FPS+1]
            stats["trueNight"]={k:[min(r[k] for r in night),max(r[k] for r in night)]
                                for k in ("background","upperSkyP98")}
            stats["trueNightWithinTenPercent"]=all(
                .9*reference<=lo<=hi<=1.1*reference for (lo,hi),reference in
                [(stats["trueNight"]["background"],45.),(stats["trueNight"]["upperSkyP98"],139.9)])
        if v=="east":
            a,b=1839,2050
            stats["oldDip"]={"from":rows[a],"to":rows[b],"oldFrom":baseline[a],"oldTo":baseline[b],
                             "worstDeclineWithin":metrics(rows[a:b+1])["largestDecline"]}
        cap=cv2.VideoCapture(str(ART/v/"ramp.mp4"))
        stats["movieFrames"]=int(cap.get(cv2.CAP_PROP_FRAME_COUNT))
        stats["movieFps"]=cap.get(cv2.CAP_PROP_FPS)
        cap.release()
        if stats["movieFrames"]!=LAST+1 or stats["movieFps"]!=FPS:raise ValueError((v,"movie length"))
        full[v]=stats
        d.line([(55+960*r["frame"]/LAST,428-2.4*r["mean"]) for r in rows],fill=color,width=2)
        d.text(({"east":230,"south":320,"film":420}[v],12),v,fill=color)
    d.text((55,12),"Mean display luma",fill="black")
    d.text((815,12),"Handover / take 2 marked",fill="#505050")
    d.text((900,458),"Film time (s)",fill="black")
    im.save(root/"curves.png")
    write(root/"gates.json",full)
    if not all(s["passed"] and s["maxAfterJoinStageTEvError"]<.0001 for s in full.values()): return 2
    if not full["south"]["trueNightWithinTenPercent"]: return 2
    return 0


def night_sample(photo,frame,ev):
    image=cv2.imread(str(photo))
    h,w=image.shape[:2]
    raw=photo.parent/"catalog-scene.rgba32f"
    scene=np.fromfile(raw,"<f4").reshape(h,w,4)[:,:,:3]*32768
    sky=(.32,.42,.102,.148) if frame==480 else (.10,.22,.22,.36)
    def roi(rect,array):
        x0,x1,y0,y1=rect
        return array[int(y0*h):int(y1*h),int(x0*w):int(x1*w)]
    med=np.median(roi(sky,image),axis=(0,1))
    hsv=cv2.cvtColor(np.float32([[med/255]]),cv2.COLOR_BGR2HSV)[0,0]
    row=dict(backgroundROI=sky,backgroundMedianRGB=med[::-1].tolist(),hueDegrees=float(hsv[0]),
             saturation=float(hsv[1]),ev=ev)
    if frame==480:
        lake=(.33,.72,.51,.69)
        ly=float(np.mean(roi(lake,scene)@WEIGHTS[::-1]))
        sy=float(np.mean(roi(sky,scene)@WEIGHTS[::-1]))
        row.update(lakeROI=lake,lakeCdM2=ly,skyCdM2=sy,stopsUnder=float(np.log2(sy/ly)),
                   blackFraction=float(np.mean(roi(lake,image).max(axis=-1)==0)))
    raw.unlink()
    (photo.parent/"catalog-beam.rgba16f").unlink(missing_ok=True)
    return row


def stills(root,track):
    stops=read(track/"exposure-track.json")["anchorEV100"]
    panels=[]
    night={}
    for f in STILLS:
        p=root/f"f{f:04d}"
        ev=stops[f] if f<len(stops) else None
        photometry=f in (480,1128)
        with patch.dict(os.environ,{"WARVK_CATALOG_PHOTOMETRY":"1"} if photometry else {}):
            _,photo,r=next(capture(p,"film",[f],[ev],(1902,963)))
        panels.append((photo,f"{f/FPS:.2f} s   frame {f}   EV {r['ev100']:.2f}"))
        if photometry:
            night[str(f)]=night_sample(photo,f,r["ev100"])
    write(root/"night.json",night)
    views.panel([panels[i:i+3] for i in range(0,len(panels),3)],root/"film-stills.jpg",590)


def bounds(root):
    # Make the southern opening and compulsory handover directly comparable at
    # exactly the resolution of the published X2 Middle look.
    rows=[]
    for f,ev in [(0,-6.1),(45*FPS,-6.1),(45*FPS,-5.9),(join_frame(),None)]:
        p=root/f"f{f}-{ev}"
        _,path,r=next(capture(p,"south",[f],[ev],(1280,648)))
        rows.append(dict(frame=f,ev=r["ev100"],**x2.image_stats(cv2.imread(str(path)))))
    write(root/"bounds.json",rows)


def diagnose_east(root):
    old=read(x2.ART/"dawn-24fps/east/series.json")
    ev0=old[1839]["ev"]
    result=[]
    dark=x2.DEFAULT_METER_LOOK
    no_air={**dark,"greenRayleigh":0,"redRayleigh":0,"sodiumRayleigh":0,"continuumCdM2":0}
    for f in (1839,2050):
        p=root/f"f{f}"
        old_ev=old[f]["ev"]
        cases=[("X2",old_ev,dark),("locked",ev0,dark),("noAirglow",old_ev,no_air),
               ("StageT",None,dark),("repeat",old_ev,dark)]
        items=capture(p,"east",[f]*len(cases),[x[1] for x in cases],star_keys=[x[2] for x in cases])
        for (label,_,_),(_,path,r) in zip(cases,items,strict=True):
            result.append(dict(frame=f,arm=label,mean=float(cv2.imread(str(path)).mean(axis=(0,1))@WEIGHTS),
                meterLux=r["meter_lux"],ev=r["ev100"],logMeanCdM2=r["frame_log_mean_cd_m2"]))
    write(root/"diagnosis.json",result)


def silhouette(root,track):
    scene=read(FILM_SET)
    if not any(o["asset"]=="statue" for o in scene["instances"]): raise ValueError("no statue in reference set")
    scene["instances"]=[o for o in scene["instances"] if o["asset"]!="statue"]
    for asset in scene["assets"]:
        asset["path"]=str((FILM_SET.parent/asset["path"]).resolve())
    variant=root/"without-statue.json"
    write(variant,scene)
    table=read(track/"exposure-track.json")["anchorEV100"]
    result=[]
    photos=[]
    for f in [1320,1380,1502,1632,1776]:
        pair=[]
        for tag,manifest in [("complete",FILM_SET),("removed",variant)]:
            _,pic,_=next(capture(root/f"f{f}-{tag}","film",[f],[table[f]],(960,486),scene=manifest))
            pair.append(pic)
        im,background=[cv2.imread(str(p)) for p in pair]
        y=im@WEIGHTS
        sky=background@WEIGHTS
        mask=(sky-y>5).astype("uint8")
        count,labels,stats,_=cv2.connectedComponentsWithStats(mask,connectivity=8)
        row=dict(frame=f,time=f/FPS,changed=int(mask.sum()),largestComponent=0)
        if count>1:
            k=1+stats[1:,4].argmax()
            body=labels==k
            rect=stats[k,:4]
            row.update(largestComponent=int(body.sum()),bbox=rect.tolist(),
                       bodyMean=float(y[body].mean()),behindMean=float(sky[body].mean()),
                       meanContrast=float((sky[body]-y[body]).mean()))
        result.append(row)
        photos.append([(p,f"{f/FPS:.2f} s   {tag}") for p,tag in zip(pair,("figure","figure removed"))])
    write(root/"silhouette.json",result)
    views.panel(photos,root/"silhouette.jpg",460)


def main():
    global ART
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("action",choices=("build","freeze","tests","probe","night","response","fit",
                    "refine","strip","stills","silhouette","bounds","diagnose","assess","gradient","lake"))
    ap.add_argument("label",nargs="?")
    ap.add_argument("--view",choices=("east","south","film"))
    ap.add_argument("--track",default="track",help="Track in this run, or 'published' for the delivered track")
    ap.add_argument("--measurement",default="east-calibration")
    ap.add_argument("--run",help="Use a fresh group of receipts inside rt_stage_x3, with the frozen X3 host")
    ap.add_argument("--count",type=int,default=LAST+1)
    a=ap.parse_args()
    if a.action=="strip" and not a.view: ap.error("strip requires --view")
    if a.action not in ("build","freeze","tests") and not a.label: ap.error("a fresh output label is required")
    if a.run:
        ART=ARCHIVE/views.label(a.run)
        if a.action=="freeze": ap.error("verification runs use the archived host")
    ART.mkdir(exist_ok=True)
    e.available()
    if a.action=="build":
        e.ART=ART
        e.build()
    elif a.action=="freeze":
        e.freeze(e.HOST,HOST.parent)
    elif a.action=="tests":
        env=dict(os.environ,PATH=os.pathsep.join((str(e.LLVM),str(e.SDK),os.environ["PATH"])))
        with e.lease("game"),(ART/"tests.log").open("w") as log:
            subprocess.run(["meson","test","-C",e.BUILD,"--no-rebuild","--print-errorlogs"],
                env=env,stdout=log,stderr=subprocess.STDOUT,check=True,timeout=168)
    else:
        root=ART/views.label(a.label)
        track=ARCHIVE/"track" if a.track=="published" else ART/views.label(a.track)
        root.mkdir()
        if a.action=="probe": probe(root)
        elif a.action=="night": night_checks(root)
        elif a.action=="response": response_probe(root)
        elif a.action=="fit": make_track(root)
        elif a.action=="refine": refine(root,track,ART/views.label(a.measurement))
        elif a.action=="strip": strip(root,a.view,track,a.count)
        elif a.action=="stills": stills(root,track)
        elif a.action=="silhouette": silhouette(root,track)
        elif a.action=="bounds": bounds(root)
        elif a.action=="diagnose": diagnose_east(root)
        elif a.action=="assess": return assess(root,track)
        elif a.action=="gradient": x2.gradient(root,HOST)
        elif a.action=="lake":
            from rt_stage_x2_film_checks import run
            run("lake",root,HOST,False)
        else: ap.error("unknown action")


if __name__=="__main__":
    sys.exit(main())
