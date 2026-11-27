"""Join registered map/sprite coordinates, accepted native draw bounds and the mist cascades."""
import argparse
from collections import Counter
from itertools import product
import json
from pathlib import Path
import numpy as np
from rt_stage_v_build import ART
from rt_stage_v_probe import label
from rt_stage_v_shots import read,write

def coverage(box,cascades,res):
    xyz=np.array([(*p,1.) for p in product(*zip(box[:3],box[3:]))])
    result=[]
    for i,c in enumerate(cascades):
        clip=xyz@np.array(c["fromWorld"]).reshape(4,4)
        if not np.all(clip[:,3]>0):
            continue
        v=clip[:,:3]/clip[:,3,None]
        lo,hi=v.min(0),v.max(0)
        if np.all(hi>=[-1,-1,0]) and np.all(lo<=[1,1,1]):
            result.append(dict(cascade=i,unitsPerTexel=c["worldUnitsPerTexel"],
                               extentTexels=((hi[:2]-lo[:2])*res*.5).tolist()))
    return result

def join(path):
    manifest=read(path/"capture/capture_manifest.json")
    frames=manifest["frames"] or [manifest["lastObserved"]]
    trace=[json.loads(r) for r in (path/"casters.jsonl").read_text().splitlines() if r.strip()]
    output=[]
    for f in frames:
        handle=f.get("actorHandle",f.get("handle",0))
        if not handle:
            output.append(dict(handle=0,status="actor never registered"));continue
        # Frame IDs in caster traces belong to BeforeUi, not the map's Present clock.
        # The director writes the exact BeforeUi serial for committed pictures.
        serial=f.get("sourceFrame")
        rows=[r for r in trace if r.get("handle")==handle and (serial is None or r["frame"]==serial)]
        accepted=[r for r in rows if r["refusal"]==0 and "bounds" in r]
        p=np.array(f["mapWorld"]);s=np.array(f["spriteWorld"])
        item=dict(absoluteFrame=f.get("absoluteFrame"),beforeUi=serial,handle=handle,
                  mapWorld=p.tolist(),spriteWorld=s.tolist(),spriteMinusMap=(s-p).tolist(),
                  annotated=len(rows),classCounts=dict(Counter(r["casterClass"] for r in rows)),
                  refusalCounts=dict(Counter(r["refusal"] for r in rows)))
        if "spriteMatrix3x4" in f:
            item["spriteMatrix3x4"]=f["spriteMatrix3x4"]
            item["spriteUniformScale"]=f["spriteUniformScale"]
        if serial is not None and accepted:
            b=np.asarray([r["bounds"] for r in accepted])
            box=np.r_[b[:,:3].min(0),b[:,3:].max(0)]
            item["acceptedWorldBounds"]=box.tolist()
            layer=next((r for r in trace if r["frame"]==serial and "cascades" in r),None)
            if layer:
                item.update(actualResolution=layer["resolution"],sunAgreement=layer["sunAgreement"],
                            coverage=coverage(box,layer["cascades"],layer["resolution"]))
        output.append(item)
    return output

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("run");args=p.parse_args()
    directory=ART/"runs"/label(args.run)
    result=join(directory);write(directory/"registration-and-casters.json",result)
    print(json.dumps(result[:2],indent=2))
