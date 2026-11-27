"""Reproject the reviewed thr4 archive into the owner's captured frame. CPU only."""
import json
import math
from pathlib import Path
import struct
import subprocess
import tempfile

import cv2
import numpy as np

from w1b_maps import CLI, array, chunks
from w1_build import OUTPUT
from w1_game import THR4, THR4_SHA
from w1_maps import digest


def archive_meshes(folder):
    def extract(member):
        dest = folder / Path(member).name
        subprocess.run([CLI, "mpq-extract", THR4, member, dest], check=True, stdout=subprocess.DEVNULL)
        return dest

    definitions = extract("war3map.w3d").read_bytes()
    models = {"L01E": r"Sonne\Models\near_099_100.mdx", "L05A": r"Sonne\Models\water_0000.mdx",
              "L0T9": r"Sonne\W1\w1v16000.mdx"}
    instances = {}
    offset = 0
    while len(instances) < len(models):
        page = json.loads(subprocess.check_output([CLI, "map-data-query", THR4, THR4_SHA, "doodads", str(offset), "128"]))
        for row in page["rows"]:
            key = row.get("rawcode_utf8")
            if key in models:
                if key in instances:
                    raise ValueError(f"ambiguous placement for {key}")
                fields = {f["id"]: f["value"] for f in row["fields"]}
                assert fields["facing"] == 0 and all(fields["scale_"+k] == 1 for k in "xyz")
                xyz = np.array(row["position_world_raw_u32"], dtype="<u4").view("<f4")
                instances[key] = (xyz, row["creation_number"])
        if not page["rows"]:
            raise ValueError("missing witness placement in war3map.doo")
        offset += len(page["rows"])
    meshes, identities = {}, {}
    for key, name in models.items():
        assert name.encode()+b"\0"+key.encode() in definitions
        path = extract(name)
        body, = [v for tag,v in chunks(path.read_bytes()) if tag == b"GEOS"]
        start = 0
        groups = []
        pos, creation = instances[key]
        while start < len(body):
            size, = struct.unpack_from("<I", body, start)
            if size < 4 or start+size > len(body):
                raise ValueError("bad geoset size")
            g = body[start:start+size]
            v, _ = array(g, 4, b"VRTX", "<f4", 3)
            pc, _ = array(g, g.index(b"PCNT"), b"PCNT", "<u4", 1)
            idx, _ = array(g, g.index(b"PVTX"), b"PVTX", "<u2", 1)
            assert pc.tolist() == [[idx.size]] and idx.max() < len(v)
            groups.append((v.astype(float)+pos, idx.reshape(-1,3)))
            start += size
        meshes[key] = groups
        identities[key] = dict(model=name, sha256=digest(path), creation=creation, position=pos.tolist(),
                               groups=[[len(v),i.size] for v,i in groups])
    return meshes, identities


def screen(view_xyz, proj, viewport):
    x, y, w, h = viewport
    clip = view_xyz @ proj[:3] + proj[3]
    return clip[..., :2] / clip[..., 3:4] * [w/2,-h/2] + [x+w/2,y+h/2]


def clip_depth(vertices, depth, keep_above):
    result = []
    for a,b in zip(vertices,np.roll(vertices,-1,axis=0)):
        inside = a[2] >= depth if keep_above else a[2] <= depth
        other = b[2] >= depth if keep_above else b[2] <= depth
        if inside:
            result.append(a)
        if inside != other:
            result.append(a + (b-a)*((depth-a[2])/(b[2]-a[2])))
    return np.asarray(result)


def ledge_mask(mesh, view, proj, viewport, near):
    # Isolate the lens-side geometry. Farther terrain belongs to the background.
    vertices, indices = mesh
    tri = (vertices @ view[:3,:3]+view[3,:3])[indices]
    normals = np.cross(tri[:,1]-tri[:,0], tri[:,2]-tri[:,0])
    front = (normals*tri[:,0]).sum(1) * np.linalg.det(view[:3,:3]) < 0
    depth = tri[:,:,2]
    mask = np.zeros((963,1902),np.uint8)
    contributors = []
    for face in np.flatnonzero(front & (depth.max(1)>=near) & (depth.min(1)<=70)):
        poly = clip_depth(tri[face],near,True)
        if len(poly)>=3:
            poly = clip_depth(poly,70,False)
        if len(poly)<3:
            continue
        xy = screen(poly,proj,viewport)
        if np.any(xy.max(0)<[0,32]) or np.any(xy.min(0)>[1902,754]):
            continue
        contributors.append(int(face))
        cv2.fillConvexPoly(mask,np.rint(xy*256).astype(np.int32),1,shift=8)
    return mask.astype(bool), contributors


def complementary_cells(mesh):
    # Grid diagonals are shared edges. Two triangles on opposite sides fill one cell.
    def cells(group):
        verts, idx = group
        result = {}
        for tri in verts[idx,:2]:
            box = (*tri.min(0), *tri.max(0))
            result.setdefault(box,[]).append(set(map(tuple,tri)))
        return result
    a,b = map(cells,mesh[:2])
    return sum(any(len(t&u)==2 and len(t|u)==4 for t in a[k] for u in b[k]) for k in a.keys()&b.keys())


def stripe_hits(mesh, contributors, view, proj, viewport, near):
    vertices, indices = mesh
    triangles = (vertices @ view[:3,:3] + view[3,:3])[indices]
    left, top, width, height = viewport
    hits = []
    for x, y in ((600,438), (1200,500), (1600,547)):
        ray = [(2*(x-left)/width-1)/proj[0,0], (1-2*(y-top)/height)/proj[1,1], 1]
        intersections = []
        for face in contributors:
            a,b,c = triangles[face]
            system = np.column_stack((ray, a-b, a-c))
            if abs(np.linalg.det(system)) < 1e-10:
                continue
            z,u,v = np.linalg.solve(system, a)
            if z >= near and u >= 0 and v >= 0 and u+v <= 1:
                intersections.append((float(z),face))
        z,face = min(intersections)
        hits.append(dict(pixel=[x,y], face=face, viewDepth=z))
    return hits


def flower_shadow(mesh, lake_z, view, proj, viewport, slope):
    v, idx = mesh
    world = v.copy()
    world[:,1] += slope*(world[:,2]-lake_z)
    world[:,2] = lake_z
    xy = screen(world @ view[:3,:3]+view[3,:3],proj,viewport)
    mask = np.zeros((963,1902),np.uint8)
    for tri in np.rint(xy[idx]*16).astype(np.int32):
        cv2.fillConvexPoly(mask,tri,1,shift=4)
    return mask


def main():
    from rt_stage_e2 import available
    available()
    if digest(THR4) != THR4_SHA:
        raise ValueError("reviewed thr4 map changed")
    out = OUTPUT/"w1d"
    out.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out) as tmp:
        meshes, identities = archive_meshes(Path(tmp))
    camera_path = OUTPUT/"runs/desktop-w1-90592e3f3f03/camera.jsonl"
    camera = next(c for line in camera_path.read_bytes().splitlines() if
                  (c:=json.loads(line)).get("targetX")==-3466 and abs(c["targetY"]-1297.3)<.01
                  and abs(c["targetZ"]-1949.6)<.01)
    view, proj = [np.reshape(camera[k],(4,4)) for k in ("view","projection")]
    vp = camera["viewport"]
    eye = np.linalg.inv(view)[3,:3]
    mask, contributors = ledge_mask(meshes["L01E"][0],view,proj,vp,camera["nearZ"])
    runs = THR4.parent.parent/"runs"
    shots, stats = {}, {}
    for mode, bmp in (("off","t018.bmp"),("on","t020.bmp")):
        folder = runs/f"va-auto-sthr4-laa-r1thr4{mode}1"
        shots[mode] = cv2.imread(str(folder/bmp))
        assert shots[mode].shape == (963,1902,3)
        logfile, = (folder/"logs").rglob("host.log.2")
        row, = [json.loads(line.split(": ",1)[1]) for line in logfile.read_text().splitlines()
                if line.startswith("D3D9 shadow-host:")]
        stats[mode] = {k:row[k] for k in ("runs","mapRenders","replayRejected","castersRefused","refusedRange")}
        stats[mode].update(log=str(logfile),capture=str(folder/bmp),captureSha256=digest(folder/bmp))
    before, after = [shots[k].astype(int) for k in ("off","on")]
    yy,xx = np.ogrid[:963,:1902]
    # Measure both edges only on initially uniform water, away from flowers and HUD.
    lake = (before==[82,74,45]).all(2)
    roi = (((xx>=450)&(xx<740))|((xx>=1190)&(xx<1630))) & (abs(yy-375-.106*xx)<24) & lake
    grey = (after.min(2)>115)&(np.ptp(after,axis=2)<20)
    union = np.sum((mask|grey)&roi)
    iou = float(np.sum(mask&grey&roi)/union)
    edges = []
    for x in (100,400,600,800,1200,1400,1600,1800):
        stripe = abs(yy[:,0]-375-.106*x)<22
        actual = np.flatnonzero(grey[:,x]&stripe)
        predicted = np.flatnonzero(mask[:,x]&stripe)
        edges.append(dict(x=x, rendered=[int(actual.min()),int(actual.max())],
                          projected=[int(predicted.min()),int(predicted.max())]))
    # Same target, radius and yaw; pitch the camera 10 degrees farther down.
    target = np.array([camera[k] for k in ("targetX","targetY","targetZ")])
    angle = math.radians(35)
    f = np.array([0,math.cos(angle),-math.sin(angle)])
    raised_eye = target-260*f
    raised = np.eye(4)
    raised[:3,:3] = np.column_stack(([1,0,0],[0,math.sin(angle),math.cos(angle)],f))
    raised[3,:3] = -raised_eye@raised[:3,:3]
    new_mask,_ = ledge_mask(meshes["L01E"][0],raised,proj,vp,4)

    water = meshes["L05A"][0][0][:,2]
    assert np.ptp(water)<.001
    # Stock noon sun, 55 degree unscaled altitude, length scale 0.9, due south.
    slope = .9/math.tan(math.radians(55))
    footprint = flower_shadow(meshes["L0T9"][0],water[0],view,proj,vp,slope)
    reverse = flower_shadow(meshes["L0T9"][0],water[0],view,proj,vp,-slope)
    dark = lake & ((before-after).min(2)>=4) & (xx>=780)&(xx<1170)&(yy>=320)&(yy<540)
    def supported(shape):
        return int(np.sum(dark & cv2.dilate(shape,np.ones((7,7),np.uint8)).astype(bool)))
    correct, wrong = supported(footprint), supported(reverse)
    common_cells = complementary_cells(meshes["L01E"])
    hits = stripe_hits(meshes["L01E"][0],contributors,view,proj,vp,camera["nearZ"])
    stats.update(cameraSource=str(camera_path), camera=camera, eye=eye.tolist(), map=str(THR4), mapSha256=THR4_SHA,
                 meshes=identities, complementaryGridCells=common_cells,
                 stripe=dict(iou=iou, edgeColumns=edges, nearMeshTriangles=contributors, firstDepth=4, lastDepth=70,
                             nearestHits=hits, raisedEye=raised_eye.tolist(), raisedCameraNearPixels=int(new_mask.sum())),
                 shadow=dict(noonSlope=slope, lakeZ=float(water[0]), darkPixels=int(dark.sum()), within3px=correct,
                             reversedWithin3px=wrong, insideProjectedTriangles=int((dark&(footprint!=0)).sum())))
    overlay = shots["on"].copy()
    for m,color in ((mask,(255,255,0)),(footprint,(0,225,255))):
        contours,_ = cv2.findContours(np.uint8(m),cv2.RETR_EXTERNAL,cv2.CHAIN_APPROX_SIMPLE)
        cv2.drawContours(overlay,contours,-1,color,1)
    sheet = np.vstack([cv2.resize(im[:690],(1070,388)) for im in (shots["off"],shots["on"],overlay)])
    if not cv2.imwrite(str(out/"line-and-shadow.jpg"),sheet):
        raise OSError("could not write overlay")
    (out/"evidence.json").write_text(json.dumps(stats,indent=2),encoding="utf-8")
    errors = [abs(a-b) for e in edges for a,b in zip(e["rendered"],e["projected"])]
    print(f"stripe IoU {iou:.4f}, edge error <= {max(errors)} px; shadow {correct}/{dark.sum()}, reversed {wrong}; {out}")
    if max(errors)>2 or iou<.85 or new_mask.any() or common_cells!=5000 or correct<.95*dark.sum() or wrong>.2*dark.sum():
        raise AssertionError("capture / projection comparison failed")


if __name__ == "__main__":
    main()
