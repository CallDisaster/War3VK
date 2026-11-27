"""Offline check of the S3 camera measurements, the 1.27a projection and the film depth budget."""
import json
import math
from pathlib import Path
import struct
import sys

import cv2
import numpy as np
from scipy.optimize import least_squares

from w1_maps import OUTPUT, S3
from w1_game import doodad_candidates

DATA = Path("D:/Video/GurreLieder_Cinema/claude/sonne_maps/s3")
MOUNTAIN = Path("D:/Video/GurreLieder_Cinema/astra_mountain")
GAME = Path("E:/Work/War3_AutoTestSandbox/Game.dll")


def test_candidate_reader():
    # Two models in a shared terrain cell. Row B also occupies a visible cell.
    game, owner, terrain = 0x10000000, 0x1000, 0x2000
    rows = bytearray(2 * 0x188)
    for index, code in enumerate(("L04Y","L050")):
        struct.pack_into("4s", rows, index*0x188+4, code.encode("ascii"))
    words = {game+0xbee15c:owner, owner:game+0xa59c7c, owner+0x10:2, owner+0x14:0x3000,
             owner+0x40:1, owner+0x44:0x4000, owner+0x9c:0, owner+0xa4:9, owner+0x94:terrain,
               terrain+0x104:0x7000, terrain+0xb4:9, terrain+0xb8:4, terrain+0x940:1}
    # Native terrain width and doodad directory width have separate strides.
    sectors = bytearray(3*0x94)
    sectors[0x94+0x4e] = 1
    blocks = {0x3000:rows, 0x4000:struct.pack("<I",1), owner+0x54:struct.pack("<8I",0x6000,0,2,1,0,0,0,1),
              0x6000:struct.pack("<8I",2,2,0x8000,0,1,1,0x9000,0), 0x7000:sectors,
              terrain+0x838:bytes(256), 0x8000:struct.pack("<2I",0,1), 0x9000:struct.pack("<I",1)}
    class Reader:
        u32 = staticmethod(words.get)
        @staticmethod
        def read(ptr, size):
            value = blocks.get(ptr)
            return value if value is not None and len(value)==size else None
    census = doodad_candidates(Reader(),game)
    a,b = census["matches"]
    assert census["region"]["sectorGrid"] == [3,1] and census["gridStatus"] == "ok"
    assert census["typeCounts"] == {"L04Y":1,"L050":1}
    assert census["firstTypes"][0]["littleEndian"] == "0x5934304c"
    assert census["firstTypes"][0]["bigEndian"] == "0x4c303459"
    assert (a["type"],a["inList"],a["scannedCells"],a["scannedTerrainVisibleCells"]) == ("L04Y",False,1,0)
    assert (b["type"],b["inList"],b["scannedCells"],b["scannedTerrainVisibleCells"]) == ("L050",True,2,1)
    rows[4:8] = b"Y40L"
    assert "L04Y" not in doodad_candidates(Reader(),game)["typeCounts"]
    blocks.pop(terrain+0x838)
    partial = doodad_candidates(Reader(),game)
    assert partial["typeCounts"]["Y40L"] == 1 and partial["gridStatus"] == "unreadable region"
    words[owner] = 0
    assert not doodad_candidates(Reader(),game)["ready"]


def projection(fov, aspect):
    vertical = np.radians(fov) / np.hypot(1., aspect)
    return np.degrees(2*np.arctan(aspect*np.tan(vertical/2)))


def world_quantum(near, far, z):
    a, b = far/(far-near), far*near/(far-near)
    d = np.float32(a-b/z)
    prev = float(np.nextafter(d, np.float32(0)))
    return b/(a-float(d)) - b/(a-prev)


def ring_bounds(aspect):
    """Model the actual slot-82 box and plane gates, given the authored MODL bounds."""
    import mdx_ext
    full = MOUNTAIN / "StageF2/full"
    instances = json.loads((full/"placements.json").read_text(encoding="utf-8-sig"))["instances"]
    poses = json.loads((S3/"scene_line.views.json").read_text())
    out = {}
    for name in ("far_04", "far_06"):
        extent = mdx_ext.read(full / "Sonne/Models" / (name+".mdx"))["modl"]
        placement = next(p for p in instances if p["type"] == name)
        assert placement["scale"] == [1,1,1] and placement["facing"] == 0
        pos = np.array([placement[k] for k in ("x","y","z")])
        low, high = np.array(extent["min"]), np.array(extent["max"])
        widths = high-low
        scale = np.array([max(widths[:2])/widths[0],max(widths[:2])/widths[1],1])
        low, high = pos+low*scale, pos+high*scale
        corners = np.array([[x,y,z] for x in (low[0],high[0]) for y in (low[1],high[1]) for z in (low[2],high[2])])
        tests = {}
        for pose in poses:
            yaw,pitch = np.radians([pose["yaw"],pose["pitch"]])
            direction = np.array([np.cos(yaw)*np.cos(pitch),np.sin(yaw)*np.cos(pitch),np.sin(pitch)])
            right = np.array([np.sin(yaw),-np.cos(yaw),0])
            points = corners-pose["eye"]
            z, x, y = points@direction, points@right, points@np.cross(right,direction)
            h = np.tan(np.radians(projection(pose["w3"]["fov"],aspect))/2)
            v = h/aspect
            tests[pose["frame"]] = all(p.max() >= 0 for p in
                (z-100,300000-z,z*h+x,z*h-x,z*v+y,z*v-y))
        out[name] = dict(origin=pos.tolist(),worldMin=low.tolist(),worldMax=high.tolist(),
                         boxPassUsingAuthoredExtents=tests)
    return out


def covered(models, eye, yaw, pitch, horizontal, principal_y):
    y, p = np.radians([yaw, pitch])
    forward = np.array([np.cos(y)*np.cos(p), np.sin(y)*np.cos(p), np.sin(p)])
    right = np.array([np.sin(y), -np.cos(y), 0.])
    up = np.cross(right, forward)
    tx = math.tan(math.radians(horizontal)/2)
    # Rasterise at quarter size. ROI avoids the game's UI. This is a
    # conservative inner mask: triangles intersecting the near plane are omitted.
    image = np.zeros((241,476), np.uint8)
    for _, vertices, indices in models:
        rel = vertices - eye
        z = rel @ forward
        visible = (z[indices] >= 100).all(axis=1) & (z[indices] <= 300000).all(axis=1)
        if not visible.any():
            continue
        px = 951 + (951/tx)*(rel @ right)/np.maximum(1,z)
        py = principal_y - (481.5/(.75*tx))*(rel @ up)/np.maximum(1,z)
        triangles = np.stack((px, py),axis=-1)[indices[visible]] / 4
        on = ~(np.all(triangles[:,:,0]<0,axis=1) | np.all(triangles[:,:,0]>476,axis=1) |
               np.all(triangles[:,:,1]<0,axis=1) | np.all(triangles[:,:,1]>241,axis=1))
        for tri in np.rint(triangles[on]).astype(np.int32):
            cv2.fillConvexPoly(image,tri,1)
    return float(image[12:172,315:462].mean())


def main():
    test_candidate_reader()
    # Camera field table and coefficients read without loading the game.
    data = GAME.read_bytes()
    pe, = struct.unpack_from("<I",data,60)
    count, stamp = struct.unpack_from("<HI",data,pe+6)
    sec = pe+24+struct.unpack_from("<H",data,pe+20)[0]
    ranges = [struct.unpack_from("<4I",data,sec+40*i+8) for i in range(count)]
    def floats(va, n):
        rva = va-0x6f000000
        _, r, _, off = next(x for x in ranges if x[1]<=rva<x[1]+x[2])
        return struct.unpack_from(f"<{n}f",data,off+rva-r)
    assert stamp == 0x56bd0e1c and floats(0x6f950d88,2)==(.5,1.)
    assert floats(0x6fa538b0,4)==(100,10000,100,10000) and floats(0x6fa538c8,2)==(0,100)
    field = np.array([40,51.774,71.422,74.342,85.29])
    measured = np.array([34.2,43.6,58.7,60.7,68.4])
    aspect = float(least_squares(lambda a:projection(field,a)-measured,[1.75]).x[0])
    prediction = projection(field,aspect)
    assert np.max(abs(prediction-measured)) < .11
    result = {"source":"S3 receipts and sandbox PE (offline)", "timestamp":hex(stamp),
              "nativeViewportAspectFit":aspect,
              "projection":[dict(field=f,observed=o,predicted=p) for f,o,p in zip(field,measured,prediction)],
              "principalFromS3":json.loads((DATA/"fit/pano_fit.json").read_text()),
              "depthQuantumD32Forward":{n:{z:world_quantum(n,300000,z) for z in (500,5000,70000,135000,200000)}
                                        for n in (4,10,25)}}
    for file in ["line","depth_m","near_ledge"]:
        raw=json.loads((DATA/f"depth/{file}.json").read_text())
        result[file]={k:v["far_06"] for k,v in raw["per"].items() if k.endswith(":models") and "far_06" in v}
    sys.path.insert(0,str(S3))
    result["slot82Model"] = ring_bounds(aspect)
    import silhouette_geo as sg
    meshes = sg.placement_meshes(str(MOUNTAIN/"StageF2/full/placements.json"))
    xyz, grid = sg.w3e_mesh(DATA.parent/"r2/x_f2b/war3map.w3e")
    # Heights here come from the archived S3 set, not the G undercut.
    x,y=-2194.,1152.
    cols=len(np.unique(xyz[:,0]))
    heights=xyz[:,2].reshape(-1,cols)
    u,v=(np.array([x,y])-xyz[0,:2])/128
    ix,iy=int(u),int(v)
    u,v=u-ix,v-iy
    baseZ=(heights[iy,ix]*(1-u)+heights[iy,ix+1]*u)*(1-v)+(heights[iy+1,ix]*(1-u)+heights[iy+1,ix+1]*u)*v
    meshes.append(("w3e",xyz,grid))
    result["highZ"]=[]
    for zoff,pitch,capture in [(200,-5,"t018.jpg"),(3000,-15,"t026.jpg")]:
        p=math.radians(pitch)
        eye=np.array([x,y+500*math.cos(p),baseZ+zoff-500*math.sin(p)])
        image=cv2.imread(str(DATA/"runs/va-auto-s3e-laa-r1s3e_lim"/capture))
        roi=image[48:690,1260:1850]
        result["highZ"].append({"zoffset":zoff,"pitch":pitch,"assumedEye":list(eye),"source":capture,
            "observedRightRoiNonblack":float((roi.max(axis=2)>8).mean()),
            "predictedRightRoiCoverage":covered(meshes,eye,270,pitch,projection(70,aspect),392.5)})
    receipt=OUTPUT/"camera-audit.json"
    receipt.write_text(json.dumps(result,indent=2),encoding="utf-8")
    print(receipt)


if __name__=="__main__":
    from rt_stage_e2 import available
    available()
    main()
