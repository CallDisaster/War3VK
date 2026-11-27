"""Extract actual world-frame CPU samples, VA and both caster accounts from a W1 capture."""
import argparse
import csv
import json
import math
from pathlib import Path
import re


def percentiles(values):
    values=sorted(values)
    return {f"p{q}":values[math.ceil(len(values)*q/100)-1] for q in (50,99)}


# Fixed views in the two reviewed G2 maps (rotation, angle of attack).
PITCH_VIEWS = {"F2460g":(356.348,4.250), "F2548g":(357.383,3.931), "F7440g":(345.250,353.933)}
FAR_TYPES = ("L04V","L04W","L04Y","L050")


def pitch_view(planes):
    if len(planes)!=6:
        return None
    x,y,z = planes[-1][:3]
    if not 0.999 < math.hypot(x,y,z) < 1.001:
        return None
    # The captured final plane points back toward the eye.
    yaw=math.degrees(math.atan2(-y,-x))
    pitch=math.degrees(math.atan2(-z,math.hypot(x,y)))
    for name,(rotation,attack) in PITCH_VIEWS.items():
        if max(abs(math.remainder(yaw-rotation,360)),abs(math.remainder(pitch-attack,360))) < 0.08:
            return name
    return None


def summarize(folder, receipt, require_cpu=False):
    logs=folder/"warvk-logs"
    if not logs.is_dir():
        logs=folder/"logs"
    counts=[]
    shadow=[]
    for path in sorted(logs.rglob("host.log*")):
        last = None
        with path.open(encoding="utf-8",errors="replace") as stream:
            for line in stream:
                if line.startswith("D3D9 shadow-host: "):
                    stats=json.loads(line.split(": ",1)[1])
                    last={k:stats[k] for k in ("receiverDraws","castersDrawn","replayRejected",
                                               "castersRefused","mapRenders") if k in stats}
                m=re.search(r"frontRefusedNotRequired=(\d+)",line)
                if m:
                    counts.append(int(m[1]))
        if last is not None:
            shadow.append(dict(log=str(path),**last))
    for path in logs.rglob("War3_d3d9.log"):
        counts.extend(map(int,re.findall(r"frontRefusedNotRequired=(\d+)",path.read_text(errors="replace"))))
    cpu=[]
    for path in logs.rglob("w1-frame-cpu.csv"):
        with path.open(newline="") as f:
            for row in csv.reader(f):
                frame,ticks,cycles,wall=map(int,row)
                cpu.append((ticks/10000,cycles,wall/1000))
    if require_cpu and not cpu:
        raise RuntimeError(f"no W1 world-frame CPU samples in {logs}")
    result=dict(host=shadow,frontRefusedNotRequired=max(counts,default=None),worldFrameSamples=len(cpu))
    if cpu:
        result.update(threadCpuMs=percentiles(v[0] for v in cpu),
                      threadCycles=percentiles(v[1] for v in cpu),presentWallMs=percentiles(v[2] for v in cpu))
    if receipt:
        result.update({k:receipt["summary"].get(k) for k in ("steadyLowUsable","minLowUsable")})
        for key in ("steadyLowUsable","minLowUsable"):
            if result[key] is not None:
                result[key+"MiB"]=result[key]/(1024*1024)
        result["farViews"]=[]
        for sample in receipt.get("observer",{}).get("samples",[]):
            doodads=sample.get("doodads",{})
            if not doodads.get("ready") or not doodads.get("region"):
                continue
            objects=[dict(type=m["type"],creation=m["creation"],gate=m.get("ownBoundsGate"),terrain=m.get("scannedTerrainVisibleCells"),
                          listed=m.get("listedCount")) for m in doodads["matches"] if m["model"].startswith("far_")]
            result["farViews"].append(dict(t=sample["t"],bounds=doodads["region"]["bounds"],objects=objects,
                                           shot=pitch_view(doodads["region"].get("planes",[]))))
    return result


def read_run(path):
    receipt_path=path/"receipt.json" if path.is_dir() else path
    if receipt_path.is_file():
        receipt=json.loads(receipt_path.read_bytes())
        if "runnerReceipt" in receipt:  # the server receipt printed by w1_editor
            receipt_path=Path(receipt["runnerReceipt"])
            receipt=json.loads(receipt_path.read_bytes())
        return summarize(receipt_path.parent,receipt)
    if path.is_dir():                  # a plain run_s3 capture has just the logs
        return summarize(path,None)
    raise FileNotFoundError(path)


def compare_pitch(off,on):
    result={}
    for key in ("threadCpuMs","threadCycles","presentWallMs","steadyLowUsableMiB","minLowUsableMiB"):
        result[key]={"off":off[key],"on":on[key]}
    for name,arm in (("off",off),("on",on)):
        if not arm["worldFrameSamples"] or not arm["farViews"]:
            raise ValueError(f"no measured world frames or far views in {name} arm")
        rows=[item for view in arm["farViews"] for item in view["objects"] if item["listed"] is not None]
        result[name]=dict(worldFrames=arm["worldFrameSamples"], duplicateSamples=sum(r["listed"]>1 for r in rows),
            zeroTerrainVisibleAndListed={code:sum(r["type"]==code and r["terrain"]==0 and r["gate"]=="pass"
                                                  and r["listed"]==1 for r in rows)
                                         for code in ("L04V","L04W","L04Y","L050")})
        by_view={}
        for shot in PITCH_VIEWS:
            objects=[obj for view in arm["farViews"] if view["shot"]==shot for obj in view["objects"]]
            by_view[shot]={}
            for code in FAR_TYPES:
                counts={}
                for obj in objects:
                    if obj["type"]==code and all(obj[k] is not None for k in ("terrain","gate","listed")):
                        key=f'{obj["terrain"]}/{obj["gate"]}/{obj["listed"]}'
                        counts[key]=counts.get(key,0)+1
                by_view[shot][code]=counts
        result[name]["samplesByTerrainGateListed"]=by_view
        result[name]["missingViewTypes"]=[f"{shot}/{code}" for shot,types in by_view.items()
                                          for code,counts in types.items() if not counts]
    return result


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--pitch-pair",action="store_true",help="compact comparison, off then on")
    parser.add_argument("run",type=Path,nargs="+")
    args=parser.parse_args()
    reports=[read_run(path) for path in args.run]
    if args.pitch_pair:
        if len(reports)!=2:
            parser.error("--pitch-pair requires an off and an on receipt")
        reports=[compare_pitch(*reports)]
    for report in reports:
        print(json.dumps(report,indent=2))
