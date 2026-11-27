"""Compare equal film times in the author's ground ROI. Each receipt retains every frame."""
import argparse
from pathlib import Path
import numpy as np
from PIL import Image
from rt_stage_e2 import ART,write
from rt_stage_d import checked_name

SHORE=Path("D:/Video/GurreLieder_Cinema/claude/window_f")


def roi(file):
    picture=Image.open(file).convert("L")
    return np.asarray(picture.crop((0,441,1902,880)),dtype="i2")


def count_spikes(frame):
    h,w=frame.shape
    pad=np.pad(frame,1,mode="edge")
    neighbors=[pad[1+j:1+j+h,1+i:1+i+w] for j in (-1,0,1) for i in (-1,0,1) if i or j]
    return int((frame-np.median(np.stack(neighbors),axis=0)>40).sum())


def measure(files,refs):
    if len(files)!=len(refs) or len(files)<3:raise ValueError("unaligned or incomplete window")
    details=[];previous=older=None
    for i,(p,r) in enumerate(zip(files,refs)):
        x=roi(p);y=x if p==r else roi(r)
        sample=dict(file=p.name,reference=r.name,mae=float(np.abs(x-y).mean()),spikes=count_spikes(x))
        if i%8==0:sample["sharpness"]=float(np.hypot(np.diff(x.astype("f4"),axis=1)[:-1],np.diff(x.astype("f4"),axis=0)[:,:-1]).mean())
        if previous is not None:
            delta=x-previous
            sample.update(change=float(np.abs(delta).mean()),jumps=100*float((np.abs(delta)>30).mean()))
            if older is not None:
                last=previous-older
                details[-1]["flicker"]=int((((last>30)&(delta< -30))|((last< -30)&(delta>30))).sum())
        details.append(sample);older,previous=previous,x
    summary={k:float((np.median if k=="spikes" else np.mean)([v[k] for v in details if k in v]))
             for k in ("mae","spikes","change","jumps","flicker","sharpness")}
    return dict(frames=details,mean=summary)


def frame_list(path,first,count):
    if path in ("old-night-0","old-night-1"):
        r=path[-1];return [SHORE/f"n20r{r}_f{frame:05}_A.png" for frame in range(first,first+count)]
    return [ART/checked_name(path)/"frames"/f"f{frame:05}.png" for frame in range(first,first+count)]


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("receipt");p.add_argument("first",type=int);p.add_argument("count",type=int)
    p.add_argument("reference");p.add_argument("arms",nargs="+")
    args=p.parse_args()
    refs=frame_list(args.reference,args.first,args.count)
    results={}
    for arm in dict.fromkeys([args.reference,*args.arms]):
        value=measure(frame_list(arm,args.first,args.count),refs)
        results[arm]=value
        v=value["mean"];b=results[args.reference]["mean"]
        value["excess"]={k:v[k]-b[k] for k in ("spikes","change","flicker")}
        write(ART/(checked_name(args.receipt)+".json"),results)
        print(arm,v,flush=True)
