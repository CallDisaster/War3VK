"""Single-instance Sonne run with the original restricted-desktop launcher and game lease."""
import argparse
import json
import os
from pathlib import Path
import re
import secrets
import shutil
import sys

from rt_stage_e2 import available, lease
from sky2_build import BASE, OUT, ROOT, digest
from w1_game import SCRATCH, SANDBOX, desktop_probe

MAPS=ROOT/"AutoTest/artifacts/v122_visual_api_20260914/warvk-sonne-20261126"
# Maps run_va already knows, run with its own length and actions (Claude 11-27,
# large-geoset default regression): a stock melee map and the campaign movie
# path that closes and recreates the device (needs --pre-acts 4:nomovie).
STOCK={"echo":SANDBOX/"Maps/FrozenThrone/(2)EchoIsles.w3x",
       "cine":ROOT/"AutoTest/artifacts/v122_visual_api_20260914/warvk-cine-20261118/launch.w3x"}

def timing(logs):
    samples=[]
    skipped=0
    for path in logs.rglob("host.log*"):
        text=path.read_text(errors="replace")
        skipped+=max((int(n) for n in re.findall(r"(?:stage0_skipped|skipped_total)=(\d+)",text)),default=0)
        for frame,sky,cloud in re.findall(r"game_sky_gpu frame=(\d+) sky_ms=([\d.]+) clouds_ms=([\d.]+)",text):
            if int(frame)>4:samples.append((float(sky),float(cloud)))
    def quantile(i,p):
        values=sorted(s[i] for s in samples)
        position=p*(len(values)-1)
        lo=int(position)
        return values[lo]+(position-lo)*(values[min(lo+1,len(values)-1)]-values[lo])
    return dict(samples=len(samples),stage0Skipped=skipped,
                skyMs=[quantile(0,p) for p in (.5,.99)] if samples else None,
                cloudMs=[quantile(1,p) for p in (.5,.99)] if samples else None)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("map",choices=["sg4n4far","ssky1","ssea","ssea2","ssea3","ssea4","sbank","sbanksun","sgeo","sthr4","sg3n4","spbr","spbrflat","ssun","spre","spres","spre2","spres2",*STOCK])  # ssea: cloud-sea probe (Claude 11-27)
    p.add_argument("arm",choices=["baseline","off","clear","clouds"])
    p.add_argument("--shot-sun",action="store_true",help="use the separately authored copy for signed sun checks")
    p.add_argument("--env",action="append",default=[],help="extra KEY=VALUE for the game process")
    p.add_argument("--pre-acts",default="",help="run_va actions before the captures, e.g. 4:nomovie")
    p.add_argument("--dry-run",action="store_true")
    a=p.parse_args()
    tag="-sky2-"+secrets.token_hex(6)
    name=f"va-auto-{a.map}-laa-r1{tag}"
    job=OUT/"live"/name
    job.mkdir(parents=True)
    base=BASE if a.arm=="baseline" else OUT/"package"
    pkg=job/"package"
    shutil.copytree(base,pkg)
    if a.arm!="baseline":
        ini=pkg/"WarVK/settings.ini"
        body=ini.read_text(encoding="utf-8-sig").replace("physicalSky.enabled=0",
            "physicalSky.enabled="+str(int(a.arm!="off"))).replace("physicalSky.clouds=0",
            "physicalSky.clouds="+str(int(a.arm=="clouds")))
        ini.write_text(body,encoding="utf-8-sig")
    filename="sonne_"+a.map[1:]+".w3x"
    source=STOCK[a.map] if a.map in STOCK else (OUT/"maps" if a.shot_sun else MAPS)/filename
    record={"map":str(source),"sha256":digest(source),"arm":a.arm,"env":a.env,"preActs":a.pre_acts,
            "host":digest(pkg/"WarVK/x64/warvk-d3d9-host.exe"),"d3d9":digest(pkg/"d3d9.dll"),
            "single":True,"phase":"prepared","gameStarted":False}
    receipt=job/"sky2.json"
    receipt.write_text(json.dumps(record,indent=2),encoding="utf-8")
    print(receipt,flush=True)
    if a.dry_run:return
    pool=(SANDBOX/"_AutoTestInstances").resolve(strict=True)
    instance=(pool/name).resolve()
    if instance.parent!=pool or instance.exists(): raise RuntimeError("instance must be fresh and owned")
    try:
        for key in list(os.environ):
            if key.startswith("VA_") or key.startswith("WARVK_CINEMATIC"):del os.environ[key]
        os.environ.update(VA_OUT=str(job),VA_CAP_DIR=str(job/"captures"),VA_AUTO=str(pkg),
                          VA_MANAGED="",VA_EXTRA_ENV=";".join(["WARVK_GAME_SKY_TIMERS=1","WARVK_D3D9_CASTER_AUDIT=0",*a.env]),
                          VA_ACTS=";".join(([a.pre_acts] if a.pre_acts else [])+[f"{i}:cap=t{i:03d}" for i in range(16,109,2)]))
        sys.path.insert(0,str(SCRATCH))
        import run_va
        run_va.FRONT=pkg/"WarVK/x64/warvk-d3d9-front.dll"
        run_va.HOST=pkg/"WarVK/x64/warvk-d3d9-host.exe"
        if a.map not in STOCK: run_va.MAPS[a.map]=(source,110,[])
        sys.argv=[str(SCRATCH/"run_va.py"),"--arm","auto","--map",a.map,"--exe","laa","--round","1",f"--tag={tag}"]
        with lease("game"):
            available()
            record["phase"]="desktop"
            desktop_probe(job)
            available()
            record["phase"]="run_va"
            run_va.main()
            actual=json.loads((job/name/"receipt.json").read_text())
            record["gameStarted"]=bool(actual.get("gameLaunch"))
            record["summary"]=actual["summary"]
            usable=actual["summary"].get("steadyLowUsable")
            record["lowUsableMiB"]=None if usable is None else usable/1048576
            if (actual["errors"] or not record["gameStarted"] or actual.get("exitCode")!=0 or
                actual.get("fallback") or actual.get("forced") or actual.get("timedOut") or
                actual["summary"].get("inGameAt") is None):
                raise RuntimeError(f"Incomplete run: {job/name/'receipt.json'}")
            record["phase"]="complete"
    except BaseException as error:
        record["error"]=str(error)
        raise
    finally:
        if instance.exists() and instance.resolve().parent==pool:
            logs=instance/"probe-01/root/WarVK/logs"
            if logs.is_dir():shutil.copytree(logs,job/"logs")
            shutil.rmtree(instance)
        receipt.write_text(json.dumps(record,indent=2),encoding="utf-8")
    metrics=timing(job/"logs")
    record["sky"]=metrics
    enabled=a.arm in ("clear","clouds")
    if (bool(metrics["samples"])!=enabled or
        bool(metrics["stage0Skipped"])!=(enabled and a.map=="ssky1")):
        record["phase"]="measurement failed"
    receipt.write_text(json.dumps(record,indent=2),encoding="utf-8")
    if record["phase"]!="complete":raise RuntimeError(f"Unexpected physical sky counters: {receipt}")

if __name__=="__main__":main()
