"""Stage E2 production-film probes and controlled direct-term comparisons."""
import argparse
import os
from pathlib import Path
import sys
import numpy as np
from rt_stage_e2 import ART,HOST,ACCEPTED,LOCK,lease,make_shot,fixture,read,write
from rt_stage_e import TERMS,extract,compare_png,rt_stage_d


def shot(name,frame,options,host=HOST,raw=False,validation=False,warmup=2,view="A"):
    out=ART/rt_stage_d.checked_name(name)
    if (out/"status.json").is_file():
        raise FileExistsError(f"already recorded: {out}")
    cfg=make_shot(out/"config",frame,1,view,options,False,warmup)
    run=out/"run";run.mkdir()
    if raw:os.environ["WARVK_RT_EXPORT"]=str(run)
    try:
        validated=fixture(LOCK,run,cfg,host=host,lease=lambda _:lease("game"),validation=validation)
    finally:
        os.environ.pop("WARVK_RT_EXPORT",None)
    if raw:
        if frame==1900:
            xyz=np.memmap(run/"position-1.rgba32f","<f4","r",shape=(963,1902,4))
            hearth=np.array([-2672,1428,1922.3],dtype="f4")
            radii=np.linalg.norm(xyz[:,:,:3]-hearth,axis=2)
            np.savez_compressed(run/"hearth-distance.npz",bins=np.digitize(radii,[3.5,14,60,150,450,900]).astype("u1"))
            del xyz
        extract(run)
    write(out/"status.json",dict(validated=validated if validation else None))
    return run


def compare_terms(measured,reference):
    result={}
    with np.load(measured/"terms.npz") as a,np.load(reference/"terms.npz") as b:
        mask=b["owner"]
        if not np.array_equal(a["owner"],mask):raise ValueError("ownership mismatch")
        for term in TERMS:
            av=a[term][mask].astype("f4");bv=b[term][mask].astype("f4")
            error=np.abs(av-bv)
            # No reference floor: a dark frame has a genuinely small denominator.
            refmean=float(bv.mean())
            result[term]=dict(mae=float(error.mean()),relative=float(error.mean())/refmean if refmean else None,
                              reference_mean=refmean,p95=float(np.percentile(error,95)),maximum=float(error.max()))
    return result


def errors():
    root=ACCEPTED.parent.parent
    out={}
    for frame in (1900,2700):
        ref=root/"dense"/str(frame)
        entries={
            "E old filter":(root/"film"/str(frame),ref),
            "E unfiltered":(ART/("point-"+str(frame))/"run",ref),
            "E2 coverage":(ART/("production-"+str(frame))/"run",ART/("dense-"+str(frame))/"run")}
        out[frame]={k:compare_terms(a,b) for k,(a,b) in entries.items() if (a/"terms.npz").exists() and (b/"terms.npz").exists()}
    write(ART/"hearth-error.json",out)
    print({k:{s:(v["fires"]["relative"],v["sun"]["relative"]) for s,v in groups.items()} for k,groups in out.items()})


if __name__=="__main__":
    if sys.argv[1:]==["errors"]:errors()
    else:
        p=argparse.ArgumentParser(description=__doc__)
        p.add_argument("name");p.add_argument("frame",type=int);p.add_argument("--host",type=Path,default=HOST)
        p.add_argument("--view",default="A",choices=("A","B","M"));p.add_argument("--set",action="append",default=[])
        p.add_argument("--raw",action="store_true");p.add_argument("--validation",action="store_true")
        p.add_argument("--warmup",type=int,default=2)
        args=p.parse_args()
        shot(args.name,args.frame,args.set,args.host,args.raw,args.validation,args.warmup,args.view)
