"""Independent figure reference from the mountain author's decoded r2 bone keys.

Used for registration and pose-readback comparison. No game runtime dependencies.
"""
import functools
import json
import math
from pathlib import Path
import re
import cv2
import numpy as np
from scipy.spatial.transform import Rotation
from rt_stage_v_shots import MOUNTAIN

class Figure:
    def __init__(self):
        root=MOUNTAIN/"StageD"
        data=json.loads((root/"work/joints_r2.json").read_text())
        self.nodes={n["id"]:n for n in data["nodes"]}
        self.vertices=np.array(data["v"]).reshape(-1,3)
        self.groups=data["groups"]
        self.indices=np.array(data["vg"])
        mdl=(root/"figure/Medivh_SunGreeting.mdl").read_text()
        face=re.search(r"Faces \d+ \d+ \{\s*Triangles \{\s*\{([^}]*)",mdl)
        self.tris=np.fromstring(face[1],sep=",",dtype=np.int32).reshape(-1,3)
        self.names={int(i):n for n,i in re.findall(r'(?:Bone|Helper) "([^"]+)" \{\s*ObjectId (\d+)',mdl)}
    @functools.lru_cache(maxsize=96)
    def mesh(self,sequence,phase):
        if sequence not in (22,23):
            raise ValueError("reference covers raise and hold")
        begin,end=(340000,351000) if sequence==22 else (352000,356000)
        t=begin+phase
        def track(node,key,default):
            keys=[k for k in node.get(key,[]) if begin<=k[0]<=end]
            if not keys:
                return np.array(default,dtype=float)
            times=[k[0] for k in keys]
            hi=np.searchsorted(times,t)
            if hi==0 or hi>=len(keys):
                return np.array(keys[0 if hi==0 else -1][1])
            lo=hi-1
            v0,v1=np.array(keys[lo][1]),np.array(keys[hi][1])
            f=(t-times[lo])/(times[hi]-times[lo])
            if key=="Rotation":
                # Shortest-arc quaternion interpolation for the authored linear keys.
                start,finish=Rotation.from_quat(v0),Rotation.from_quat(v1)
                return (start*Rotation.from_rotvec((start.inv()*finish).as_rotvec()*f)).as_quat()
            return (1-f)*v0+f*v1
        @functools.lru_cache(None)
        def bone(i):
            node=self.nodes[i];pivot=np.array(node["p"])
            linear=Rotation.from_quat(track(node,"Rotation",[0,0,0,1])).as_matrix()@np.diag(track(node,"Scaling",[1,1,1]))
            mat=np.eye(4);mat[:3,:3]=linear
            mat[:3,3]=pivot+track(node,"Translation",[0,0,0])-linear@pivot
            return bone(node["parent"])@mat if node["parent"] is not None else mat
        matrices=np.array([np.mean([bone(i) for i in group],axis=0) for group in self.groups])[self.indices]
        xyz=np.einsum("vij,vj->vi",matrices[:,:3,:3],self.vertices)+matrices[:,:3,3]
        return xyz

def world_pose(vertices,face,offset=(0,0,0),scale=.6247):
    rot=Rotation.from_euler("z",face,degrees=True)
    return rot.apply(vertices)*scale+np.array([-2194,1152,2002])+np.array(offset)

def project(world,cam):
    eye=np.array(cam["eye"])
    z=np.array(cam["target"])-eye;z=z/np.linalg.norm(z)
    x=np.cross(cam["up"],z);x=x/np.linalg.norm(x)
    y=np.cross(z,x);v=world-eye
    f=963/(2*math.tan(math.radians(cam.get("fovDeg",40))*.5))
    depth=v@z
    with np.errstate(divide="ignore",invalid="ignore"):
        return np.column_stack((951+f*(v@x)/depth,481.5-f*(v@y)/depth)),depth

def silhouette(world,cam,tris,shape=(963,1902),factor=1):
    uv,depth=project(world,cam)
    mask=np.zeros(shape,dtype=np.uint8)
    # Registration views see the complete unit in front of the camera.
    visible=tris[np.all(depth[tris]>1,axis=1)]
    pixels=np.rint(uv*factor).clip(-100000,100000).astype(np.int32)
    for tri in pixels[visible]:
        cv2.fillConvexPoly(mask,tri,1)
    return mask
