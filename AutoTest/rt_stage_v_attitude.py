"""Fit a common native placement and attitude using archived summit observations.

Compare a translation-only fit with a tilted pose. The D2 samples follow a
different camera and examine both nominal and map-compensated placements.
"""
from pathlib import Path
import cv2
import numpy as np
from PIL import Image
from scipy.optimize import minimize
from scipy.spatial.transform import Rotation
from rt_stage_v_build import ART
from rt_stage_v_model import Figure,project
from rt_stage_v_shots import ARCHIVE,read,write

def observations():
    all_views=[]
    def add(name,angle,cam,root,frame,actualdir,bgdir,roi,threshold):
        filename=f"frame_{frame:06d}.png"
        native=np.asarray(Image.open(actualdir/filename).convert("RGB"),dtype=np.int16)
        empty=np.asarray(Image.open(bgdir/filename).convert("RGB"),dtype=np.int16)
        # D2 is backlit. On side views the cloth and trim can be brighter than the background.
        delta=(empty-native).mean(2) if name.startswith("D2") else np.max(abs(native-empty),2)
        x,y,w,h=roi
        cut=np.uint8(delta[y:y+h,x:x+w]>threshold)
        cut=cv2.morphologyEx(cut,cv2.MORPH_OPEN,np.ones((3,3),"u1"))
        mask=cv2.resize(cut.astype("f4"),(w//4,h//4),interpolation=cv2.INTER_AREA)
        all_views.append((name,angle,cam,root,np.array([x,y]),mask))
    for d,angle in (("figreg1",6),("figreg2",186)):
        cams=read(ARCHIVE/d/"cams.json")
        for j in (1,2):
            add(d+("-south" if j==1 else "-west"),angle,cams[j],[-2194,1152,2002],j+1,
                ARCHIVE/d/"frames",ART/"registration-background/capture",(568,140,720,192),12)
    for d,root in (("figtest2",[-2194,1152,2002]),("figtest8",[-2189,1174,2002])):
        tl=read(ARCHIVE/d/"job/timeline_000.json")
        for i in (0,1,2):
            add("D2-"+d+"-"+str(i),6,tl[i]["camera"],root,i+1,ARCHIVE/d/"frames",
                ART/"d2-background"/d/"capture",(80,120,1728,346),18)
    return all_views

def run():
    figure=Figure();mesh=figure.mesh(23,500)
    rows=observations()
    def scores(parameters):
        dx,dy,dz,scale,yaw,tilt_x,tilt_y=parameters
        attitude=Rotation.from_euler("xy",[tilt_x,tilt_y],degrees=True)
        poses={angle:attitude.apply(Rotation.from_euler("z",angle+yaw,degrees=True).apply(mesh))*scale
               for angle in (6,186)}
        scores=[]
        for name,angle,cam,root,off,mask in rows:
            world=poses[angle]+np.array(root)+np.array([dx,dy,dz])
            uv,depth=project(world,cam)
            pts=np.rint((uv-off)*4).clip(-1000000,1000000).astype("i4")
            pred=np.zeros(mask.shape,"u1")
            for tri in pts[figure.tris[np.all(depth[figure.tris]>1,axis=1)]]:
                cv2.fillConvexPoly(pred,tri,255,shift=4)
            pred=pred.astype("f4")/255
            scores.append(float(2*np.sum(mask*pred)/(np.sum(mask)+np.sum(pred))))
        return np.array(scores)
    bounds=[(-15,15),(-45,15),(-12,12),(.58,.67),(-25,25),(-25,25),(-20,20)]
    results={}
    for name,start,indices in [
        ("nominal",[0,0,0,.6247,0,0,0],[]),
        ("translation",[1,-24,0,.6247,0,0,0],[0,1,2,3,4]),
        ("tilt-only",[0,0,0,.6247,0,15,-2],[3,4,5,6]),
        ("both",[1,-9,0,.6247,0,10,-2],list(range(7)))]:
        p=np.array(start,dtype=float)
        def objective(v):
            full=p.copy();full[indices]=v
            return 1-np.mean(scores(full))
        if indices:
            fit=minimize(objective,p[indices],method="Powell",bounds=[bounds[i] for i in indices],
                         options=dict(xtol=.055,ftol=.00016,maxiter=12))
            p[indices]=fit.x
        dice=scores(p)
        results[name]=dict(xyz=p[:3].tolist(),scale=p[3],yaw=p[4],tilt_deg=p[5:].tolist(),
                           meanDice=dice.mean(),byView=dict(zip([r[0] for r in rows],dice.tolist())))
        write(ART/"model-registration/attitude.json",results)
    print({s:round(r["meanDice"],4) for s,r in results.items()})
if __name__=="__main__":
    run()
