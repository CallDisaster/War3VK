"""Retain window metrics, content hashes and review crops before discarding measured frame dumps."""
import argparse
import hashlib
from pathlib import Path
from rt_stage_e2 import ART,write,read
from rt_stage_e2_metrics import frame_list,measure
from rt_stage_d import checked_name


def archive(name,first,count,ref,keep=False):
    path=ART/checked_name(name)
    if not (path/"summary.json").exists():return False
    receipt=path/"reference-metrics.json"
    if receipt.exists():return True
    frames=frame_list(name,first,count);reference=frame_list(ref,first,count)
    data=measure(frames,reference)
    for file,entry in zip(frames,data["frames"]):
        entry["png_sha256"]=hashlib.sha256(file.read_bytes()).hexdigest()
    write(receipt,data)
    if not keep:
        parent=(path/"frames").resolve()
        if parent.parent.parent!=ART.resolve():raise ValueError("unexpected frame directory")
        for file in frames[8:]:
            if file.resolve().parent!=parent:raise ValueError("unexpected frame path")
            file.unlink()
    print(name,data["mean"],flush=True)
    return True


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("name");p.add_argument("first",type=int);p.add_argument("count",type=int)
    p.add_argument("reference");p.add_argument("--keep",action="store_true")
    x=p.parse_args()
    if not archive(x.name,x.first,x.count,x.reference,x.keep):raise ValueError("unfinished window")
