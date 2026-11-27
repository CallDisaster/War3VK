"""A 16-primary comparison with exact off-axis fixture cameras and one final linear-light average."""
import argparse
from pathlib import Path
import numpy as np
from PIL import Image
from rt_stage_e2 import ART,HOST,LOCK,lease,fixture,make_shot,read,write
from rt_stage_d import checked_name
from rt_stage_e import compare_png


def capture(root,first,count,gain,offset,host):
    settings=["lighting.skyScale="+str(gain),"lighting.reconstruction=0","lighting.coverageSamples=1"]
    if offset is not None:settings.append("camera.enabled=false")
    cfg=make_shot(root/"config",first,count,"A",settings,False,8)
    if offset is not None:
        data=read(cfg);data["fixtureJitterPx"]=list(offset);write(cfg,data)
    run=root/"run";run.mkdir()
    fixture(LOCK,run,cfg,host=host,extent=(3804,1926),lease=lambda _:lease("game"),timeout=165)
    frames=sorted((run/"capture").glob("frame_*.png"))
    if len(frames)!=count:raise ValueError("incomplete 2x render")
    return frames


def render(name,first,count,gain,host,control):
    if count>24:raise ValueError("split the 16-primary reference into <=24-frame chunks")
    path=ART/checked_name(name);path.mkdir()
    if control:
        left=capture(path/"director",first,1,gain,None,host)[0]
        right=capture(path/"injected",first,1,gain,(0,0),host)[0]
        diff=compare_png(left,right);write(path/"camera-parity.json",diff)
        left.unlink();right.unlink()
        if diff["different"]:raise ValueError(diff)
    sums=[None]*count
    table=np.arange(256,dtype="f4")/255
    table=np.where(table<=.04045,table/12.92,((table+.055)/1.055)**2.4)
    # At twice the size the stock viewport retains its D3D half pixel.
    # Translate the footprint by +0.5 high-res pixels to centre all sixteen
    # positions on the native raster sample (-3,-1,1,3 eighths on each axis).
    for k,(x,y) in enumerate(((.25,.25),(.75,.25),(.25,.75),(.75,.75))):
        for i,png in enumerate(capture(path/str(k),first,count,gain,(x,y),host)):
            pixels=table[np.asarray(Image.open(png).convert("RGB"))]
            sample=pixels.reshape(963,2,1902,2,3).mean(axis=(1,3))
            if sums[i] is None:sums[i]=sample
            else:sums[i]+=sample
            png.unlink()
    dest=path/"frames";dest.mkdir()
    for i,total in enumerate(sums):
        x=total*.25
        encoded=np.where(x<=.0031308,12.92*x,1.055*x**(1/2.4)-.055)
        Image.fromarray(np.clip(np.rint(encoded*255),0,255).astype("u1")).save(dest/f"f{first+i:05}.png")


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("name");p.add_argument("first",type=int);p.add_argument("count",type=int);p.add_argument("gain",type=float)
    p.add_argument("--control",action="store_true");p.add_argument("--host",type=Path,default=HOST)
    a=p.parse_args();render(a.name,a.first,a.count,a.gain,a.host,a.control)
