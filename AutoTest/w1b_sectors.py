"""Replay the W1b sector tests on authored W3E/MDX and camera data. No process access."""
from collections import Counter
import itertools
import json
import struct
import sys

import numpy as np

from w1_camera_audit import MOUNTAIN
from w1_game import sector_gate
from w1_maps import OUTPUT, S3
from w1b_maps import R2

sys.path.insert(0,str(S3))
from silhouette_geo import w3e_mesh


def terrain_sectors():
    points, _ = w3e_mesh(R2/"x_g2u/war3map.w3e")
    xs, ys = np.unique(points[:,0]), np.unique(points[:,1])
    z = points[:,2].reshape(len(ys),len(xs))
    sectors = {}
    # The W3E reader at 7334CE drops the terminal vertex on both axes
    # when populating CTerrain's tile counts at +B4 and +B8.
    for j in range(0,len(ys)-1,4):
        for i in range(0,len(xs)-1,4):
            heights = z[j:j+5,i:i+5]
            sectors[i//4,j//4] = (xs[i],ys[j],heights.min(),heights.max())
    return sectors,np.array([xs[0],ys[0]]),float(z.min())


def registered_cells(name, origin, dims):
    full = MOUNTAIN/"StageF2/full"
    placements = json.loads((full/"placements.json").read_text(encoding="utf-8-sig"))
    obj, = [p for p in placements["instances"] if p["type"] == name]
    assert obj["scale"] == [1,1,1] and obj["facing"] == 0
    model = (full/f"Sonne/Models/{name}.mdx").read_bytes()
    pos = np.array([obj["x"],obj["y"]])
    # MDX MODL payload starts with an 80-byte name and a 260-byte animation path.
    _, *extent = struct.unpack_from("<7f",model,model.index(b"MODL")+8+340)
    low, high = np.array(extent[:2]),np.array(extent[3:5])
    scale = max(high-low)/(high-low)
    a,b = np.clip(np.trunc((pos+scale*np.array([low,high])-origin)/512),0,dims-1).astype(int)
    return list(itertools.product(range(a[0],b[0]+1),range(a[1],b[1]+1)))


def region(pose,near,height,aspect):
    y,p = np.radians([pose["yaw"],pose["pitch"]])
    f = np.array([np.cos(p)*np.cos(y),np.cos(p)*np.sin(y),np.sin(p)])
    right = np.array([np.sin(y),-np.cos(y),0])
    up = np.cross(right,f)
    tv = np.tan(np.radians(pose["w3"]["fov"])/(2*np.hypot(1,aspect)))
    th = tv*aspect
    eye = np.array(pose["eye"])
    far = 300000
    normals = [right-th*f,-right-th*f,up-tv*f,-up-tv*f,-f,f]
    ds = [-n@eye for n in normals]
    ds[-2] += near
    ds[-1] -= far
    corners = []
    for s,t in itertools.product((-1,1),repeat=2):
        ray = f+right*(s*th)+up*(t*tv)
        a,b = eye+near*ray,eye+far*ray
        if height is not None and b[2] < height <= a[2] and b[2]-a[2] <= -1:
            b = a+(b-a)*((height-a[2])/(b[2]-a[2]))
        corners.extend((a,b))
    pad = np.array([256,256,0])
    return dict(bounds=[*(np.min(corners,axis=0)-pad),*(np.max(corners,axis=0)+pad)],
                planes=[[*n,d] for n,d in zip(normals,ds)])


def main():
    cells, origin, ground_min = terrain_sectors()
    dims = np.array(list(cells)).max(axis=0)+1
    aspect = json.loads((OUTPUT/"camera-audit.json").read_text())["nativeViewportAspectFit"]
    members = {name:registered_cells(name,origin,dims) for name in ("far_01","far_02","far_04","far_06")}
    rows = []
    for scene,labels,near in (("scene_g2n4",{2460,7440},4),("scene_line",{"Yp25","Ym25"},100)):
        for pose in json.loads((S3/(scene+".views.json")).read_text(encoding="utf-8")):
            if pose["frame"] not in labels:
                continue
            for height in (None,ground_min,0.,1900.):
                frustum = region(pose,near,height,aspect)
                counts = {name:dict(Counter(sector_gate(cells[c],frustum) for c in positions)) for name,positions in members.items()}
                rows.append(dict(scene=scene,frame=pose["frame"],height=height,sectorCounts=counts))
    out = OUTPUT/"w1b-sector-model.json"
    out.write_text(json.dumps(dict(terrain="W3E vertex heights only; native sector z and cached rect may differ",
                                   origin=origin.tolist(),dimensions=dims.tolist(),rows=rows),indent=2),encoding="utf-8")
    for r in rows:
        print(r["frame"],r["height"],{k:v.get("pass",0) for k,v in r["sectorCounts"].items()})
    print(out)


if __name__ == "__main__":
    main()
