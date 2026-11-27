"""Project three surveyed native fiducials and locate the rotation in the archived native pictures."""
import argparse
import json
import math
import os
import subprocess
from pathlib import Path
import cv2
import numpy as np
from PIL import Image
from scipy.signal import fftconvolve
from rt_stage_v_build import ART, FROZEN_HOST as HOST, prior
from rt_stage_v_probe import label
from rt_stage_v_shots import ARCHIVE, read, write

def silhouette_rotation():
    imgs=[np.asarray(Image.open(ARCHIVE/d/"frames/frame_000001.png").convert("RGB"),dtype=np.int16)
          for d in ("figreg1","figreg2")]
    samples=[]
    # Changes isolate the rotating figure from identical background rocks. Use the
    # largest component and report threshold sensitivity of this brightness mask.
    for threshold in (10,15,20,25,30):
        masks=[]
        for first,second in (imgs,imgs[::-1]):
            mask=np.uint8(np.max(first-second,axis=2)>threshold)[250:730,450:1300]
            mask=cv2.morphologyEx(mask,cv2.MORPH_CLOSE,np.ones((7,7),np.uint8))
            count,labels,fields,centres=cv2.connectedComponentsWithStats(mask)
            if count<2:
                raise ValueError("missing native silhouette")
            masks.append(np.float32(labels==1+np.argmax(fields[1:,cv2.CC_STAT_AREA])))
        # For projection P the turned silhouette at X corresponds to 2P-X.
        overlap=fftconvolve(*masks,mode="full")
        y,x=np.unravel_index(overlap.argmax(),overlap.shape)
        samples.append(dict(threshold=threshold,pivotPx=[450+x/2,250+y/2],
                            dice=float(2*overlap[y,x]/(masks[0].sum()+masks[1].sum()))))
    return samples

def markers(folder,host,hand):
    cams=read(ARCHIVE/"figreg7/cams.json")
    stages=[dict(t=i,camera=dict(enabled=True,fovDeg=40,nearZ=1,farZ=240000,
                                 **{k:cam[k] for k in ("eye","target","up")})) for i,cam in enumerate(cams)]
    write(folder/"timeline.json",stages);write(folder/"scene.json",dict(assets=[],instances=[]))
    cfg=dict(enabled=True,hideUiOverlay=True,timeline="timeline.json",scene="scene.json",
             atmosphere={"enabled":False},clouds={"enabled":False},stars={"intensity":0},
             grade={"exposure":0,"bloomIntensity":0,"vignette":0,"letterboxAspect":0},
             capture=dict(enabled=True,fps=1,startTime=0,warmupFrames=1,maxFrames=2))
    config=folder/"config.json";write(config,cfg)
    env=dict(os.environ,DXVK_LOG_PATH=str(folder),WARVK_RT_DIRECT="0",DXVK_SHADER_CACHE="0",
             PATH=os.pathsep.join((str(prior.LLVM),str(prior.SDK),os.environ["PATH"])))
    with prior.lease("game"),(folder/"run.log").open("w") as log:
        prior.available()
        subprocess.run([host,"--rt-registration-fixture",config,folder/"capture","1902","963",hand,"off"],
                       env=env,stdout=log,stderr=subprocess.STDOUT,timeout=145,check=True,
                       creationflags=subprocess.BELOW_NORMAL_PRIORITY_CLASS)
    rows=[]
    for i,cam in enumerate(cams,1):
        im=np.asarray(Image.open(folder/"capture"/f"frame_{i:06d}.png").convert("RGB"),dtype=np.int16)
        mask=np.uint8((im[:,:,1]>im[:,:,0]+30)&(im[:,:,2]>im[:,:,0]+22))
        _,_,stats,centres=cv2.connectedComponentsWithStats(mask)
        found=centres[1:][stats[1:,4]>60]
        if not len(found):
            raise ValueError(f"no fiducial found in {folder}, peak {im.max(axis=(0,1))}")
        eye=np.array(cam["eye"]); focal=im.shape[0]/(2*math.tan(math.radians(20)))
        for name,world in [("A",[-2194,1152,2002]),("B",[-2194,1552,2002]),("C",[-1794,1152,2002])]:
            x,y,z=np.array(world)-eye
            uv=np.array([951+focal*y/-z*(1 if hand=="lh" else -1),481.5-focal*x/-z])
            if np.any(uv<15) or np.any(uv>[1887,948]):
                continue
            dist=np.linalg.norm(found-uv,axis=1); measured=found[np.argmin(dist)]
            rows.append(dict(view=cam["name"],marker=name,expected=uv.tolist(),measured=measured.tolist(),
                             residualPx=float(min(dist)),unitsPerPixel=float(-z/focal)))
    if len(rows)<4 or max(r["residualPx"] for r in rows)>1.1:
        raise ValueError(rows)
    return rows

if __name__=="__main__":
    arg=argparse.ArgumentParser(description=__doc__);arg.add_argument("name")
    arg.add_argument("--hand",choices=["lh","rh"],default="lh")
    args=arg.parse_args();folder=ART/label(args.name);folder.mkdir()
    write(folder/"rotation.json",silhouette_rotation())
    result=markers(folder,HOST,args.hand);write(folder/"markers.json",result)
    print(f"{len(result)} native marker projections; max residual {max(v['residualPx'] for v in result):.3f} px")
