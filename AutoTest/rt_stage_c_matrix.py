"""Stage B device matrix with separate functional failures and local layer availability."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
import time

import rt_stage_b as stage_b
import rt_stage_b_audit as api


def run_matrix(name, env, pause, deadline, output):
    stage_b.ART=api.ART=output
    states={}
    def run(tag, **options):
        folder=output/(name+"-"+tag)
        try:
            stage_b.run_case(argparse.Namespace(name=folder.name, **options),env.copy(),pause,deadline)
            if options.get("audit") or options["action"]=="audit":
                trace=folder/"api.txt"
                if not trace.is_file() or not trace.stat().st_size:
                    states[tag]="not validated here: functional check passed; API dump layer unavailable"
                    return
            if options.get("validation"):
                logs="\n".join(p.read_text(errors="replace") for p in folder.glob("*.log"))
                if 'Inserted device layer "VK_LAYER_KHRONOS_validation"' not in logs:
                    raise ValueError("validation layer did not load")
            states[tag]="passed"
        except (ValueError,KeyError,IndexError,StopIteration) as exc:
            if options.get("validation") and str(exc)=="validation layer did not load" and (folder/"result.json").is_file():
                logs="\n".join(p.read_text(errors="replace") for p in folder.glob("*.log"))
                states[tag]=("failed: Vulkan validation diagnostic" if "VUID-" in logs or "SYNC-HAZARD" in logs
                             else "not validated here: functional check passed; synchronization layer unavailable")
            else:
                states[tag]="failed: "+str(exc)
        except (RuntimeError,OSError,subprocess.SubprocessError) as exc:
            states[tag]="failed: "+str(exc)
        finally:
            print(tag,states.get(tag,"interrupted"),flush=True)
    for tag,enabled,measure,validation,descriptor,missing in [
        ("on",True,True,True,"auto",None),("sets",True,True,True,"sets",None),
        ("off",False,True,False,"auto",None),("unmeasured",True,False,False,"auto",None),
        *((feature,True,True,False,"auto",feature) for feature in stage_b.MISSING)]:
        run(tag,action="device",enable=enabled,measure=measure,validation=validation,descriptor=descriptor,
            missing=missing,expect_unavailable=False,audit=bool(missing) or not enabled or not measure)
    for tag in ("reference","stock","default","idle"):
        run(tag,action="audit",stage_a=tag=="reference",enable=tag=="idle",measure=False,unset=tag=="default")
    required=["reference","stock","default","idle","unmeasured","off",*stage_b.MISSING]
    if all(states[t]=="passed" for t in required):
        try:
            compared=api.audit(name)
            (output/(name+"-audit.json")).write_text(json.dumps(compared,indent=2))
            states["audit"]=f"passed ({len(compared)} comparisons)"
        except (ValueError,OSError) as exc:
            states["audit"]="failed: "+str(exc)
    else:
        states["audit"]="not validated here: incomplete API dumps"
    status=1 if any(v.startswith("failed:") for v in states.values()) else int(any(v.startswith("not validated here") for v in states.values()))*2
    (output/(name+"-matrix.json")).write_text(json.dumps(dict(exit_code=status,cases=states),indent=2))
    return status


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--lock",required=True,type=Path);parser.add_argument("--name",required=True)
    args=parser.parse_args()
    if not args.name or Path(args.name).name!=args.name or args.name in (".",".."):parser.error("invalid name")
    root=stage_b.ROOT/"AutoTest/artifacts/rt_stage_c"
    root.mkdir(exist_ok=True,parents=True)
    lease=[sys.executable,"-I",str(args.lock.resolve())]
    def pause():
        if args.lock.with_name("PAUSE_HEAVY").exists(): raise SystemExit("PAUSE_HEAVY")
    pause()
    env=dict(os.environ,PATH=os.pathsep.join((str(stage_b.LLVM),str(stage_b.SDK),os.environ["PATH"])))
    subprocess.run(lease+["acquire","game","astra-rt","600"],check=True)
    try: rc=run_matrix(args.name,env,pause,time.monotonic()+165,root)
    finally: subprocess.run(lease+["release","game","astra-rt"],check=True)
    sys.exit(rc)
