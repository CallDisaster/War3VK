"""Bake world-direction radiance using the frozen Sonne film fixture (no game)."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import sys
from tempfile import TemporaryDirectory

sys.dont_write_bytecode = True
import cv2
import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
WORK = Path("D:/Video/GurreLieder_Cinema/astra_sky/work/g2_bake")
OUT = WORK.parents[1] / "sky1"
FILM = Path("E:/Work/War3MapDev/GurreLieder_Showcase/film")
HOST = ROOT / "AutoTest/artifacts/rt_stage_x2/host-x2/warvk-d3d9-host-dev.exe"
HOST_SHA = "596fa78aa62ec079f4896e38003554cb25fe54f16f0ee0ed76b963b33be7eed5"
STATES = {1600: ("SonneDawnM11", -11.5), 2460: ("SonneDawnM02", -2.0), 7440: ("SonneDawnP01", 1.3)}
FACES = ((1,0,0), (0,1,0), (-1,0,0), (0,-1,0), (0,0,1), (0,0,-1))
FOV = 100.


def load(p):
    return json.loads(Path(p).read_text(encoding="utf-8-sig"))


def write(p, data):
    p.write_text(json.dumps(data, indent=2, ensure_ascii=False) + "\n", encoding="utf8")


def basis(forward, up=(0,0,1)):
    f = np.asarray(forward, float)
    f /= np.linalg.norm(f)
    right = np.cross(f, up)
    right /= np.linalg.norm(right)
    return np.array([right, np.cross(right, f), f])


def face_basis(n):
    return basis(FACES[n], (0,1,0) if n >= 4 else (0,0,1))


def atlas_angles(u,v):
    # Allocate more samples to sunrise and the thin cloud band. This projection
    # is used by the actual mesh too; U still wraps at the western meridian.
    linear=(u-.5)*2*np.pi
    scale=np.deg2rad(12)
    return linear-.5*np.sin(linear), scale*np.sinh((1-2*v)*np.arcsinh(np.pi/(2*scale)))


def capture(frame, mode):
    sys.path.insert(0, str(FILM))
    sys.path.insert(0, str(ROOT / "AutoTest"))
    os.environ.update(GURRE_STARS="catalog")
    import gl
    import shots
    from rt_stage_e2 import LOCK, available, lease
    from rt_stage_d2 import fixture
    available()
    if hashlib.sha256(HOST.read_bytes()).hexdigest()!=HOST_SHA:
        raise ValueError("frozen G2 fixture identity mismatch")
    # The final G2 review restored the G exposure recipe after its first pass.
    # Disable the later film track only in this offline Python process.
    shots.EXPOSURE_TRACK = None
    take = [t for t in shots.TAKES if t[1] <= frame/24 <= t[2]][-1]
    state = shots.frame_state(gl.LookBank(), take, frame)
    folder = WORK / str(frame)
    folder.mkdir(parents=True, exist_ok=True)
    write(folder / "empty.json", {"assets": [], "instances": []})
    state["atmosphere"].update(model="spectral", worldToKmScale=.000025, baseAltitudeKm=3.5325,
                               seaLevelZ=0, exposureMode="illuminance")
    state["atmosphere"].pop("nightEV100", None)
    state["clouds"].update(baseZ=-3940, topZ=-1540, coverage=.84, valleyCenterXY=[-3050,1500],
                           valleyRadius=0, summitClearRadius=0, terrainSoftFadeDist=190, noiseScale=.00008)
    state["camera"]["farZ"] = 240000
    write(folder / "film.json", state)

    def face_render(job, extent, warmup):
        available()
        job.mkdir(exist_ok=True)
        # Verify previous inputs before reusing a finished receipt.
        with TemporaryDirectory(dir=folder) as draft:
            config=gl.write_chunk(Path(draft),0,[state],frame,24,str(folder/"empty.json"),"draft",warmup=warmup)
            files={p.name:p.read_bytes() for p in (config,Path(draft)/"timeline_000.json")}
        done=job/"input.sha256"
        stamp=hashlib.sha256(b"".join(files.values())+bytes.fromhex(HOST_SHA)+str(extent).encode()).hexdigest()
        if (job/"capture").exists():
            if (not all((job/k).is_file() and (job/k).read_bytes()==v for k,v in files.items()) or
                    not gl.chunk_complete(job/"capture",1) or
                    Image.open(job/"capture/frame_000001.png").size!=extent):
                raise RuntimeError(f"Existing capture has different or incomplete inputs: {job}")
            if not done.is_file() or done.read_text()!=stamp:
                raise ValueError(f"Capture receipt mismatch: {job}")
        else:
            for key,value in files.items():
                (job/key).write_bytes(value)
            fixture(LOCK,job,job/"config_000.json",host=HOST,lit=False,measured=False,extent=extent,
                    lease=lambda _:lease("game"),timeout=165)
            if not gl.chunk_complete(job/"capture",1):
                raise RuntimeError(f"Incomplete capture {job}")
        done.write_text(stamp)

    if mode=="control":
        face_render(folder/"control",(1268,642),8)
        return
    state["sun"]["elevationDeg"] = STATES[frame][1]
    # Screen-space framing cannot be attached to a direction on a sphere.
    state["grade"]["letterboxAspect"]=0
    if mode=="detail":
        face_render(folder/"detail-grade",(1268,642),8)
        return
    state["grade"]["vignette"]=0
    eye = np.array(state["camera"]["eye"])
    for n in range(6):
        job = folder / f"face{n}"
        available()
        _, up, forward = face_basis(n)
        state["camera"].update(target=(eye + forward*4000).tolist(), up=up.tolist(),
                               rollDeg=0., fovDeg=FOV, legacyMirror=False)
        face_render(job,(640,640),2)
        print(frame, n, flush=True)


def texture(frame):
    from rt_stage_e2 import available
    available()
    w, h = 1024, 512
    # Four subpixel directions per output texel. UV v=0 is zenith.
    y, x = np.indices((h*2,w*2))
    az,el = atlas_angles((x+.5)/(2*w),(y+.5)/(2*h))
    xyz = np.stack((np.cos(el)*np.cos(az),np.cos(el)*np.sin(az),np.sin(el)), axis=2)
    accum = np.zeros_like(xyz)
    summed = np.zeros(x.shape)
    folder = WORK / str(frame)
    for n in range(6):
        face = np.asarray(Image.open(folder/f"face{n}/capture/frame_000001.png").convert("RGB"))/255.
        face = np.where(face <= .04045, face/12.92, ((face+.055)/1.055)**2.4)
        rays = xyz @ face_basis(n).T
        uv = rays[:,:,:2] / (np.maximum(rays[:,:,2:],.01)*np.tan(np.deg2rad(FOV/2)))
        weight = np.clip((.99-np.max(abs(uv),axis=2))/.13,0,1)
        weight *= rays[:,:,2]>0
        weight = weight**2*(3-2*weight)
        size = face.shape[0]
        mapped = cv2.remap(face, ((uv[:,:,0]+1)*size/2-.5).astype("f"),
                           ((1-uv[:,:,1])*size/2-.5).astype("f"), cv2.INTER_LINEAR,
                           borderMode=cv2.BORDER_REPLICATE)
        accum += weight[:,:,None]*mapped
        summed += weight
    if summed.min() <= 0:
        raise ValueError("cubemap coverage gap")
    sphere=accum/summed[:,:,None]
    # The stock film integrates screen-space bloom and cloud shafts with the
    # shot's focal length. Prefer its original angular sampling where available.
    # This is a new geometry-free host render, independent of the review plate.
    camera=load(folder/"film.json")["camera"]
    right,up,forward=basis(np.array(camera["target"])-camera["eye"],camera["up"])
    assert camera["rollDeg"]==0
    detail=np.asarray(Image.open(folder/"detail-grade/capture/frame_000001.png").convert("RGB"))/255.
    detail=np.where(detail<=.04045,detail/12.92,((detail+.055)/1.055)**2.4)
    dh,dw=detail.shape[:2]
    z=xyz@forward
    t=np.maximum(z,.001)*np.tan(np.deg2rad(camera["fovDeg"]/2))
    nx,ny=(xyz@right)/t*dh/dw,(xyz@up)/t
    patch=cv2.remap(detail,((1+nx)*dw/2-.5).astype("f"),((1-ny)*dh/2-.5).astype("f"),
                    cv2.INTER_LINEAR,borderMode=cv2.BORDER_REPLICATE)
    # Inside the film frustum keep the pinhole result to its last texel.
    # Outside it, extend only the edge's colour correction over the wide view;
    # clamping the image itself would extrude clouds into streaks.
    extent=np.maximum(abs(nx),abs(ny))
    collar=(extent>=1)&(extent<1.18)&(z>0)
    half=np.tan(np.deg2rad(camera["fovDeg"]/2))
    edge=(forward+np.outer(nx[collar].clip(-1,1)*half*dw/dh,right)
          +np.outer(ny[collar].clip(-1,1)*half,up))
    el_edge=np.arctan2(edge[:,2],np.hypot(edge[:,0],edge[:,1]))
    az_edge=np.arctan2(edge[:,1],edge[:,0])
    columns=np.interp(az_edge,az[0],np.arange(2*w))
    rows=np.interp(el_edge,el[::-1,0],np.arange(2*h)[::-1])
    # cv::remap has a 32767-element side limit; sample a 1-D list in NumPy.
    x0,y0=columns.astype(int),rows.astype(int)
    fx,fy=(columns-x0)[:,None],(rows-y0)[:,None]
    x1,y1=(x0+1)%(2*w),np.minimum(y0+1,2*h-1)
    base=(1-fy)*((1-fx)*sphere[y0,x0]+fx*sphere[y0,x1])+fy*((1-fx)*sphere[y1,x0]+fx*sphere[y1,x1])
    patch[collar]=np.clip(sphere[collar]+patch[collar]-base,0,1)
    weight=np.clip((1.18-extent)/.18,0,1)*(z>0)
    weight=(weight**2*(3-2*weight))[:,:,None]
    rgb=(sphere*(1-weight)+patch*weight).reshape(h,2,w,2,3).mean(axis=(1,3))
    srgb = np.where(rgb<=.0031308,12.92*rgb,1.055*rgb**(1/2.4)-.055)
    # Replace the compact solar footprint with adjacent sky along the same altitude.
    sun = load(folder/"face0/config_000.json")["sun"]
    a, e = np.deg2rad([sun["azimuthDeg"],sun["elevationDeg"]])
    lon,lat = atlas_angles((np.arange(w)+.5)/w,(np.arange(h)+.5)/h)
    da = (lon-a+np.pi) % (2*np.pi)-np.pi
    dist = np.arccos(np.clip(np.sin(lat[:,None])*np.sin(e)+np.cos(lat[:,None])*np.cos(e)*np.cos(da),-1,1))
    limit = np.deg2rad(sun["angularRadiusDeg"]+0.65)
    # Do not erase stars around the geometrically invisible night sun.
    if e > np.deg2rad(-3):
        left = np.argmin(abs(da+limit*1.3))
        right = np.argmin(abs(da-limit*1.3))
        t = np.clip((da-da[left])/(da[right]-da[left]),0,1)[None,:,None]
        bg = srgb[:,left:left+1]*(1-t)+srgb[:,right:right+1]*t
        blend = np.clip((limit-dist)/np.deg2rad(.32),0,1)[:,:,None]
        srgb = srgb*(1-blend)+bg*blend
    noise = np.random.default_rng(frame).uniform(-.5,.5,(h,w,1))
    pixels = np.clip(np.floor(srgb*255+noise+.5),0,255).astype("uint8")
    dest = OUT/"Sonne/Sky"
    dest.mkdir(parents=True,exist_ok=True)
    Image.fromarray(pixels).save(dest/(STATES[frame][0]+".tga"),orientation=-1)


if __name__ == "__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("operation", choices=("capture","control","detail","texture"))
    parser.add_argument("frames", nargs="*",type=int)
    args=parser.parse_args()
    for f in args.frames or STATES:
        if args.operation=="texture":
            texture(f)
        else:
            capture(f, args.operation)
