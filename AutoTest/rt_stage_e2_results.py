"""Assemble stage receipts, including the film author's every-eighth-frame spike statistic."""
from statistics import median
import numpy as np
from rt_stage_e2 import ART,ACCEPTED,read,write,rows
from rt_stage_e import compare_png


def scores(result):
    s=result["mean"].copy()
    s["spikes_all"]=s["spikes"]
    s["spikes"]=median(x["spikes"] for x in result["frames"][::8])
    return s


def collect():
    out={}
    for scene,ref in (("night","shore-reference"),("day","day-reference")):
        scoresByArm={}
        root=ART/(ref+".json")
        if root.exists():
            for k,v in read(root).items():scoresByArm[k]=scores(v)
        for group in ["old-day-0","old-day-1",*[x+"-"+scene for x in ("split","gated","cover","adaptive","weighted","final","release")]]:
            if scene=="night" and group.startswith("old-day"):continue
            d=ART/group
            if (d/"reference-metrics.json").exists():scoresByArm[group]=scores(read(d/"reference-metrics.json"))
        for k,v in scoresByArm.items():
            timing=ART/k/"summary.json"
            if timing.exists():
                v.update({key:value for key,value in read(timing).items() if key.endswith("_ms")})
            base=scoresByArm["yard-"+scene]
            v.update(sharp_percent=100*v["sharpness"]/base["sharpness"],
                     spike_ratio=v["spikes"]/base["spikes"],flicker_ratio=v["flicker"]/base["flicker"],
                     change_delta=v["change"]-base["change"])
        out[scene]=scoresByArm
    error={}
    for f,term in ((1900,"fires"),(2700,"sun")):
        def folder(group):return ART/(group+"-"+str(f))/"run"
        e=ACCEPTED.parent.parent
        dense=e/"dense"/str(f)
        cases={"E colour filter":(e/"film"/str(f),dense),"E point":(folder("point"),dense),
               "four before fire refinement":(folder("production"),folder("dense")),
               "refined point":(folder("final-check-point"),dense),"refined four":(folder("equal"),folder("dense")),
               "final four":(folder("release"),folder("dense"))}
        audit={}
        for name,(src,ref) in cases.items():
            if not all((p/"terms.npz").exists() for p in (src,ref)):continue
            with np.load(src/"terms.npz") as x,np.load(ref/"terms.npz") as y:
                own=y["owner"]
                if not np.array_equal(own,x["owner"]):raise ValueError("receiver mismatch")
                for t in ({"fires",term}):
                    estimated=x[t].astype("f4");target=y[t].astype("f4")
                    delta=np.abs(estimated-target).mean(axis=2)
                    refmean=float(target[own].mean());mae=float(delta[own].mean())
                    rec=dict(mae=mae,mean=refmean,relative=mae/refmean,
                             top100=float(np.partition(delta.ravel(),-100)[-100:].sum()/delta.sum()))
                    matte=(ART/("release-matte" if f==1900 else "matte-2700")/"run"/"terms.npz")
                    if f==1900 and not matte.exists():matte=ART/"final-check-matte/run/terms.npz"
                    if matte.exists():
                        with np.load(matte) as m:proxy=own&~m["owner"]
                        rec.update(matte_pixels=int(proxy.sum()),matte_error_fraction=float(delta[proxy].sum()/delta.sum()))
                    if f==1900:
                        with np.load(folder("point")/"hearth-distance.npz") as h:bins=h["bins"]
                        rec["world_distance"]=[]
                        for index in range(7):
                            mask=(bins==index)&own
                            b=float(target[mask].mean());err=float(delta[mask].mean())
                            rec["world_distance"].append(dict(pixels=int(mask.sum()),mae=err,reference=b,relative=err/b if b else None))
                    audit.setdefault(t,{})[name]=rec
        error[f]=audit
    out["direct"]=error
    budget={}
    for path in sorted(ART.iterdir()):
        if not path.is_dir() or not ((path/"summary.json").exists() or path.name.startswith("stage-e-cost-")):continue
        receipts=list(path.glob("*/run/capture/rt_film_timing.jsonl"))+list(path.glob("run/capture/rt_film_timing.jsonl"))
        costs=[];passes=[];peaks=[]
        for receipt in receipts:
            timed=rows(receipt)
            wall=rows(receipt.parent/"fixture.jsonl")[-len(timed):]
            costs.extend(wall[1:]);passes.extend(timed[1:])
            peaks.extend(rows(receipt.parent/"rt_direct_budget.jsonl"))
        if not costs:continue
        values=[r["wall_ms"] for r in costs]
        budget[path.name]=dict(count=len(values),wall_median=median(values),wall_p95=float(np.percentile(values,95)),
            wall_max=max(values),over_2s=sum(x>2000 for x in values),cpu_median=median(r["process_cpu_ms"] for r in costs),
            gpu={k:median(r["passes"][k]["gpu_ms"] for r in passes) for k in ("frame","direct_rays","camera_color","mask_depth")},
            peak_used=max(p["used_peak"] for p in peaks))
    out["budget"]=budget
    validation={d.parent.name:read(d).get("validated") for d in ART.glob("*/status.json") if read(d).get("validated") is not None}
    out["sync_validation"]=validation
    for proof,reference in (("tile-match-1900","equal-1900"),("tile-match-2700","equal-2700")):
        pair=[ART/g/"run/capture/frame_000001.png" for g in (proof,reference)]
        if all(p.exists() for p in pair):out[proof]=compare_png(*pair)
    write(ART/"measurements.json",out)
    return out

if __name__=="__main__":
    report=collect()
    for scene in ("night","day"):
        for arm,v in report[scene].items():
            print(arm,"mae %.2f change %.2f spikes %.0f flicker %.0f sharp %.1f%%"%
                  (v["mae"],v["change"],v["spikes"],v["flicker"],v["sharp_percent"]))
    for f,terms in report["direct"].items():
        for t,arms in terms.items():print(f,t,[(a,round(r["relative"],4)) for a,r in arms.items()])
