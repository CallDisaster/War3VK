"""Native-size Sonne camera checks. Read the filmed poses without changing their files."""
import argparse
import copy
import os
from pathlib import Path
from unittest.mock import patch

import cv2
import numpy as np

import rt_stage_x2 as stage

ROOT = Path("D:/Video/GurreLieder_Cinema/claude")
JOBS = {
    "lake": "night04/open_tests/_job_a_h85_p7_t1_A_00120",
    "ridge": "night04/_job_core2_t1_A_00120",
    "bulge": "night03/blue_probe/_job_base_t1_A_01128",
}


def srgb_decode(rgb):
    return np.where(rgb <= .04045, rgb/12.92, ((rgb+.055)/1.055)**2.4)


def review(root):
    """Review the archived controls using the same pixel masks in both arms."""
    results={"ridge":[],"bulge":[],"series":{}}
    for i,z in enumerate([-20,-15,-10],1):
        name=f"frame_{i:06d}.png"
        im,sky=[cv2.imread(str(root/v/"capture"/name)).astype("i2")
                for v in ("ridge-1380","ridge-1380-open")]
        delta=np.abs(im-sky).max(axis=2)
        region=delta[120:850,:]>=4
        y=(im@[.0722,.7152,.2126])[120:850][region]
        s=(sky@[.0722,.7152,.2126])[120:850][region]
        results["ridge"].append(dict(sun=z,changedPixels=len(y),visibleMean=float(y.mean()),
               skyBehindMean=float(s.mean()),brighterThanSkyFraction=float(np.mean(y>s+1)),
               upperBandChanged=int(np.count_nonzero(delta[320:550,130:630]>=4))))
    stage.views.panel([[(root/n/"capture"/f"frame_{i:06d}.png",f"{n}   Sun {z} deg")
                       for n in ("ridge-1380-base","ridge-1380","ridge-1380-open")]
                      for i,z in enumerate([-20,-15,-10],1)],root/"ridge-proof.jpg",420)
    for n in ("physics-bulge","final-bulge","graded-bulge"):
        for i,ev in [(1,-6),(3,-8)]:
            def band(j):
                p=root/n/"capture"/f"frame_{j:06d}.png"
                im=cv2.imread(str(p))[360:690,820:1180].astype("f4")
                return np.abs(np.diff(cv2.blur(im,(3,3)),axis=1)).max(axis=2)
            smooth=band(i)<=1
            steps=band(i+1)[smooth]
            results["bulge"].append(dict(arm=n,ev=ev,smoothEdges=len(steps),overTwo=int(np.sum(steps>2)),
                                         p99=float(np.percentile(steps,99)),maximum=float(steps.max())))
    plot=[]
    for n in ("dawn-24fps","final-film","frozen-film"):
        for view in ("east","south"):
            path=root/n/view
            if not path.exists(): continue
            frames=sum([stage.read(p) for p in sorted(path.glob("chunk-*/measured.json"))],[])
            if len(frames)<2: continue
            l=np.array([f["mean"] for f in frames])
            delta=np.diff(l)
            dd=np.maximum.accumulate(l)-l
            lo=int(dd.argmax())
            hi=int(l[:lo+1].argmax())
            results["series"][n+"/"+view]=dict(frames=len(l),start=frames[0]["frame"],end=frames[-1]["frame"],
                maxAdjacentMean=float(np.abs(delta).max()),maxAdjacentEV=float(np.max(np.abs(np.diff([f["ev"] for f in frames])))),
                negativeBeyondQuarter=[frames[k+1]["frame"] for k in np.flatnonzero(delta<-.25)],
                worstStep=float(delta.min()),maxDrawdown=float(dd[lo]),peakTime=frames[hi]["time"],troughTime=frames[lo]["time"])
            if n=="dawn-24fps":
                plot.append((view,l))
    stage.write(root/"film-evidence.json",results)
    if len(plot)==2:
        from PIL import Image,ImageDraw
        im=Image.new("RGB",(820,330),"white")
        draw=ImageDraw.Draw(im)
        for level in range(0,101,20):
            y=285-2.4*level
            draw.line([(50,y),(770,y)],fill="#dedede")
            draw.text((12,y-5),str(level),fill="black")
        for view,l in plot:
            col="#8b4500" if view=="east" else "#245ca0"
            draw.line([(50+i*720/3360,285-2.4*val) for i,val in enumerate(l)],fill=col,width=2)
            draw.text((180 if view=="east" else 270,8),view,fill=col)
        draw.text((12,8),"Mean display luma",fill="black")
        for t in range(0,141,20):
            draw.text((47+t*720/140,291),str(t),fill="black")
        draw.text((720,310),"Film seconds",fill="black")
        im.save(root/"dawn-luma.png")


def grade(rgb, ev, state, uv, *, old_contrast):
    """Independent evaluation of the authored film grade up to display quantization."""
    g = state["grade"]
    x = rgb * (2**(g["exposure"]-ev)/1.2)
    m = np.array([[.842479,.042328,.042375],[.078434,.878469,.078434],[.079223,.079166,.879143]])
    def agx(c):
        t = np.clip((np.log2(np.maximum(c @ m.T,1e-8))+12.47393)/16.5,0,1)
        s = 15.5*t**6-40.14*t**5+31.96*t**4-6.868*t**3+.4298*t**2+.1191*t-.00232
        return np.maximum(s @ np.linalg.inv(m).T,0)**2.2
    c = agx(x*1.28)/agx(np.full(3,1.45))
    c = np.maximum(c+g["lift"],0)**(1/np.array(g["gamma"]))*g["gain"]
    mean = c @ [.2126,.7152,.0722]
    c = mean[...,None] + g["saturation"]*(c-mean[...,None])
    slope=g["contrast"]
    tangent=(c-.18)*slope+.18
    if slope>1 and not old_contrast:
        c=np.where(c<.18,.18*np.clip(c/.18,0,1)**slope,tangent)
    else:
        c=tangent
    t = np.clip((np.linalg.norm(uv-.5,axis=-1)-.15)/.55,0,1)
    return np.maximum(c*(1-g["vignette"]*(t*t*(3-2*t)))[...,None],0)


def run(kind, folder, host, old_contrast, without_range=False):
    source = ROOT/JOBS[kind]/"config_000.json"
    cfg = stage.read(source)
    old = stage.read(source.parent/cfg["timeline"])
    # rt_still packs independently sampled film times into adjacent fixture frames.
    # Select by the recorded solar elevation of film frame 1380 at 57.5 seconds.
    state = min(old,key=lambda s:abs(s["sun"]["elevationDeg"]+15.3455)) if kind=="ridge" else old[0]
    cases = {"lake":[(ev,None,.24) for ev in np.arange(-5.,-8.1,-.5)],
             "bulge":[(ev,None,b) for ev in (-6.,-8.) for b in (0.,.24)],
             "ridge":[(-7.2,-20.,.24),(-5.3,-15.,.24),(.4,-10.,.24)]}[kind]
    track = []
    cfg["timeline"] = "timeline.json"
    cfg["capture"].update(startTime=state["t"],warmupFrames=2,maxFrames=len(cases))
    cfg["capture"].pop("endTime",None)
    if without_range:
        scene_path=Path(cfg["scene"])
        scene=stage.read(scene_path)
        scene["instances"]=[o for o in scene["instances"] if o["asset"] not in ("far","far_forest")]
        for asset in scene["assets"]:
            asset["path"]=str((scene_path.parent/asset["path"]).resolve())
        stage.write(folder/"without-range.json",scene)
        cfg["scene"]=str(folder/"without-range.json")
    for i,(ev,sun,bloom) in enumerate(cases):
        r=copy.deepcopy(state)
        r["t"]=state["t"]+i/24
        r["stars"]["photographicExposure"]=False
        r["atmosphere"].update(exposureMode="illuminance",adaptationFraction=0,anchorEV100=ev,
                               worldToKmScale=.000025,measure=True)
        r["grade"]["bloomIntensity"]=bloom
        if sun is not None:
            r["sun"]["elevationDeg"]=sun
        track.append(r)
    stage.write(folder/"timeline.json",track)
    stage.write(folder/"config.json",cfg)
    with patch.dict(os.environ,{"WARVK_CATALOG_PHOTOMETRY":"1"}):
        stage.render(folder,host,(1902,963))
    raw=folder/"capture/catalog-scene.rgba32f"
    scene=np.fromfile(raw,"<f4").reshape(963,1902,4)[:,:,:3]*32768.
    rects={"lake":dict(lake=[380,510,1260,700],sky=[570,95,900,140]),
           "ridge":dict(farRange=[190,455,565,480],skyAbove=[190,210,565,235]),
           "bulge":dict(dust=[875,400,1124,645])}[kind]
    rows=[]
    items=[]
    for i,(ev,sun,bloom) in enumerate(cases):
        picture=folder/"capture"/f"frame_{i+1:06d}.png"
        im=cv2.imread(str(picture))[:,:,::-1]
        row=dict(ev=float(ev),sun=track[i]["sun"]["elevationDeg"],bloom=bloom)
        for key,(x0,y0,x1,y1) in rects.items():
            patchrgb=im[y0:y1,x0:x1]
            rgb=scene[y0:y1,x0:x1]
            record=dict(displayMean=patchrgb.mean(axis=(0,1)).tolist(),black=float(np.mean(patchrgb.max(axis=-1)==0)),
                        displayLinearY=float(np.mean(srgb_decode(patchrgb/255.)@[.2126,.7152,.0722])))
            if kind=="lake":
                yy,xx=np.mgrid[y0:y1,x0:x1]
                uv=np.stack(((xx+.5)/1902,(yy+.5)/963),axis=-1)
                pred=np.clip(grade(rgb,ev,state,uv,old_contrast=old_contrast),0,1)
                record.update(incidentY=float(np.mean(rgb@[.2126,.7152,.0722])),
                              predictedDisplayLinearY=float(np.mean(pred@[.2126,.7152,.0722])))
            row[key]=record
        if kind=="bulge":
            # The same diagonal used by the film review. Keep real stars in the measurement.
            m=cv2.blur(im.astype("f4"),(3,3))
            line=m[640-np.arange(241),880+np.arange(241)]
            row["threePixelLine"]=line.round(2).tolist()
            row["lineMaxAdjacent"]=np.abs(np.diff(line,axis=0)).max(axis=0).tolist()
        rows.append(row)
        items.append((picture,f"{kind}   EV {ev:g}   Sun {row['sun']:.2f}   bloom {bloom:g}"))
    stage.write(folder/"response.json",dict(regions=rects,rows=rows))
    stage.views.panel([items[i:i+2] for i in range(0,len(items),2)],folder/"contact.jpg",470)
    raw.unlink()
    (folder/"capture/catalog-beam.rgba16f").unlink()
    if kind=="lake":
        for row in rows:
            for key in rects:
                predicted=row[key]["predictedDisplayLinearY"]
                if abs(row[key]["displayLinearY"]-predicted)>max(.0002,.03*predicted):
                    raise ValueError((key,row["ev"],"measured grade response",row[key]))


if __name__=="__main__":
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("kind",choices=[*JOBS,"water","review"])
    ap.add_argument("name",nargs="?")
    ap.add_argument("--host",type=Path)
    ap.add_argument("--old-contrast",action="store_true",help="predict the original film grade in historical controls")
    ap.add_argument("--without-range",action="store_true",help="omit only far and far_forest for a matched sky control")
    args=ap.parse_args()
    if args.kind=="review":
        review(stage.ART)
    elif not args.name or not args.host:
        ap.error("fixture actions require name and --host")
    elif args.kind=="water":
        import rt_stage_x_water as water
        water.ART=stage.ART
        water.run(args.name,args.host.resolve(),True)
    else:
        out=stage.ART/stage.views.label(args.name)
        out.mkdir()
        run(args.kind,out,args.host.resolve(),args.old_contrast,args.without_range)
