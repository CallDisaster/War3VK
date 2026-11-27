"""Verify the geographic camera with native A/B/C markers and the authored Blender D2 shot."""
import argparse
import math
import os
from pathlib import Path
import subprocess
import numpy as np
import cv2
from PIL import Image,ImageDraw
from rt_stage_x_views import ART,e,write,read,label
from rt_stage_v_shots import ARCHIVE,MOUNTAIN

def fixture(exe,mode,folder,cfg,hand="lh",cull=None,validation=False):
    write(folder/"config.json",cfg)
    env=dict(os.environ,DXVK_LOG_PATH=str(folder),WARVK_RT_DIRECT="0",DXVK_SHADER_CACHE="0",
             PATH=os.pathsep.join((str(e.LLVM),str(e.SDK),os.environ["PATH"])))
    if validation:
        settings=folder/"vk_layer_settings.txt"
        settings.write_text("khronos_validation.validate_sync = true\n")
        env.update(DXVK_DEBUG="validation",VK_INSTANCE_LAYERS="VK_LAYER_KHRONOS_validation",
                   VK_LAYER_PATH=str(e.SDK),VK_LAYER_SETTINGS_PATH=str(settings),VK_LAYER_VALIDATE_SYNC="1")
    if cull:env["WARVK_FIXTURE_MARKER_CULL"]=cull
    else:env.pop("WARVK_FIXTURE_MARKER_CULL",None)
    with e.lease("game"),(folder/"fixture.log").open("w") as log:
        e.available()
        subprocess.run([exe,mode,folder/"config.json",folder/"capture","1902","963",hand,"off"],
            env=env,stdout=log,stderr=subprocess.STDOUT,timeout=150,check=True,
            creationflags=subprocess.BELOW_NORMAL_PRIORITY_CLASS)

    if validation:
        logs="\n".join(p.read_text(encoding="utf-8",errors="replace") for p in folder.glob("*.log"))
        receipt=dict(loaded='Inserted device layer "VK_LAYER_KHRONOS_validation"' in logs,
                     vuid=logs.count("VUID-"),sync=logs.count("SYNC-HAZARD"))
        write(folder/"validation.json",receipt)
        if not receipt["loaded"] or receipt["vuid"] or receipt["sync"]:raise ValueError(receipt)

def run(name,host):
    root=ART/label(name);root.mkdir()
    prev=ART.parent/"rt_stage_v"
    config=read(prev/"final-markers/config.json")
    config["timeline"]=str(prev/"final-markers/timeline.json")
    config["scene"]=str(prev/"final-markers/scene.json")
    found={}
    for hand in ("lh","rh"):
        p=root/hand;p.mkdir()
        fixture(host,"--rt-registration-fixture",p,config,hand)
        samples=[]
        for i,cam in enumerate(read(ARCHIVE/"figreg7/cams.json"),1):
            im=np.asarray(Image.open(p/"capture"/f"frame_{i:06d}.png").convert("RGB"),dtype="i2")
            h,w=im.shape[:2];f=h/(2*math.tan(math.radians(20)))
            mask=np.uint8((im[:,:,1]>im[:,:,0]+30)&(im[:,:,2]>im[:,:,0]+22))
            _,_,stats,centres=cv2.connectedComponentsWithStats(mask)
            measured=centres[1:][stats[1:,4]>60]
            for key,world in [("A",[-2194,1152,2002]),("B",[-2194,1552,2002]),("C",[-1794,1152,2002])]:
                x,y,z=np.array(world)-cam["eye"]
                pixel=np.array([w/2-f*y/-z,h/2-f*x/-z])
                if np.any(pixel<15) or np.any(pixel>[w-15,h-15]):continue
                delta=np.linalg.norm(measured-pixel,axis=1)
                samples.append(dict(view=i,marker=key,residualPx=float(delta.min()),pixel=measured[delta.argmin()].tolist()))
        found[hand]=samples
        if len(samples)!=5 or max(r["residualPx"] for r in samples)>1:raise ValueError(samples)
    write(root/"markers.json",found)
    # The original and geographic projection must keep the same physical side.
    # Test both one-sided cull modes so a missing or double reversal is visible.
    coverage={}
    for legacy in (False,True):
        for mode in ("cw","ccw"):
            q=root/f"cull-{int(legacy)}-{mode}";q.mkdir()
            cfg=dict(config);tl=read(prev/"final-markers/timeline.json")
            for row in tl:row.setdefault("camera",{})["legacyMirror"]=legacy
            cfg["timeline"]="timeline.json";write(q/"timeline.json",tl)
            fixture(host,"--rt-registration-fixture",q,cfg,cull=mode)
            im=np.asarray(Image.open(q/"capture/frame_000002.png").convert("RGB"),dtype="i2")
            coverage[f"{int(legacy)}-{mode}"]=int(((im[:,:,1]>im[:,:,0]+30)&(im[:,:,2]>im[:,:,0]+22)).sum())
    write(root/"winding.json",coverage)
    if any(abs(coverage["1-"+m]-coverage["0-"+m])>2 for m in ("cw","ccw")) or min(coverage.values())!=0 or max(coverage.values())<100:
        raise ValueError(("native one-sided coverage",coverage))
    # Exact take 14.54 s camera, holding pose. Main mesh is the same authored model.
    p=root/"D2";p.mkdir()
    source=prev/"final-mist/mist-14s-0-caster"
    cfg=read(source/"config.json")
    tl=read(source/"timeline.json")
    frame=read(MOUNTAIN/"StageD/film/ending_frames.json")["D2"][349]
    eye=frame["world_War3"];fwd=frame["forward"];m=frame["matrix_blender_m"]
    cam=tl[0]["camera"]
    cam.update(eye=eye,target=[x+q*1000 for x,q in zip(eye,fwd)],up=[m[i][1] for i in range(3)],fovDeg=frame["vfov_deg"])
    cfg["camera"]=cam;cfg["timeline"]="timeline.json";write(p/"timeline.json",tl)
    from rt_stage_v_model import Figure,world_pose
    fig=Figure();vertices=world_pose(fig.mesh(23,541),6)[fig.tris].reshape(-1,3)
    buf=np.empty(len(vertices),dtype=[("pos","<f4",3),("color","<u4")]);buf["pos"]=vertices;buf["color"]=0xff161317
    buf.tofile(p/"actor-triangles.bin")
    fixture(host,"--rt-actor-shadow-fixture",p,cfg)
    preview=Image.open(MOUNTAIN/"StageD/终镜_D2_r2_六时刻.jpg").crop((488,4,968,274))
    result=Image.open(p/"capture/frame_000001.png").convert("RGB")
    sheet=Image.new("RGB",(960,300));sheet.paste(preview,(0,0))
    result.thumbnail((480,270));sheet.paste(result,(480,0))
    draw=ImageDraw.Draw(sheet);draw.text((8,278),"Blender D2 14.54 s");draw.text((488,278),"WarVK D2 14.54 s")
    sheet.save(root/"D2-Blender.jpg",quality=94)
if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("name");p.add_argument("--host",type=Path,default=e.HOST)
    a=p.parse_args();run(a.name,a.host.resolve())

