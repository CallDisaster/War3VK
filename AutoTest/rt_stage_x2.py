"""Measure Sonne night looks on the no-game host, under the shared build/game leases."""
import argparse
import hashlib
import os
from pathlib import Path
from functools import lru_cache
import sys
import time
import subprocess
import struct

import cv2
import numpy as np

import rt_stage_e
import rt_stage_e2 as e
import rt_stage_x_views as views
from rt_stage_x_views import config, read, render, write

ART = views.ART.parent / "rt_stage_x2"
BASE = views.ART / "host-filtered" / e.HOST.name
FILM = Path("E:/Work/War3MapDev/GurreLieder_Showcase/film")
FPS = 24
NFRAMES = 140 * FPS + 1
GEO = {"east": (90, 5, 88), "south": (180, 20, 88), "tarn": (180, -10, 76)}
LOOKS = {
    "photograph": dict(nightEV100=-7.2, nightAdaptationFraction=.95, nightAdditionalLux=.00026,
                       saturation=1.35, contrast=1.12, hAlphaScale=24,
                       greenRayleigh=600, redRayleigh=120, sodiumRayleigh=110, continuumCdM2=.000020),
    "middle": dict(nightEV100=-6.1, nightAdaptationFraction=.90, nightAdditionalLux=.00030,
                   saturation=1.20, contrast=1.17, hAlphaScale=6,
                   greenRayleigh=300, redRayleigh=65, sodiumRayleigh=55, continuumCdM2=.000028),
    "dark": dict(nightEV100=-5.3, nightAdaptationFraction=.85, nightAdditionalLux=.00028,
                 saturation=1.08, contrast=1.25, hAlphaScale=1.5,
                 greenRayleigh=200, redRayleigh=45, sodiumRayleigh=45, continuumCdM2=.000035)
}
FILTERED_DARK = {**LOOKS["dark"],"nightEV100":-3.3,"nightAdaptationFraction":.95,
                 "nightAdditionalLux":.0035,"nightReferenceLux":.000983}
MOTION_LOOK = {**LOOKS["dark"],"nightEV100":-2.2,"nightAdaptationFraction":.98,
               "nightAdditionalLux":.013}
DEFAULT_METER_LOOK = {**LOOKS["dark"],"nightEV100":-3.7,"nightAdaptationFraction":.95,
                      "nightAdditionalLux":.003482}


@lru_cache(maxsize=1)
def film():
    # Keep imports read-only even when the film has a stale .pyc.
    sys.dont_write_bytecode = True
    sys.path.insert(0, str(FILM))
    os.environ["GURRE_SUN"] = "v3A"
    import shots
    return shots


def setup(folder, view, times, *, elevations=None, stars=None, warmup=1):
    shots = film()
    clock = shots.CLOCK
    suns = elevations if elevations is not None else [clock.sun_elevation(t) for t in times]
    bearing, pitch, fov = GEO[view]
    north = shots.STARS_NORTH_AZ
    # X fixture takes camera compass angles relative to world +Y.
    eye = (-3050, 1945, 1995) if view == "tarn" else (-2194, 1152, 2100)
    look = dict(northAzimuthDeg=north, epochYear=shots.sky_clock.EPOCH_YEAR)
    look.update(stars or {})
    cfg = config(folder, bearing+90-north, pitch, fov, suns, eye=eye, meter=True, stars=look, warmup=warmup)
    start = times[0]
    cfg["capture"]["startTime"] = start
    track = []
    for i, (t, z) in enumerate(zip(times, suns, strict=True)):
        # Diagnostic elevations may be a sparse sweep. The production clock runs at 24 fps.
        track.append(dict(t=start+i/FPS, sun=dict(elevationDeg=z, azimuthDeg=shots.sun_az(t)),
                          stars=dict(localSiderealTimeHours=clock.lst(t))))
    write(folder/"timeline.json", track)
    write(folder/"config.json", cfg)
    return cfg


def probe(folder, host):
    elevations = [-21,-20,-18,-16,-15,-14,-13,-12,-11,-10,-9,-8,-7,-6,-5,-4.5,-4,-3.5,-3,-2.5,-2,-1.85,-1,0,1,2.5]
    for view in ("east", "south"):
        p = folder/view
        p.mkdir()
        setup(p, view, [i/FPS for i in range(len(elevations))], elevations=elevations)
        render(p, host, (480,244))


def motion_probe(folder, host):
    # Include the two sides of the observed worst meter step at frame 1596.
    times=[0,45,50,55,60,63,66,1595/24,1596/24,69,72,75,80,84,90,100,110,130,140]
    presets={"dark":LOOKS["dark"],"motion":MOTION_LOOK,"authorDefaults":DEFAULT_METER_LOOK}
    from copy import deepcopy
    output={}
    for view in ("east","south"):
        path=folder/view
        path.mkdir()
        cfg=setup(path,view,times)
        samples=read(path/"timeline.json")
        track=[]
        for sample in samples:
            for preset in presets.values():
                row=deepcopy(sample)
                row["t"]=len(track)/FPS
                row["stars"].update(preset)
                track.append(row)
        cfg["fixtureLongExposureSeries"]=True
        cfg["capture"]["maxFrames"]=len(track)
        write(path/"timeline.json",track)
        write(path/"config.json",cfg)
        render(path,host,(480,244))
        for i,image in enumerate(sorted((path/"capture").glob("frame_*.png"))):
            name=list(presets)[i%len(presets)]
            m=float(cv2.imread(str(image)).mean(axis=(0,1))@[.0722,.7152,.2126])
            output.setdefault(view,{}).setdefault(name,[]).append([times[i//len(presets)],m])
            image.unlink()
        write(folder/"probe.json",output)


def image_stats(image):
    # A fixed dark-sky patch in the summit view, and the 98th percentile of
    # the smoothed upper sky (suppress individual bright catalogue stars).
    h,w = image.shape[:2]
    patch = image[int(.10*h):int(.22*h),int(.78*w):int(.94*w)]
    luma = image @ [.0722,.7152,.2126]
    broad = cv2.GaussianBlur(luma,(0,0),max(2,w/160))
    return dict(background=float(np.median(patch @ [.0722,.7152,.2126])),
                upperSkyP98=float(np.percentile(broad[:int(.38*h)],98)),
                mean=float(luma.mean()))


def looks(folder, host):
    from scipy.optimize import brentq
    clock = film().CLOCK
    t0 = brentq(lambda t:clock.sun_elevation(t)+20,0,45)
    sheet = [[] for _ in LOOKS]
    result = {}
    for view in ("south", "tarn"):
        p = folder/view
        p.mkdir()
        tt = [t0]*len(LOOKS)
        setup(p,view,tt)
        timeline=read(p/"timeline.json")
        for row,preset in zip(timeline,LOOKS.values(),strict=True):
            row["stars"].update(preset)
        write(p/"timeline.json",timeline)
        render(p,host,(1280,648))
        data=e.rows(p/"capture/spectral.jsonl")
        for i,(name,stats) in enumerate(zip(LOOKS,data,strict=True)):
            path=p/"capture"/f"frame_{i+1:06d}.png"
            result.setdefault(name,{})[view]=dict(**image_stats(cv2.imread(str(path))),ev=stats["ev100"])
            sheet[i].append((path,f"{name}   {view}   Sun -20 deg"))
    write(folder/"looks.json",result)
    write(folder/"keys.json",LOOKS)
    views.panel(sheet,folder/"looks.jpg",610)
    ref=(views.DATA/"reference/sanencuo_reference.webp").as_uri()
    (folder/"private-comparison.html").write_text(
        '<meta charset=utf-8><title>Sonne / 三嗯措</title><body style="background:#111;color:white">'
        '<main style="display:flex;align-items:center"><img style="width:50%" src="'+ref+
        '"><img style="width:50%" src="looks.jpg"></main>Private reference / Sonne night presets',encoding="utf-8")


def calibration(folder, host):
    from scipy.optimize import brentq
    zs=np.linspace(-21,2.5,189)
    times=np.arange(len(zs))/FPS
    cfg=setup(folder,"south",times,elevations=zs,stars=LOOKS["dark"])
    cfg["fixtureLongExposureSeries"]=True
    write(folder/"config.json",cfg)
    render(folder,host,(320,164))
    rows=e.rows(folder/"capture/spectral.jsonl")
    if len(rows)!=len(zs):
        raise ValueError("incomplete calibration")
    lux=np.array([r["meter_lux"] for r in rows])
    errors=[abs(r["ev100"]-exposure(r["meter_lux"],LOOKS["dark"])) for r in rows]
    if max(errors)>.0001:
        raise ValueError(("GPU exposure",max(errors)))
    joins={}
    for name,stars in LOOKS.items():
        def difference(z):
            l=float(np.exp2(np.interp(z,zs,np.log2(lux))))
            return night_ev(l,stars)-(12+.5*np.log2(l/1006.5))
        joins[name]={}
        width=stars.get("nightJoinWidthEV",.12)
        for label_,gap in (("start",-width),("cross",0),("fullyStageT",width)):
            joins[name][label_]=float(brentq(lambda z:difference(z)-gap,-21,2.5)) if difference(2.5)>=gap else None
    write(folder/"calibration.json",dict(maxGpuEvError=max(errors),knots=[(float(z),float(l)) for z,l in zip(zs,lux)],joins=joins))
    for image in (folder/"capture").glob("frame_*.png"):
        image.unlink()


def audit(folder,host):
    from unittest.mock import patch
    # Identical camera, time, solar geometry and EV. Rectangles are inside
    # the cloud deck and the orange band respectively in the southern view.
    no_light=dict(intensity=0,greenRayleigh=0,redRayleigh=0,sodiumRayleigh=0,continuumCdM2=0,
                  zodiacalPoleS10=0,scatteredStarlightScale=0)
    cases=[
        ("photograph",{}, {}, {}),
        ("diffuse-only",{}, {},dict(spectralDiagnostic="diffuseOnly")),
        ("red-sodium-off",dict(redRayleigh=0,sodiumRayleigh=0),{},{}),
        ("green-off",dict(greenRayleigh=0),{},{}),
        ("all-airglow-off",dict(greenRayleigh=0,redRayleigh=0,sodiumRayleigh=0,continuumCdM2=0),{},{}),
        ("atmosphere-only",no_light,{},{}),
        ("single-only",no_light,dict(scatteringDiagnostic="single"),{}),
        ("dark-gels",LOOKS["dark"],{},{}),
    ]
    results={}
    with patch.dict(os.environ,{"WARVK_CATALOG_PHOTOMETRY":"1"}):
        for name,source,atmosphere,clouds in cases:
            p=folder/name
            p.mkdir()
            cfg=setup(p,"south",[0],elevations=[-21],stars={**LOOKS["photograph"],**source})
            cfg["stars"]["photographicExposure"]=False
            cfg["atmosphere"].update(anchorEV100=-7.2,adaptationFraction=0,**atmosphere)
            cfg["clouds"].update(clouds)
            write(p/"config.json",cfg)
            photo=render(p,host,(960,486))
            display=cv2.imread(str(photo))[:,:,::-1]
            raw=p/"capture/catalog-scene.rgba32f"
            linear=np.fromfile(raw,"<f4").reshape(486,960,4)[:,:,:3]*32768
            row=e.rows(p/"capture/spectral.jsonl")[0]
            result={k:row[k] for k in ("ev100","meter_lux","sky_mean_cd_m2","direct_horizontal_lux")}
            for region,(x0,x1,y0,y1) in {"cloud":(.57,.73,.74,.82),"band":(.78,.94,.645,.665),
                                          "high":(.78,.94,.10,.22)}.items():
                roi=np.s_[int(y0*486):int(y1*486),int(x0*960):int(x1*960),:]
                rgb=linear[roi].mean(axis=(0,1),dtype=np.float64)
                result[region]=dict(rgbLinear=rgb.tolist(),Y=float(rgb@[.2126,.7152,.0722]),
                                    displayRGB=display[roi].mean(axis=(0,1)).tolist())
            results[name]=result
            write(folder/"audit.json",results)
            raw.unlink()
            (p/"capture/catalog-beam.rgba16f").unlink()


def night_ev(lux, stars):
    return float(stars["nightEV100"] + stars["nightAdaptationFraction"] *
                 np.log2((max(lux,1.e-6)+stars["nightAdditionalLux"])/
                         (stars.get("nightReferenceLux",.000001)+stars["nightAdditionalLux"])))


def exposure(lux, stars):
    day=12+.5*np.log2(max(lux,1.e-6)/1006.5)
    night=night_ev(lux,stars)
    width=stars.get("nightJoinWidthEV",.12)
    return float(min(night,day)-max(0,width-abs(night-day))**2/(4*max(width,1.e-6)))


def meter_chunk(source, indices):
    # Both film cameras have the same altitude. The atmospheric meter
    # integrates the full hemisphere and is independent of viewing direction.
    series=source/"east"/"series.json"
    if series.is_file():
        rows=read_series(series)
        sampled=[rows[i] for i in indices]
        if any(r["frame"]!=i for r,i in zip(sampled,indices,strict=True)):
            raise ValueError("meter receipt frame mismatch")
        return [dict(meter_lux=r["lux"]) for r in sampled]
    first=indices.start//480*480
    path=source/"east"/f"chunk-{first:04d}"/"capture/spectral.jsonl"
    deadline=time.monotonic()+600
    while True:
        e.available()
        if path.is_file():
            with path.open(encoding="utf-8") as f:
                lines=f.readlines()
            end=indices.stop-first
            if len(lines)>=end and lines[end-1].endswith("\n"):
                import json
                data=[json.loads(lines[i-first]) for i in indices]
                if any(abs(r["time"]-i/FPS)>.000001 for i,r in zip(indices,data,strict=True)):
                    raise ValueError("baked meter frame mismatch")
                return data
        if time.monotonic()>=deadline:
            raise TimeoutError(f"missing candidate meter frames {indices} in {path}")
        time.sleep(2)


@lru_cache(maxsize=1)
def read_series(path):
    return read(path)


def ramp(folder, host, view, stars=None, *, baked=None, chunk=48, count=NFRAMES, begin=0,resume=False):
    size = (480, 244)
    shots = film()
    digest = hashlib.sha256(host.read_bytes()).hexdigest()
    movie=folder/"ramp.mp4"
    previous=None
    destination=movie
    if resume:
        # Keep the last readable prefix across repeated cooperative stops.
        # Only replace the published movie after the whole view has been written.
        from tempfile import NamedTemporaryFile
        for existing in [movie,*folder.glob("resumed-*.mp4")]:
            if not existing.is_file(): continue
            source=cv2.VideoCapture(str(existing))
            if source.isOpened() and (previous is None or
                    source.get(cv2.CAP_PROP_FRAME_COUNT)>previous.get(cv2.CAP_PROP_FRAME_COUNT)):
                if previous is not None: previous.release()
                previous=source
            else:
                source.release()
        with NamedTemporaryFile(dir=folder,prefix="resumed-",suffix=".mp4",delete=False) as temp:
            destination=Path(temp.name)
    writer = cv2.VideoWriter(str(destination), cv2.VideoWriter_fourcc(*"mp4v"), FPS, size)
    if not writer.isOpened():
        raise RuntimeError("could not open movie")
    frames = []
    thumbs = []
    try:
        for first in range(begin,begin+count,chunk):
            p = folder/f"chunk-{first:04d}"
            indices = range(first,min(first+chunk,begin+count))
            if resume and (p/"measured.json").is_file():
                saved=read(p/"measured.json")
                if [r["frame"] for r in saved]!=list(indices) or previous is None:
                    raise ValueError(("incomplete saved chunk",p))
                for row in saved:
                    ok,im=previous.read()
                    if not ok: raise ValueError(("partial movie missing frame",row["frame"]))
                    writer.write(im)
                frames.extend(saved)
                for path in sorted((p/"capture").glob("frame_*.png")):
                    row=saved[int(path.stem.split("_")[-1])-1]
                    thumbs.append((path,f"{row['time']:.2f} s    Sun {row['sun']:.2f} deg"))
                continue
            flagged=resume and (p/"budget-boundary.txt").is_file()
            p.mkdir(exist_ok=flagged)
            times = [i/FPS for i in indices]
            cfg=setup(p, view, times, stars=stars)
            if chunk>48:
                cfg["fixtureLongExposureSeries"]=True
            if baked:
                # Frozen X has the old angle blend. Feed the same physical
                # result through its existing illuminance law with k=0.
                track=read(p/"timeline.json")
                for reading,row in zip(meter_chunk(baked,indices),track,strict=True):
                    row["stars"]["photographicExposure"]=False
                    row["atmosphere"]=dict(adaptationFraction=0,
                                          anchorEV100=exposure(reading["meter_lux"],stars))
                write(p/"timeline.json",track)
            write(p/"config.json",cfg)
            render(p, host, size)
            stats = e.rows(p/"capture/spectral.jsonl")
            photos = sorted((p/"capture").glob("frame_*.png"))
            for i, t, row, path in zip(indices,times,stats,photos,strict=True):
                if abs(row["time"]-t)>1e-6 or abs(row["sun_deg"]-shots.CLOCK.sun_elevation(t))>.0001:
                    raise ValueError((i,t,row["time"],row["sun_deg"]))
                if stars and abs(exposure(row["meter_lux"],stars)-row["ev100"])>.0001:
                    raise ValueError(("meter mismatch",i,row))
                im = cv2.imread(str(path))
                writer.write(im)
                mean = float(im.mean(axis=(0,1)) @ [.0722,.7152,.2126])
                frames.append(dict(frame=i,time=t,sun=row["sun_deg"],lst=shots.CLOCK.lst(t),
                                   ev=row["ev100"],lux=row["meter_lux"],mean=mean))
                if i in (0,1080,1440,1680,1920,2160,2554,2880,3360) or (begin and (i-begin)%16==0):
                    thumbs.append((path,f"{t:.2f} s    Sun {row['sun_deg']:.2f} deg"))
                else:
                    path.unlink()
            if first % 480 == 0:
                print(view, len(frames), flush=True)
            write(p/"measured.json",frames[-len(times):])
    finally:
        writer.release()
        if previous is not None: previous.release()
    if resume:
        destination.replace(movie)
    write(folder/"series.json",frames)
    views.panel([thumbs[i:i+3] for i in range(0,len(thumbs),3)],folder/"strip.jpg",320)
    change = np.diff([r["mean"] for r in frames])
    ev = np.diff([r["ev"] for r in frames])
    bad = np.flatnonzero(change < -.25)
    summary = dict(hostSHA256=digest,frames=len(frames),view=view,maxAdjacentEV=float(max(abs(ev))),
                   maxAdjacentMean=float(max(abs(change))),worstDrop=float(min(change)),
                   worstFrame=int(begin+change.argmin()+1),negativeBeyondQuarter=[int(begin+i+1) for i in bad],
                   startMean=frames[0]["mean"],endMean=frames[-1]["mean"])
    write(folder/"result.json",summary)
    return not len(bad)


def core_night(folder,host):
    # Match the owner's saved 47 s camera, including the authored grade.
    # Both arms use the corrected physical scale and the same fixed EV.
    from unittest.mock import patch
    cfg_path=Path("D:/Video/GurreLieder_Cinema/claude/night03/blue_probe/_job_base_t1_A_01128/config_000.json")
    results={}
    photos=[]
    cases=[("core",None,{}),("tarn",None,{}),("zero-input",-25,dict(intensity=0,hAlphaScale=0,
            greenRayleigh=0,redRayleigh=0,sodiumRayleigh=0,continuumCdM2=0,zodiacalPoleS10=0,scatteredStarlightScale=0)),
           ("no-dust",None,dict(zodiacalPoleS10=0)),("no-scattered-stars",None,dict(scatteredStarlightScale=0))]
    if host==BASE.resolve():
        cases=cases[:3]
    for name,z,extra in cases:
        p=folder/name
        p.mkdir()
        cfg=read(cfg_path)
        track=read(cfg_path.parent/cfg["timeline"])
        cfg["timeline"]="timeline.json"
        cfg["capture"].update(maxFrames=1,warmupFrames=2)
        for state in (cfg,*track):
            state.setdefault("atmosphere",{}).update(worldToKmScale=.000025,measure=True,
                                      exposureMode="illuminance",anchorEV100=-6,adaptationFraction=0,nightFloorCdM2=0)
            state.setdefault("stars",{}).update(photographicExposure=False,**extra)
            if z is not None:
                state.setdefault("sun",{})["elevationDeg"]=z
            if name=="tarn":
                a=np.radians(film().STARS_NORTH_AZ-180.)
                v=np.radians(-10)
                eye=np.array([-3050.,1945.,1995.])
                d=np.array([np.cos(v)*np.cos(a),np.cos(v)*np.sin(a),np.sin(v)])
                state.setdefault("camera",{}).update(eye=eye.tolist(),target=(eye+1000*d).tolist(),fovDeg=76)
        write(p/"config.json",cfg)
        write(p/"timeline.json",track)
        with patch.dict(os.environ,{"WARVK_CATALOG_PHOTOMETRY":"1"}):
            photo=render(p,host,(1280,648))
        raw=p/"capture/catalog-scene.rgba32f"
        linear=np.fromfile(raw,"<f4").reshape(648,1280,4)[:,:,:3]*32768
        rgb=cv2.imread(str(photo))[:,:,::-1]
        # Upper central sky is above all mountains in the core camera.
        ys,xs=slice(24,220),slice(200,1080)
        patch_rgb=rgb[ys,xs]
        source=linear[ys,xs]
        y=source@[.2126,.7152,.0722]
        levels=np.percentile(y,[5,45,55,95])
        masks={"dark05":y<=levels[0],"middle":(y>=levels[1])&(y<=levels[2]),"top05":y>=levels[3]}
        stats=e.rows(p/"capture/spectral.jsonl")[0]
        results[name]=dict(sun=stats["sun_deg"],lux=stats["meter_lux"],ev=stats["ev100"],
             skyPeakLinear=float(np.max(source)),meanSkyY=float(y.mean()),
             **{k:patch_rgb[v].mean(axis=0).tolist() for k,v in masks.items()})
        raw.unlink()
        (p/"capture/catalog-beam.rgba16f").unlink()
        photos.append((photo,name))
        write(folder/"core.json",results)
    views.panel([photos[i:i+2] for i in range(0,len(photos),2)],folder/"core-controls.jpg",480)


def gradient(folder,host):
    # A bounded smooth band crossing several FP16 glare code boundaries.
    # The atlas is stored in absolute luminance units just like the real atlas.
    width,height=1024,512
    file=folder/"smooth.atlas"
    ra=(.5-(np.arange(width)+.5)/width)*2*np.pi
    y=.0027+.0024*np.sin(ra-np.radians(264))
    atlas=np.zeros((height,width,4),dtype="<f2")
    atlas[:,:,:3]=y[None,:,None]*np.array([1.08,1.,.83])
    file.write_bytes(struct.pack("<8sII",b"WVKSKY01",width,height)+atlas.tobytes())
    file.with_suffix(".figures").write_bytes(struct.pack("<8sII",b"WVKFIG01",width,height)+bytes(width*height))
    file.with_suffix(".stars").write_bytes(struct.pack("<8sII7f",b"WVKSTR01",1,1,*([0]*7)))
    times=[i/FPS for i in range(4)]
    sky=dict(atlas=str(file),pointSources=False,intensity=1,greenRayleigh=0,redRayleigh=0,sodiumRayleigh=0,
             continuumCdM2=0,zodiacalPoleS10=0,scatteredStarlightScale=0,saturation=1,contrast=1,
             photographicExposure=False)
    cfg=config(folder,180,50,70,[-35]*4,stars=sky,scene=False,clouds=False,meter=True,warmup=1)
    cfg["capture"]["startTime"]=0
    track=read(folder/"timeline.json")
    cases=[(-6,0),(-6,.24),(-8,0),(-8,.24)]
    for row,(ev,bloom) in zip(track,cases,strict=True):
        row["atmosphere"]=dict(anchorEV100=ev,adaptationFraction=0)
        row["grade"]=dict(bloomIntensity=bloom)
    write(folder/"config.json",cfg)
    write(folder/"timeline.json",track)
    render(folder,host,(1902,963))
    result={}
    for i,(ev,bloom) in enumerate(cases):
        path=folder/"capture"/f"frame_{i+1:06d}.png"
        rgb=cv2.imread(str(path))[:,:,::-1].astype('i2')
        band=rgb[450:510,320:1580]
        diff=np.abs(np.diff(band,axis=1))
        result[f"ev{ev}-bloom{bloom}"]=dict(maxStep=int(diff.max()),overTwo=int(np.count_nonzero(diff>2)),
                        channelRange=(band.max(axis=(0,1))-band.min(axis=(0,1))).tolist())
    write(folder/"gradient.json",result)
    if host!=BASE.resolve() and any(v["maxStep"]>2 or min(v["channelRange"])<4 for v in result.values()):
        raise ValueError("smooth sky gradient failed at display precision")


def suite(action, out, host, meter_run,resume=False):
    if action == "validation":
        for mode in ("validation", "validation-rt"):
            p = out/mode
            p.mkdir()
            cfg=setup(p, "south", [0,1/FPS,2/FPS])
            cfg["grade"].update(contrast=1.1,bloomIntensity=.24)
            write(p/"config.json",cfg)
            render(p, host, (960,486), validation=True, lit=mode.endswith("-rt"))
    elif action == "probe":
        probe(out, host)
    elif action == "motion-probe":
        motion_probe(out,host)
    elif action == "looks":
        looks(out, host)
    elif action == "calibrate":
        calibration(out,host)
    elif action == "audit":
        audit(out,host)
    elif action == "core":
        core_night(out,host)
    elif action == "gradient":
        gradient(out,host)
    elif action == "cost":
        from rt_stage_x_sequence import cost
        cost(out,host)
    elif action in ("ramp","ramp-dark","ramp-motion","ramp-baked","base-window","old-control"):
        passed = []
        for view in ("east", "south"):
            p = out/view
            if resume and (p/"result.json").is_file():
                result=read(p/"result.json")
                passed.append(not result["negativeBeyondQuarter"])
                continue
            p.mkdir(exist_ok=resume)
            baked=action in ("ramp-baked","base-window")
            stars=FILTERED_DARK if baked else DEFAULT_METER_LOOK if action=="ramp-motion" else LOOKS["dark"] if action=="ramp-dark" else None
            source=ART/views.label(meter_run) if baked else None
            short=action in ("base-window","old-control")
            passed.append(ramp(p,host,view,stars,baked=source,chunk=480 if action in ("ramp-dark","ramp-motion") else 48,
                               count=48 if short else NFRAMES,
                               begin=67*FPS if action=="old-control" else 1584 if short else 0,resume=resume))
        if not all(passed):
            raise SystemExit(2)
    elif action == "parity":
        views.parity(out, host)
    else:
        raise ValueError(action)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("action")
    ap.add_argument("name", nargs="?")
    ap.add_argument("--host", type=Path, default=e.HOST)
    ap.add_argument("--meter-run",default="candidate-film")
    ap.add_argument("--resume",action="store_true",help="resume a stopped ramp from its measured chunks and movie")
    a = ap.parse_args()
    ART.mkdir(exist_ok=True)
    if a.action in ("build","no-work"):
        e.ART = ART if a.action=="build" else ART/"rebuild"
        e.ART.mkdir(exist_ok=True)
        return e.build()
    if a.action=="fixture-build":
        env=dict(os.environ,PATH=os.pathsep.join((str(e.LLVM),str(e.SDK),os.environ["PATH"])))
        with e.lease("build"), (ART/"fixture-build.log").open("w") as log:
            subprocess.run(["ninja","-C",str(e.BUILD),"-j2","tools/render_host/dxvk_core/warvk-rt-device-test.exe"],
                           env=env,check=True,creationflags=subprocess.BELOW_NORMAL_PRIORITY_CLASS,
                           stdout=log,stderr=subprocess.STDOUT)
        return
    if a.action == "tests":
        rt_stage_e.ART = ART
        sys.exit(rt_stage_e.execute_action(a))
    if a.action == "freeze":
        return e.freeze(a.host.resolve(), ART/"host-x2")
    folder = ART/views.label(a.name)
    if a.resume and not a.action.startswith("ramp"):
        ap.error("--resume requires a ramp")
    folder.mkdir(exist_ok=a.resume)
    suite(a.action, folder, a.host.resolve(),a.meter_run,a.resume)


if __name__ == "__main__":
    main()
