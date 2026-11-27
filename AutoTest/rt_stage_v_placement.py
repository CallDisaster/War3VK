"""Measure the native top-view silhouette relative to the authored pose at the map origin."""
import argparse
import math

import cv2
import numpy as np
from PIL import Image

from rt_stage_v_build import ART
from rt_stage_v_join import join
from rt_stage_v_model import Figure, project, world_pose
from rt_stage_v_probe import label
from rt_stage_v_shots import read,write


def translation(mask, prediction):
    y,x=np.where(prediction)
    patch=np.float32(prediction[y.min():y.max()+1,x.min():x.max()+1])
    correlation=cv2.matchTemplate(np.float32(mask),patch,cv2.TM_CCORR)
    _,overlap,_,(u,v)=cv2.minMaxLoc(correlation)
    return float(2*overlap/(mask.sum()+patch.sum())),u-x.min(),v-y.min()


def measure(run,plate):
    receipt=read(run/"probe.json")
    manifest=read(run/"capture/capture_manifest.json")
    if not receipt["complete"] or not manifest["complete"]:
        raise ValueError("a complete native registration run is required")
    figure=Figure()
    camera=read(ART/"shots/registration/timeline.json")[0]["camera"]
    result=[]
    joined=join(run)
    for row,identity in zip(manifest["frames"],joined,strict=True):
        image=np.asarray(Image.open(run/"capture"/row["file"]).convert("RGB"),dtype="i2")
        empty=np.asarray(Image.open(plate/"capture"/row["file"]).convert("RGB"),dtype="i2")
        h,w=image.shape[:2]
        if empty.shape!=image.shape:
            raise ValueError(f"render a registration-plate with --extent {w} {h}")
        root=identity["mapWorld"]
        world=world_pose(figure.mesh(row["sequence"],row["phaseMs"]),6,np.array(root)-[-2194,1152,2002])
        uv,depth=project(world,camera)
        if np.any(depth<=1):raise ValueError("registration camera intersects figure")
        uv=(uv-[951,481.5])*(h/963)+[w/2,h/2]
        focal=.5*h/math.tan(math.radians(camera["fovDeg"]*.5))
        units_per_px=float(np.median(depth)/focal)
        padding=math.ceil(80/units_per_px)
        x0,y0=np.maximum(np.floor(uv.min(0)).astype(int)-padding,0)
        x1,y1=np.minimum(np.ceil(uv.max(0)).astype(int)+padding,[w,h])
        predicted=np.zeros((y1-y0,x1-x0),"u1")
        pts=np.rint((uv-[x0,y0])*16).astype("i4")
        for tri in pts[figure.tris]:
            cv2.fillConvexPoly(predicted,tri,1,shift=4)
        delta=np.max(abs(image[y0:y1,x0:x1]-empty[y0:y1,x0:x1]),axis=2)
        fits=[]
        for threshold in (12,20,30):
            mask=np.uint8(delta>threshold)
            if not mask.any() or mask.mean()>.8:
                raise ValueError("native figure cannot be isolated from the plate; inspect both pictures")
            score,dx,dy=translation(mask,predicted)
            fits.append(dict(threshold=threshold,dice=score,pixelShiftXY=[int(dx),int(dy)],
                             apparentWar3XY=[float(-dy*units_per_px),float(dx*units_per_px)]))
        identity.update(topViewFits=fits,unitsPerPixelAtMedianMeshDepth=units_per_px)
        result.append(identity)
    write(run/"placement.json",result)
    print(run/"placement.json")


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run");parser.add_argument("--plate",default="registration-plate")
    args=parser.parse_args()
    measure(ART/"runs"/label(args.run),ART/label(args.plate))
