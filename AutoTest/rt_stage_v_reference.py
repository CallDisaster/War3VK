"""Render the authored raise against the Stage E set through the native-draw fixture.

These are textured-scene, untextured-figure reference pictures, independent of
the game clock. The native actor strip is written by rt_stage_v_review.py.
"""
import argparse
import os
import subprocess
import numpy as np
from PIL import Image,ImageDraw
from rt_stage_v_build import ART,FROZEN_HOST as HOST,prior
from rt_stage_v_model import Figure,world_pose
from rt_stage_v_probe import label
from rt_stage_v_shots import read,write

def run(name):
    root=ART/label(name);root.mkdir()
    figure=Figure();sheet=Image.new("RGB",(1200,6*168));numbers=[]
    blocks=[(ART/"shots"/f"phase-{n}") for n in (1,2,3)]
    by_frame={round(t["t"]*24):(directory,t) for directory in blocks for t in read(directory/"timeline.json")}
    for i,f in enumerate(np.rint(np.linspace(10092,10356,24)).astype(int)):
        src,state=by_frame[f]
        folder=root/f"F{f}";folder.mkdir()
        cfg=read(src/"config.json");cfg.update(nativeActorOnly=False,timeline="timeline.json",fixtureSubmitCaster=True)
        cfg["capture"].update(actorClock=False,startTime=f/24,maxFrames=1,warmupFrames=1)
        write(folder/"config.json",cfg);write(folder/"timeline.json",[state])
        seq=22 if f<10356 else 23;phase=int(f)*1000//24-(420500 if seq==22 else 431500)
        points=world_pose(figure.mesh(seq,phase),6)
        tris=points[figure.tris].reshape(-1,3)
        vb=np.empty(len(tris),dtype=[("pos","<f4",(3,)),("color","<u4")])
        vb["pos"]=tris;vb["color"]=0xff161317;vb.tofile(folder/"actor-triangles.bin")
        env=dict(os.environ,WARVK_RT_DIRECT="0",DXVK_SHADER_CACHE="0",DXVK_LOG_PATH=str(folder),
                 PATH=os.pathsep.join((str(prior.LLVM),str(prior.SDK),os.environ["PATH"])))
        with prior.lease("game"),(folder/"fixture.log").open("w") as log:
            prior.available()
            subprocess.run([HOST,"--rt-actor-shadow-fixture",folder/"config.json",folder/"capture","760","385","lh","off"],
                creationflags=subprocess.BELOW_NORMAL_PRIORITY_CLASS,stdout=log,stderr=subprocess.STDOUT,
                env=env,timeout=120,check=True)
        photo=Image.open(folder/"capture/frame_000001.png").convert("RGB");photo.thumbnail((300,150))
        xy=(300*(i%4),168*(i//4));sheet.paste(photo,xy)
        ImageDraw.Draw(sheet).text((xy[0]+3,xy[1]+150),f"Reference F{f} / {seq} + {phase} ms")
        hands={}
        for hand,bone in [("left",15),("right",12)]:
            selected=[figure.groups[g]==[bone] for g in figure.indices]
            hands[hand]=points[selected].mean(axis=0).tolist()
        numbers.append(dict(frame=int(f),clip=seq,phaseMs=phase,handsWar3=hands))
    write(root/"hands.json",numbers)
    sheet.save(root/"d2-reference.jpg",quality=90)
    print(root/"d2-reference.jpg")

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("name")
    run(p.parse_args().name)
