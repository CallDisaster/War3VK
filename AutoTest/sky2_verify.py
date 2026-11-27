"""Exercise the product BeforeUi on the three recorded War3 camera matrices."""
import argparse
import json
import math
import os
from pathlib import Path
import re
import subprocess

import numpy as np
from PIL import Image, ImageDraw
from rt_stage_e2 import available, lease
from sky1_verify import film_to_game, measured
from sky2_build import OUT, SDK

SKY1 = OUT.parent/"sky1"
HOST = OUT/"package/WarVK/x64/warvk-d3d9-host.exe"

def run(frame, mode, native, validation=False, moving=False):
    data=json.loads((SKY1/"comparison.json").read_text())["states"][str(frame)]
    camera=dict(data["settledWar3"])
    angle=math.radians(data["sunElevationDeg"])
    camera.update(sunDirection=[-math.cos(angle),0,-math.sin(angle),0],sunColor=[1,1,1,0],
                  nativeSky=native,frames=1 if mode=="off" else 40)
    camera["sunStepDeg"]=.002 if moving else 0
    suffix=("-validation" if validation else "")+("-moving" if moving else "")
    job=OUT/"fixture"/f"{frame}-{mode}-{'tag' if native else 'empty'}{suffix}"
    job.mkdir(parents=True,exist_ok=True)
    (job/"camera.json").write_text(json.dumps(camera),encoding="utf-8")
    (job/"settings.ini").write_text(f"[PlayerSettings]\nphysicalSky.enabled={int(mode!='off')}\n"
                                   f"physicalSky.clouds={int(mode=='clouds')}\n",encoding="utf-8-sig")
    env={k:v for k,v in os.environ.items() if not k.startswith(("WARVK_CINEMATIC","WARVK_D3D9_STREAM"))}
    env.update(WARVK_GAME_SKY_TIMERS="1",DXVK_LOG_PATH=str(job),DXVK_SHADER_CACHE_PATH=str(job))
    if native and mode!="off":
        stale=job/"cinematic_config.json"
        stale.write_text('{"enabled":true,"sun":{"elevationDeg":80},"camera":{"enabled":false}}',encoding="ascii")
        env["WARVK_CINEMATIC_CONFIG"]=str(stale)
    if validation:
        settings=job/"vk_layer_settings.txt"
        settings.write_text("khronos_validation.validate_sync = true\n",encoding="ascii")
        env.update(DXVK_DEBUG="validation",VK_LAYER_PATH=str(SDK),VK_LAYER_SETTINGS_PATH=str(settings),
                   VK_LAYER_VALIDATE_SYNC="1",VK_INSTANCE_LAYERS="VK_LAYER_KHRONOS_validation")
    with lease("game"), (job/"host.log").open("w") as log:
        available()
        subprocess.run([HOST,"--game-sky-fixture",job/"camera.json",job/"result.png"],cwd=job,env=env,
                       creationflags=subprocess.BELOW_NORMAL_PRIORITY_CLASS,check=True,timeout=155,
                       stdout=log,stderr=subprocess.STDOUT)
    if validation:
        driver="\n".join(p.read_text(errors="replace") for p in job.glob("*.log"))
        if "Validation layers not found" in driver or "VK_LAYER_KHRONOS_validation" not in driver:
            raise RuntimeError("validation layer did not load")
        if re.search(r"VUID-|SYNC-HAZARD",driver):raise RuntimeError(f"validation error: {job}")
    if native and mode!="off":
        log=(job/"host.log").read_text(errors="replace")
        if "Cinema enabled" in log or "stage0_skipped=40" not in log:
            raise RuntimeError(f"product sky did not own the frame: {job}")
    return job

def compare():
    stats={}
    sheet=Image.new("RGB",(4*420,3*240))
    pen=ImageDraw.Draw(sheet)
    rows=json.loads((SKY1/"comparison.json").read_text())["states"]
    for row,(name,data) in enumerate(rows.items()):
        cam=data["settledWar3"]
        film=np.asarray(Image.open(data["reference"]).convert("RGB"))
        mask=np.asarray(Image.open(SKY1/f"previews/{name}-mask.png"))>0
        columns=[("G2 film",film),("SKY1 dome",np.asarray(Image.open(SKY1/f"previews/{name}-aligned.png")))]
        for mode in ("clear","clouds"):
            job=OUT/f"fixture/{name}-{mode}-empty"
            pic=np.asarray(Image.open(job/"result.png").convert("RGB"))
            aligned,overlap=film_to_game(pic,film.shape,cam,data["filmCamera"])
            assert np.all(overlap[mask])
            assert np.any(pic) and np.all(pic[0]==0)
            columns.append((f"SKY2 {mode}",aligned))
            logs=(job/"host.log").read_text(errors="replace")
            times=re.findall(r"game_sky_gpu frame=(\d+) sky_ms=([\d.]+) clouds_ms=([\d.]+)",logs)
            values=np.array(times,dtype=float)
            assert len(values),"missing GPU timestamps"
            warm=values[values[:,0]>4]
            assert len(warm)>=20 and "final frames=40 stage0_skipped=0" in logs,"incomplete empty-sky fixture"
            sky_pixels=aligned[mask]
            stats[f"{name}-{mode}"]=dict(deltaE00=measured(aligned,film,mask),timedSamples=len(warm),
                filmMeanRGB=film[mask].mean(axis=0).round(2).tolist(),
                gameMeanRGB=sky_pixels.mean(axis=0).round(2).tolist(),
                pureWhiteFraction=float((sky_pixels==255).all(axis=1).mean()),
                gpuMsP50P99=np.percentile(warm[:,1:],[50,99],axis=0).round(4).tolist())
        for i,(label,img) in enumerate(columns):
            sheet.paste(Image.fromarray(img).resize((420,211),Image.Resampling.LANCZOS),(420*i,row*240+24))
            pen.text((420*i+5,row*240+5),f"{name}  {label}",fill="white")
    def pixels(arm):return np.array(Image.open(OUT/f"fixture/2460-{arm}/result.png"))
    assert np.array_equal(pixels("clear-empty"),pixels("clear-tag")), "presence of fallback changed physical sky"
    assert not np.array_equal(pixels("off-empty"),pixels("off-tag")), "off removed native sky"
    (OUT/"fixture-results.json").write_text(json.dumps(stats,indent=2),encoding="utf-8")
    sheet.save(OUT/"film-sky-comparison.jpg",quality=94)
    print(json.dumps(stats,indent=2))

def live_pair(baseline,candidate):
    """Compare matched saved views without registration, resizing or tolerance."""
    def captures(run):
        path=Path(run)
        receipt=json.loads((path/"sky2.json").read_text(encoding="utf-8"))
        if receipt["phase"]!="complete":raise ValueError(f"incomplete live run: {path}")
        return receipt,{p.name:p for p in (path/"captures").rglob("t*.bmp")}
    a,left=captures(baseline)
    b,right=captures(candidate)
    if a["sha256"]!=b["sha256"] or not left or left.keys()!=right.keys():
        raise ValueError("different maps, missing captures or different capture schedules")
    results={}
    for name in sorted(left):
        x=np.asarray(Image.open(left[name]).convert("RGB"),dtype=np.int16)
        y=np.asarray(Image.open(right[name]).convert("RGB"),dtype=np.int16)
        if x.shape!=y.shape: raise ValueError(f"size changed at {name}")
        delta=np.abs(x-y)
        results[name]=dict(differentPixels=int(np.any(delta,axis=2).sum()),maxLevel=int(delta.max()))
    path=Path(candidate)/"pixel-comparison.json"
    path.write_text(json.dumps(dict(baseline=str(baseline),candidate=str(candidate),views=results),indent=2))
    print(path)
    if a["arm"]=="baseline" and b["arm"]=="off" and any(r["differentPixels"] for r in results.values()):
        raise SystemExit("captured live views differ; use matching camera/scene times to isolate the difference")

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("step",choices=("all","one","compare","live-pair"))
    p.add_argument("--runs",nargs=2,metavar=("BASELINE","CANDIDATE"))
    p.add_argument("--frame",type=int,default=2460)
    p.add_argument("--mode",choices=("clear","clouds","off"),default="clear")
    p.add_argument("--native",action="store_true")
    p.add_argument("--moving",action="store_true")
    p.add_argument("--validation",action="store_true")
    a=p.parse_args()
    if a.step=="live-pair":
        if not a.runs:p.error("live-pair requires --runs BASELINE CANDIDATE")
        live_pair(*a.runs)
        raise SystemExit(0)
    if a.step=="one":run(a.frame,a.mode,a.native,a.validation,a.moving)
    if a.step=="all":
        for frame in (1600,2460,7440):
            for mode in ("clear","clouds"):run(frame,mode,False)
        for mode,native in (("off",False),("off",True),("clear",True)):run(2460,mode,native)
    if a.step!="one":compare()
