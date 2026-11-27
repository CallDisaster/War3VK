"""The bounded, late-only r07/r08 cloud experiment. Run exactly once per receipt."""
import argparse
import contextlib
import subprocess
import hashlib
import os
from pathlib import Path
import time
import numpy as np
from PIL import Image
from rt_stage_d2 import CONTROLS,CONFIGS
from rt_stage_d import checked_name
from rt_stage_e2 import ART,HOST,LOCK,lease,fixture,rows,write
from rt_stage_e import compare_png

INPUTS=("cloud_depth","sky_view","transmittance","base_noise","detail_noise","weather")
OUTPUTS=("cloud_light","distance")
WRITER=dict(cloud_depth="NextGenRuntime::compose / CinemaGpu::snapshot",sky_view="war3_sky_view.comp",
    transmittance="war3_sky_transmittance.comp",base_noise="war3_cloud_noise_gen.comp",
    detail_noise="war3_cloud_noise_gen.comp",weather="war3_cloud_noise_gen.comp")


def launch(root,cfg,host,deadline):
    root.mkdir()
    uniform=root/"cloud-uniforms.bin"
    os.environ["WARVK_CLOUD_INPUT_LOG"]=str(uniform)
    try:
        with lease("game",deadline):
            remaining=deadline-time.monotonic()
            if remaining<1:raise TimeoutError
            try:
                fixture(LOCK,root,cfg,host=host,lit=False,measured=False,late=9,timeout=min(150,remaining),
                        lease=lambda _:contextlib.nullcontext())
            except subprocess.TimeoutExpired:
                if time.monotonic()>=deadline:raise TimeoutError
                raise
    finally:os.environ.pop("WARVK_CLOUD_INPUT_LOG",None)
    record=rows(root/"intermediates.jsonl")
    captures=sorted((root/"capture").glob("frame_*.png"))
    bindings=rows(root/"cloud-uniforms.bin.bindings.jsonl")
    blob=uniform.read_bytes()
    if len(record)!=48 or len(captures)!=48 or len(blob)%len(bindings):
        raise ValueError(f"incomplete cloud evidence in {root}")
    stride=len(blob)//len(bindings)
    manifest=[]
    for index,(keys,image) in enumerate(zip(record,captures)):
        if not all(name in keys for name in (*INPUTS,*OUTPUTS,"final")):raise ValueError(keys)
        frame=len(bindings)-len(record)+index
        rgba=np.asarray(Image.open(image).convert("RGB"))
        manifest.append(dict(capture=index+1,host=frame+1,
            uniform=hashlib.sha256(blob[frame*stride:(frame+1)*stride]).hexdigest(),
            rgb=hashlib.sha256(rgba.tobytes()).hexdigest(),**{k:keys[k] for k in (*INPUTS,*OUTPUTS,"final")}))
    write(root/"content.json",manifest)
    return manifest,captures


def experiment(name,host):
    out=ART/checked_name(name);out.mkdir()
    began=time.monotonic();deadline=began+1800
    result=dict(host=hashlib.sha256(host.read_bytes()).hexdigest(),pairs=[],outcome="running")
    try:
        for pair in range(20):
            if time.monotonic()>=deadline:raise TimeoutError
            config=CONFIGS[3+pair%2]
            folder=out/f"{pair+1:02}-{config[:3]}";folder.mkdir()
            arms=[];pictures=[]
            try:
                for arm in ("first","second"):
                    records,files=launch(folder/arm,CONTROLS/config/"config_000.json",host,deadline)
                    arms.append(records);pictures.append(files)
                changed=[]
                for i,(a,b) in enumerate(zip(*arms)):
                    if a["rgb"]==b["rgb"]:continue
                    inputs=[k for k in INPUTS if a[k]!=b[k]]
                    changed.append(dict(capture=i+1,host=a["host"],inputs=inputs,writers=[WRITER[k] for k in inputs],
                        outputs=[k for k in OUTPUTS if a[k]!=b[k]],uniform_equal=a["uniform"]==b["uniform"],
                        png=compare_png(pictures[0][i],pictures[1][i])))
                result["pairs"].append(dict(pair=pair+1,config=config,changed=changed))
                keep={x["capture"]-1 for x in changed}
                for arm in pictures:
                    for index,file in enumerate(arm):
                        if index not in keep:file.unlink()
                write(out/"result.json",result)
                print(pair+1,config,changed,flush=True)
                if changed:
                    result["outcome"]="first divergent pair"
                    break
            except TimeoutError:
                # Preserve every completed content manifest; retained PNGs only
                # have evidentiary value when their matching pair exists.
                for arm in pictures:
                    for file in arm:file.unlink()
                raise
        else:result["outcome"]="20 identical pairs"
    except TimeoutError:result["outcome"]="30-minute limit"
    finally:
        result["elapsed_seconds"]=time.monotonic()-began
        write(out/"result.json",result)


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("name");p.add_argument("--host",type=Path,default=HOST)
    a=p.parse_args();experiment(a.name,a.host)
