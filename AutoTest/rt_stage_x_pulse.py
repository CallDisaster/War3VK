"""Replay the 48-sample chunk containing the Altair crossing with and without BSC5."""
import argparse
from pathlib import Path
import numpy as np
from PIL import Image
from rt_stage_x_views import ART, config, e, label, read, render, write

def run(name,host):
    root=ART/label(name)
    root.mkdir()
    result={}
    for points in (True,False):
        p=root/("on" if points else "off");p.mkdir()
        indices=np.arange(192,240)
        angles=(-21+15*indices/563).tolist()
        config(p,180,20,88,angles,stars=dict(pointSources=points),meter=True,warmup=1)
        track=read(p/"timeline.json")
        for i,row in zip(indices,track):
            row["stars"]=dict(localSiderealTimeHours=17.2+.64*float(i)/(24*15))
        write(p/"timeline.json",track)
        render(p,host,(640,324))
        paths=sorted((p/"capture").glob("frame_*.png"))
        if len(paths)!=len(indices):raise ValueError("incomplete pulse window")
        values=[]
        for path in paths:
            with Image.open(path) as image:
                rgb=np.asarray(image.convert("RGB"))
                values.append(float(rgb.mean(axis=(0,1))@[.2126,.7152,.0722]))
        result[p.name]=values
    differential=np.diff(np.array(result["on"])-result["off"])
    peak=float(np.max(np.abs(differential)))
    result.update(maxPointDrivenAdjacentLevels=peak,index=int(indices[1+np.argmax(np.abs(differential))]))
    write(root/"pulse.json",result)
    print("Maximum star-dependent frame-to-frame mean change:",peak)
    if peak>1.0:raise ValueError("point-source lighting pulse exceeded one mean luma level")
if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("name");p.add_argument("--host",type=Path,default=e.HOST)
    a=p.parse_args();run(a.name,a.host.resolve())
