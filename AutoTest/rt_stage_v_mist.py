"""Isolate a native-shaped unit's contribution to the ending mist in the no-game fixture."""
import argparse
import os
import subprocess
from pathlib import Path
import numpy as np
from PIL import Image,ImageDraw
from rt_stage_v_build import ART,FROZEN_HOST as HOST,prior
from rt_stage_v_model import Figure,world_pose
from rt_stage_v_probe import label
from rt_stage_v_shots import read,write

def render(root,figure,tag,density,submit):
    name=f"mist-{tag}-{density}"
    folder=root/(name+("-caster" if submit else "-omit"));folder.mkdir()
    input_dir=ART/"shots"/name
    cfg=read(input_dir/"config.json");timeline=read(input_dir/"timeline.json")
    cfg["nativeActorOnly"]=False;cfg["fixtureSubmitCaster"]=submit
    cfg["capture"].update(actorClock=False,warmupFrames=2)
    cfg["timeline"]="timeline.json"
    write(folder/"config.json",cfg);write(folder/"timeline.json",timeline)
    # This independent fixture sends the author's main geoset as posed opaque
    # triangles. It controls the caster annotation separately from rasterization.
    t=round(cfg["capture"]["startTime"]*1000)
    model=figure.mesh(23,(t-431500)%4000)
    points=world_pose(model,6)[figure.tris].reshape(-1,3)
    vb=np.empty(len(points),dtype=[("pos","<f4",(3,)),("color","<u4")])
    vb["pos"]=points;vb["color"]=0xff161317;vb.tofile(folder/"actor-triangles.bin")
    env=dict(os.environ,DXVK_LOG_PATH=str(folder),WARVK_RT_DIRECT="0",DXVK_SHADER_CACHE="0",
        WARVK_FILM_CASTER_WITNESS=str(folder/"casters.jsonl"),
        PATH=os.pathsep.join((str(prior.LLVM),str(prior.SDK),os.environ["PATH"])))
    with prior.lease("game"),(folder/"run.log").open("w") as log:
        prior.available()
        subprocess.run([HOST,"--rt-actor-shadow-fixture",folder/"config.json",folder/"capture","1902","963","lh"],
                       env=env,stdout=log,stderr=subprocess.STDOUT,timeout=150,check=True,
                       creationflags=subprocess.BELOW_NORMAL_PRIORITY_CLASS)
    return np.array(Image.open(folder/"capture/frame_000001.png").convert("RGB"))

def main(args):
    root=ART/label(args.name);root.mkdir()
    figure=Figure();metrics=[]
    sheet=Image.new("RGB",(1200,458))
    for i,tag in enumerate(["14s","18s"]):
        for j,density in enumerate([0,35,100]):
            both=[render(root,figure,tag,density,submit) for submit in (False,True)]
            delta=both[0].astype("i2")-both[1];luma=delta@[.2126,.7152,.0722]
            if j==0:
                surface=luma
            incremental=luma-surface
            metrics.append(dict(take=tag,density=density/100,max_abs_level=float(abs(luma).max()),
                                changed_rgb=int(np.any(delta!=0,axis=2).sum()),
                                darker_than_surface_by_4=int((incremental>4).sum()),
                                mean_abs_level=float(np.abs(luma).mean())))
            im=Image.fromarray(both[1]);im.thumbnail((400,205))
            sheet.paste(im,(j*400,i*229));ImageDraw.Draw(sheet).text((j*400+3,i*229+204),f"Fixture / {tag} / density {density/100:g}")
            write(root/"metrics.json",metrics)
    sheet.save(root/"fixture-mist.jpg",quality=90)
    print(metrics)

if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument("name")
    main(parser.parse_args())
