"""Sonne fixture photographs, old-camera parity, and a sample-by-sample twilight ramp."""
import argparse
import copy
import html
import math
from pathlib import Path

from PIL import Image,ImageDraw
import rt_stage_e2 as e
from rt_stage_d2 import fixture
from rt_stage_e import compare_png
from rt_stage_x import ART
from rt_stage_v_shots import read,write
from rt_stage_v_probe import label

DATA=Path("D:/Video/GurreLieder_Cinema/sky_data")
SCENE=Path("D:/Video/GurreLieder_Cinema/astra_mountain/StageE/film/summit_arete_night.json")
SOURCE=Path("D:/Video/GurreLieder_Cinema/claude/night01/_job_band_t1_A_00480/config_000.json")

def config(folder,az,alt,fov,angles,*,eye=(-2194,1152,2100),stars=None,scene=True,
           meter=False,clouds=True,warmup=2,figures=False):
    original=read(SOURCE)
    c=copy.deepcopy(original)
    if not scene:write(folder/"empty.json",dict(assets=[],instances=[]))
    c.update(timeline="timeline.json",scene=str(SCENE if scene else folder/"empty.json"),shaderHotReload=False)
    c["capture"].update(warmupFrames=warmup,maxFrames=len(angles),fps=24,startTime=0)
    c["capture"].pop("endTime",None)
    # Azimuth here is a compass bearing east of north. The film's world +Y is north.
    a,h=map(math.radians,(az,alt))
    d=[math.cos(h)*math.sin(a),math.cos(h)*math.cos(a),math.sin(h)]
    c["camera"].update(enabled=True,eye=list(eye),target=[p+1000*q for p,q in zip(eye,d)],up=[0,0,1],rollDeg=0,
                       fovDeg=fov,nearZ=1,farZ=240000,legacyMirror=False)
    c["stars"]=dict(model="catalog",atlas=str(DATA/"converted/sonne-8192.atlas"),
        latitudeDeg=29.6,localSiderealTimeHours=17.6,northAzimuthDeg=90,epochYear=2026,
        intensity=1,photographicExposure=True,nightEV100=-7.2,saturation=1.35,hAlphaScale=24,contrast=1.12,
        greenRayleigh=600,redRayleigh=120,sodiumRayleigh=110,continuumCdM2=.00002,constellationFigures=figures)
    c["stars"].update(stars or {})
    c["moon"]["intensity"]=0
    c["atmosphere"].update(model="spectral",measure=meter,baseAltitudeKm=3.5325,worldToKmScale=.000025,
                            anchorEV100=12,adaptationFraction=.5,exposureMode="illuminance",nightFloorCdM2=0)
    c["clouds"].update(enabled=clouds,baseZ=-3940,topZ=-1540,realScaleSea=True,
                       noiseScale=.00008,coverage=.84,cirrusCoverage=0)
    c["grade"].update(exposure=0,contrast=1,saturation=1,bloomIntensity=0,letterboxAspect=0,vignette=0)
    c["sun"].update(elevationDeg=angles[0],azimuthDeg=6)
    timeline=[dict(t=i/24,sun=dict(elevationDeg=float(z))) for i,z in enumerate(angles)]
    write(folder/"timeline.json",timeline);write(folder/"config.json",c)
    return c

def render(folder,host,extent=(1902,963),validation=False,lit=False,measured=True,cmd="--rt-film-fixture"):
    if cmd!="--rt-film-fixture":raise ValueError(cmd)
    validated=fixture(e.LOCK,folder,folder/"config.json",host=host,lit=lit,measured=measured,
                      extent=extent,validation=validation,lease=lambda _:e.lease("game"),timeout=168)
    if validation:
        write(folder/"validation.json",dict(loaded=validated))
        if not validated:raise RuntimeError("validation layer did not load")
    return folder/"capture/frame_000001.png"

def panel(items,out,width=560):
    sheet=Image.new("RGB",(width*len(items[0]),(width//2+30)*len(items)))
    draw=ImageDraw.Draw(sheet)
    for y,row in enumerate(items):
        for x,(path,caption) in enumerate(row):
            photo=Image.open(path).convert("RGB");photo.thumbnail((width,width//2))
            origin=(x*width,y*(width//2+30))
            sheet.paste(photo,origin);draw.text((origin[0]+4,origin[1]+width//2+5),caption,fill="white")
    sheet.save(out,quality=93)

def parity(root,host):
    data={}
    for f in (1900,2700,3053,3480):
        for view in ("A","M"):
            shot=f"{f}{view}";p=root/shot;p.mkdir()
            src=ART.parent/"rt_stage_s/parity-control"/shot/"cfg/config_000.json"
            cfg=read(src);cfg["scene"]=str((src.parent/cfg["scene"]).resolve())
            tl=read(src.parent/cfg["timeline"]);cfg["timeline"]="timeline.json"
            for o in (cfg,*tl):o.setdefault("camera",{})["legacyMirror"]=True
            write(p/"timeline.json",tl);write(p/"config.json",cfg)
            # Accepted U receipts exist for exactly these inputs, and U ignores the new key.
            other=ART.parent/"rt_stage_v/final-off"/("U"+shot)/"capture/frame_000001.png"
            image=render(p,host,lit=True,measured=False)
            data[shot]=compare_png(other,image)
            write(root/"parity.json",data)
            if data[shot]["different"]:raise ValueError((shot,data[shot]))

def run(action,name,host):
    root=ART/label(name);root.mkdir()
    if action=="parity":return parity(root,host)
    if action in ("first","validation","validation-rt","figures","film16"):
        stars=dict(atlas=str(DATA/"converted/sonne-16384.atlas")) if action=="film16" else {}
        config(root,180,20,88,[-18]*3,stars=stars,figures=action=="figures",meter=True)
        return render(root,host,validation=action.startswith("validation"),lit=action=="validation-rt")
    items=[]
    for el in (-18,-15,-12,-9,-6):
        row=[]
        for title,az in (("east",90),("south",180)):
            p=root/f"{title}{el}";p.mkdir()
            config(p,az,20,88,[el]*3,meter=True)
            row.append((render(p,host),f"{title}  sun {el} deg"))
        items.append(row)
    panel(items,root/"twilight.jpg")
    p=root/"tarn";p.mkdir()
    config(p,180,-10,76,[-18]*3,eye=(-3050,1945,1995),meter=True)
    tarn=render(p,host)
    q=root/"tarn-rotated";q.mkdir()
    config(q,180,-10,76,[-18]*2,eye=(-3050,1945,1995),meter=True,stars=dict(localSiderealTimeHours=23.6))
    rotated=render(q,host)
    panel([[(tarn,"Tarn, LST 17.60 h"),(rotated,"Same water, sky rotated six hours")]],root/"tarn-control.jpg")
    # Local side-by-side viewer references the private original without copying its pixels.
    ref=(DATA/"reference/sanencuo_reference.webp").as_uri()
    (root/"private-comparison.html").write_text('<meta charset=utf-8><title>Sonne / 三嗯措</title><style>body{background:#111;color:white}main{display:flex}figure{width:50%;margin:3px}img{width:100%}</style><main><figure><img src="'+html.escape(ref)+'"><figcaption>Private reference on this machine</figure><figure><img src="south-18/capture/frame_000001.png"><figcaption>Sonne — south, astronomical dawn</figure></main>',encoding="utf-8")
if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("action",choices=["first","parity","stills","validation","validation-rt","figures","film16"])
    p.add_argument("name");p.add_argument("--host",type=Path,default=e.HOST)
    a=p.parse_args();run(a.action,a.name,a.host.resolve())

