"""Estimate a native root offset from the archival side views and the decoded hold mesh.

Brightness thresholds and visible surface coverage limit this to a fit; the
registered actor's sprite and submitted vertex bounds are independent evidence.
"""
import json
from pathlib import Path
import cv2
import numpy as np
from PIL import Image,ImageDraw
from scipy.optimize import minimize
from rt_stage_v_build import ART
from rt_stage_v_model import Figure, project,world_pose
from rt_stage_v_shots import ARCHIVE,read,write

def fit(folder,threshold):
    bgfolder=ART/"registration-background/capture"
    figure=Figure();cams=read(ARCHIVE/"figreg1/cams.json")
    evidence=[]
    for d,angle in (("figreg1",6),("figreg2",186)):
        for k in (1,2):
            name=f"frame_{k+1:06d}.png"
            real=np.asarray(Image.open(ARCHIVE/d/"frames"/name).convert("RGB"),dtype=np.int16)
            bg=np.asarray(Image.open(bgfolder/name).convert("RGB"),dtype=np.int16)
            field=np.uint8(np.max(abs(real-bg),axis=2)>threshold)
            # Compare hands, hood and shoulders against sky. Sun glare and the
            # changing native-to-fixture skyline are below this registration ROI.
            roi=field[155:330,565:1200].copy()
            roi=cv2.morphologyEx(roi,cv2.MORPH_OPEN,np.ones((3,3),np.uint8))
            roi=cv2.resize(roi.astype("f4"),None,fx=.5,fy=.5,interpolation=cv2.INTER_AREA)
            evidence.append((cams[k],angle,roi,real.astype("u1")))
    phase=figure.mesh(23,500)
    def compare(params,images=False):
        dx,dy,dz,scale,yaw=params;loss=[];results=[]
        for cam,angle,roi,original in evidence:
            positions=world_pose(phase,angle+yaw,(dx,dy,dz),scale)
            points,depth=project(positions,cam)
            pts=np.rint((points-[565,155])*8).astype("i4")
            mask=np.zeros(roi.shape,dtype=np.uint8)
            for tri in pts[figure.tris]:
                cv2.fillConvexPoly(mask,tri,255,shift=4)
            pred=mask.astype("f4")/255.
            dice=2*np.sum(roi*pred)/(np.sum(roi)+np.sum(pred))
            loss.append(float(1-dice))
            if images:
                img=original[155:330,565:1200].copy()
                boundary=cv2.resize(cv2.morphologyEx(mask,cv2.MORPH_GRADIENT,np.ones((2,2),"u1")),
                                    (img.shape[1],img.shape[0]))
                img[boundary>150]=(0,235,112)
                results.append(img)
        return (loss,results) if images else float(np.mean(loss))
    # Powell over a bounded, pixel-sampled objective, seeded by the surveyed
    # top-view offset. Always report each view's fit and its nominal control.
    initial=[0.,-23.,0.,.6247,0.]
    b=[(-25,25),(-50,5),(-20,20),(.55,.71),(-20,20)]
    result=minimize(compare,initial,method="Powell",bounds=b,
                    options=dict(xtol=.08,ftol=.0007,maxiter=6))
    errors,pictures=compare(result.x,True)
    sheet=Image.fromarray(np.vstack(pictures))
    sheet.save(folder/f"fit-{threshold}.jpg",quality=88)
    return dict(threshold=threshold,xyzWar3=result.x[:3].tolist(),scale=result.x[3],yawAdjustmentDeg=result.x[4],
                dicePerView=[1-e for e in errors],
                nominalDicePerView=[1-e for e in compare([0,0,0,.6247,0],True)[0]],
                roi="south and west, 6 then 186 degrees; hands, head and shoulder sky silhouette")
if __name__=="__main__":
    folder=ART/"model-registration";folder.mkdir(exist_ok=True)
    rows=[fit(folder,t) for t in (8,16)];write(folder/"fit.json",rows);print(rows)
