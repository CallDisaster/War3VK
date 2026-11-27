"""Render a named film window and measure it with the film author's two metrics."""
import argparse
import subprocess
import sys
from pathlib import Path
from statistics import median
import numpy as np
from rt_stage_e2 import ART, LOCK, HOST, available, lease, fixture, make_shot, read, write, rows
from rt_stage_e import FILM, rt_stage_d

SHARP=Path(r"D:/tmp/AppData/ADMINI~1/Local/Temp/claude/a66d1abe2490ff62/7f8b45fd-f5f4-4c42-ab52-fb3f2e6fe281/scratchpad/film/sharp.py")
sys.path.insert(0,str(FILM))
from rt_still import resolve


def measure(out):
    source=out/"frames"
    files=sorted(source.glob("*.png"))
    run=subprocess.run([sys.executable,"-B",str(FILM/"shimmer.py"),str(source),"*.png"],
                       capture_output=True,text=True,check=True)
    import re
    score=re.search(r"median ([0-9.]+).*?change: ([0-9.]+) levels; jumps: ([0-9.]+)%",run.stdout,re.S)
    if not score:raise ValueError(run.stdout)
    import importlib.util
    spec=importlib.util.spec_from_file_location("film_sharp",SHARP)
    module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)
    result=dict(zip(("spikes","change","jumps"),map(float,score.groups())))
    result["sharpness"]=module.measure(files[::8])
    timing=[];gpu=[];ray=[]
    for receipt in sorted(out.glob("*/run/capture/rt_film_timing.jsonl")):
        fr=rows(receipt.parent/"fixture.jsonl")
        samples=rows(receipt)
        for t,w in zip(samples[1:],fr[-len(samples):][1:]):
            timing.append(w["wall_ms"]);gpu.append(t["passes"]["frame"]["gpu_ms"])
            ray.append(t["passes"]["direct_rays"]["gpu_ms"])
    if timing:result.update(wall_ms=median(timing),gpu_ms=median(gpu),transport_ms=median(ray))
    result["frames"]=len(files)
    write(out/"summary.json",result);print(out.name,result,flush=True)
    return result


def window(name,first,count,scale,settings,host,chunk=24):
    out=ART/rt_stage_d.checked_name(name)
    out.mkdir(exist_ok=True)
    frames=out/"frames";frames.mkdir(exist_ok=True)
    for start in range(first,first+count,chunk):
        n=min(chunk,first+count-start);arm=out/str(start)
        if all((frames/f"f{i:05}.png").exists() for i in range(start,start+n)):continue
        cfg=make_shot(arm/"config",start,n,"A",settings,False,8)
        run=arm/"run";run.mkdir()
        fixture(LOCK,run,cfg,host=host,extent=(1902*scale,963*scale),lease=lambda _:lease("game"),timeout=166)
        pictures=sorted((run/"capture").glob("frame_*.png"))
        if len(pictures)!=n:raise ValueError(f"{run} incomplete")
        for i,pic in enumerate(pictures,start):
            target=frames/f"f{i:05}.png"
            if scale==1:pic.rename(target)
            else:
                resolve(pic,target,scale)
                pic.unlink()
    return measure(out)


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("name");p.add_argument("first",type=int);p.add_argument("count",type=int)
    p.add_argument("--scale",type=int,choices=(1,2),default=1)
    p.add_argument("--chunk",type=int,choices=range(1,49),default=24)
    p.add_argument("--host",type=Path,default=HOST)
    p.add_argument("--set",action="append",default=[])
    args=p.parse_args()
    window(args.name,args.first,args.count,args.scale,args.set,args.host,args.chunk)
