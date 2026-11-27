"""Fixture-only, metre-scale stand-in with two raised arms, in Z-up War3 units."""
import json
from pathlib import Path

import numpy as np


def add_figure(folder, config):
    source = Path(config["scene"])
    scene = json.loads(source.read_text(encoding="utf-8"))
    for asset in scene["assets"]:
        asset["path"] = str((source.parent / asset["path"]).resolve())
    original = next(v for v in scene["instances"] if v["asset"] == "gothic_statue")
    origin = original["pos"]
    scene["instances"].remove(original)
    positions, normals, indices = [], [], []

    def limb(start, end, r0, r1, flatten=1.0):
        start, end = np.array(start), np.array(end)
        axis = end - start
        axis = axis / np.linalg.norm(axis)
        u = np.cross(axis, [0, 1, 0])
        u /= np.linalg.norm(u)
        v = np.cross(axis, u)
        base = len(positions)
        sides = 12
        for point, radius in ((start, r0), (end, r1)):
            for i in range(sides):
                angle = 2 * np.pi * i / sides
                normal = u*np.cos(angle) + v*np.sin(angle)
                offset = u*np.cos(angle)*flatten + v*np.sin(angle)
                positions.append(point + radius*offset)
                normals.append(normal)
        for i in range(sides):
            j = (i+1) % sides
            indices.extend(base+k for k in (i, j, i+sides, j, j+sides, i+sides))
        for i in range(1, sides-1):
            indices.extend(base+k for k in (0, i+1, i, sides, sides+i, sides+i+1))

    # 91 world units from soles to fingertips. The two openings between the
    # forearms and head let the shadow control distinguish individual shafts.
    for side in (-1,1):
        limb((0,side*5,0), (0,side*4,34), 2.4,4.3)
        limb((0,side*8,56), (0,side*19,72), 4.2,3.0)
        limb((0,side*19,72), (1,side*27,85), 3.0,1.8)
        limb((1,side*27,85), (2,side*31,89), 2.0,.8)
    limb((0,0,30), (0,0,44), 6.5,7.5,.75)
    limb((0,0,42), (0,0,57), 7.,10.,.62)
    limb((0,0,56), (0,0,63), 3.,2.6)
    limb((0,0,61), (0,0,66), 3.4,5.)
    limb((0,0,66), (0,0,71), 5.,4.5)
    limb((0,0,71), (0,0,73), 4.5,2.1)
    p = np.array(positions, dtype="<f4")
    n = np.array(normals, dtype="<f4")
    idx = np.array(indices, dtype="<u4")
    sizes = [p.nbytes, n.nbytes, idx.nbytes]
    (folder/"figure.bin").write_bytes(p.tobytes()+n.tobytes()+idx.tobytes())
    model = {
        "asset":{"version":"2.0"}, "scene":0, "scenes":[{"nodes":[0]}], "nodes":[{"mesh":0}],
        "buffers":[{"uri":"figure.bin","byteLength":sum(sizes)}],
        "bufferViews":[dict(buffer=0,byteOffset=sum(sizes[:i]),byteLength=size)
                       for i,size in enumerate(sizes)],
        "accessors":[dict(bufferView=0,componentType=5126,count=len(p),type="VEC3",
                          min=p.min(axis=0).tolist(),max=p.max(axis=0).tolist()),
                     dict(bufferView=1,componentType=5126,count=len(n),type="VEC3"),
                     dict(bufferView=2,componentType=5125,count=len(idx),type="SCALAR")],
        "materials":[{"pbrMetallicRoughness":{"baseColorFactor":[.09,.075,.065,1],
                      "metallicFactor":0,"roughnessFactor":.95}}],
        "meshes":[{"primitives":[dict(attributes={"POSITION":0,"NORMAL":1},indices=2,material=0)]}],
    }
    (folder/"figure.gltf").write_text(json.dumps(model),encoding="utf-8")
    scene["assets"].append(dict(id="summit_figure",path="figure.gltf",upAxis="Z",castShadow=True))
    scene["instances"].append(dict(asset="summit_figure",pos=origin,scale=[1,1,1],rotDeg=[0,0,0]))
    (folder/"stand-in-scene.json").write_text(json.dumps(scene),encoding="utf-8")
    config["scene"]=str((folder/"stand-in-scene.json").resolve())
