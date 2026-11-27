"""Verify raster/CPU/GPU witnesses and collect the real-scene measurements."""
import argparse
import json
import math
from pathlib import Path
import subprocess
import sys

import numpy as np
from PIL import Image
from rt_stage_c import ART, SHOTS, compare


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def check_reference(row, control):
    ref=row["reference"]
    require(ref["samples"]>=20 and ref["visible"]>0 and ref["primary_mask_hits"]>0 and ref["alpha_checks"]>0,
            "incomplete CPU reference")
    for field in ("depth_or_coverage_errors","opaque_errors","cutout_errors","uv_errors"):
        require(ref[field]==0,field)
    require(ref["max_depth_error"]<=2e-5 and ref["max_origin_delta"]<=.01 and ref["max_alpha_error"]<=2/255,
            "CPU projection, origin or alpha tolerance")
    if control:
        require(row["potential_alpha_hole_placements"]>0 and ref["rejected_sample_candidates"]>0
                and row["blocked_cutout"]>row["blocked_opaque"],"positive alpha control did not exercise a hole and a blocker")


def read_shot(folder, control=False):
    cold,center,warm=[json.loads((folder/f"scene_{i}.json").read_text()) for i in (1,2,3)]
    require([s["cold"] for s in (cold,center,warm)]==[1,0,0], "unexpected AS rebuild")
    require(cold["gpu_ms"][0]>0 and center["gpu_ms"][0]==warm["gpu_ms"][0]==0 and
            all(math.isfinite(n) and n>0 for n in center["gpu_ms"][1:]),"missing build or dispatch time")
    r=center["resources"]
    require(r["blas"]["created"]==3*center["meshes"] and r["tlas"]["created"]==3 and
            r["upload"]["destroyed"]==r["upload"]["created"], "AS instancing/staging lifetime")
    check_reference(center,control)
    pixels=np.asarray(Image.open(folder/"scene_2_sun.png").convert("RGB"))
    depth=np.fromfile(folder/"scene_2.d32",dtype="<f4").reshape(pixels.shape[:2])
    # The film fixtures use LH forward depth and clear to one.
    sky=depth==1
    require(np.isfinite(depth).all() and np.array_equal((pixels==[64,128,220]).all(axis=2),sky),
            "sky disagrees with raster depth")
    blocked=(pixels==0).all(axis=2)
    lit=(pixels==255).all(axis=2)
    require(int((~sky).sum())==center["rays"] and int(blocked.sum())==center["blocked_cutout"]
            and (blocked|lit|sky).all(), "visibility PNG or ray count differs")
    rows=lambda name:[json.loads(s) for s in (folder/name).read_text().splitlines()]
    return dict(cold=cold,center=center,warm=warm,fixture=rows("fixture.jsonl"),timers=rows("rt_film_timing.jsonl"),
                ms_per_million=[ms*1e6/center["rays"] for ms in center["gpu_ms"][2:4]])


def collect(prefix):
    data={}
    for shot in SHOTS:
        query,stock,cull=[f"{prefix}-{tag}{shot}" for tag in ("","raster-","cull-")]
        compare(stock,cull)
        compare(query,stock)
        entry=read_shot(ART/query/"capture")
        for label,run in (("culling_off",stock),("culling_on",cull)):
            entry[label]=[json.loads(s) for s in (ART/run/"capture/rt_film_timing.jsonl").read_text().splitlines()]
        if shot=="day3480":
            other=f"{prefix}-culled-rays-{shot}"
            compare(query,other)
            original=ART/query/"capture"
            culled=ART/other/"capture"
            for i in (1,2,3):
                name=f"scene_{i}_sun.png"
                require(np.array_equal(np.asarray(Image.open(original/name)),np.asarray(Image.open(culled/name))),
                        "camera culling changed sun visibility")
            full=read_shot(culled)["center"]
            require(full["placements"]==entry["center"]["placements"],"camera culling removed TLAS instances")
        data[shot]=entry
    data["control"]=read_shot(ART/(prefix+"-control")/"capture",True)
    (ART/(prefix+"-results.json")).write_text(json.dumps(data,indent=2))
    for shot,row in data.items():
        center=row["center"]
        print(shot,center["rays"],"rays; GPU ms",center["gpu_ms"],"explicit peak bytes",center["peak"])


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("prefix")
    p.add_argument("--run",action="store_true")
    p.add_argument("--validation",action="store_true")
    p.add_argument("--lock",type=Path)
    a=p.parse_args()
    if Path(a.prefix).name!=a.prefix or a.prefix in ("",".",".."):p.error("invalid prefix")
    partial=False
    if a.run:
        if not a.lock:p.error("--run requires --lock")
        for shot in (*SHOTS,"control"):
            cases=[("",[])]
            if shot!="control":cases.extend([("raster-",["--depth-only"]),("cull-",["--depth-only","--cull"])])
            if shot=="day3480":cases.append(("culled-rays-",["--cull"]))
            for tag,flags in cases:
                cmd=[sys.executable,"-B",str(Path(__file__).with_name("rt_stage_c.py")),"--lock",str(a.lock),
                     "scene","--shot",shot,"--name",f"{a.prefix}-{tag}{shot}",*flags]
                if a.validation:cmd.append("--validation")
                rc=subprocess.run(cmd).returncode
                if rc==2 and a.validation:
                    partial=True
                elif rc:raise SystemExit(rc)
    collect(a.prefix)
    if partial: print("Functional checks completed; not validated here");sys.exit(2)


if __name__=="__main__":
    main()
