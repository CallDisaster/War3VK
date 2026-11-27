"""Offline readback, textured triangle rasterization and common-ray film comparison."""
import hashlib
from pathlib import Path
import json
import math
import struct

import cv2
import numpy as np
from PIL import Image, ImageDraw
from sky1_bake import OUT, WORK, HOST, STATES, basis, load, write
from sky1_model import decode, require

S3 = Path("D:/tmp/AppData/Administrator/Local/Temp/claude/a66d1abe2490ff62/"
          "7f8b45fd-f5f4-4c42-ab52-fb3f2e6fe281/scratchpad/sonne/s3")
TRACE = Path("D:/Video/GurreLieder_Cinema/astra_w1/runs/desktop-w1-cffc729dd0c4/camera.jsonl")
FILM_PNG = Path("D:/Video/GurreLieder_Cinema/astra_mountain/StageG2/review/host")
PRE = OUT/"previews"


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def stock_reference():
    folder=WORK.parent/"stock"
    mdx=folder/"LordaeronSummerSky.mdx"
    blp=folder/"LordaeronSummerSky.blp"
    data=mdx.read_bytes()
    require(data[:4]==b"MDLX","stock model signature")
    i=4
    blocks={}
    while i<len(data):
        tip,n=struct.unpack_from("<4sI",data,i)
        require(n<=len(data)-i-8,"stock chunk outside file")
        blocks[tip.decode("ascii")]=data[i+8:i+8+n]
        i+=8+n
    geo=blocks["GEOS"]
    n=struct.unpack_from("<I",geo,8)[0]
    pos=np.frombuffer(geo,"<f4",3*n,12).reshape(n,3)
    mat=struct.unpack_from("<5Iif",blocks["MTLS"],20)
    require(mat[:3]==(28,0,240) and len(blocks["GEOS"])==struct.unpack_from("<I",geo)[0],"stock profile")
    raw=blp.read_bytes()
    mip=struct.unpack_from("<16I",raw,92)
    return {"sourceArchive":"sandbox/war3.mpq","mdxBytes":len(data),"mdxSHA256":digest(mdx),
            "chunks":{t:len(b) for t,b in blocks.items()},"vertices":n,
            "indices":struct.unpack_from("<I",geo,geo.index(b"PVTX")+4)[0],
            "bounds":[pos.min(axis=0).tolist(),pos.max(axis=0).tolist()],
            "materialPriorityFlags":struct.unpack_from("<iI",blocks["MTLS"],4),
            "layerCount":struct.unpack_from("<I",blocks["MTLS"],16)[0],
            "layerFields_size_filter_flags_texture_textureAnim_coord_alpha":mat,
            "sourceTexture":blocks["TEXS"][4:264].split(b"\0")[0].decode("ascii"),
            "blpBytes":len(raw),"blpSHA256":digest(blp),"blpHeader":struct.unpack_from("<6I",raw,4),
            "mipBytes":[s for s in mip if s],"decodedRGB":[*Image.open(blp).size,3],
            "directionalLight":blocks["LITE"][8:88].split(b"\0")[0].decode("ascii"),
            "animatedLightColorKeys":{t:struct.unpack_from("<I",blocks["LITE"],blocks["LITE"].index(t.encode())+4)[0]
                                      for t in ("KLAC","KLBC")}}


def war3_camera(frame):
    shot = next(s for s in load(S3/"scene_g2n4.views.json") if s["frame"]==frame)
    rows = [json.loads(line) for line in TRACE.read_text().splitlines()]
    w = shot["w3"]
    for row in reversed(rows):
        if row["type"]!="cameraState":
            continue
        target = [row[k] for k in ("targetX","targetY","targetZ")]
        if (max(abs(row[k]-w[n]) for k,n in (("rotation","rot"),("angleOfAttack","aoa"),
                ("fieldOfView","fov"),("targetDistance","dist")))<.02
                and np.linalg.norm(np.array(target)-shot["target"])<.3):
            return {k:row[k] for k in ("view","projection","viewport","width","height",
                                        "rotation","angleOfAttack","fieldOfView","nearZ","farZ")}
    raise ValueError(f"No settled War3 camera for frame {frame}")


def raster(points,triangles,texcoords,texture,cam):
    view=np.array(cam["view"]).reshape(4,4)
    proj=np.array(cam["projection"]).reshape(4,4)
    eye=np.linalg.inv(view)[3,:3]
    clip=np.c_[points+eye,np.ones(len(points))]@view@proj
    vx,vy,w,h=cam["viewport"]
    # The eye-centred sphere covers the entire measured viewport. Its silhouette
    # in all three cameras is well clear of the near and far clipping planes.
    require(np.linalg.norm(points,axis=1).max()<cam["farZ"],"dome exceeds survey far plane")
    screen=(clip[:,:2]/np.where(abs(clip[:,3:])>1e-9,clip[:,3:],1e-9))*[w/2,-h/2]+[vx+w/2,vy+h/2]
    uv=np.full((cam["height"],cam["width"],2),np.nan,dtype="f")
    for ids in triangles:
        if np.any(clip[ids,3]<=cam["nearZ"]):
            continue
        q=screen[ids]
        x0,y0=np.maximum(np.ceil(q.min(axis=0)-.5).astype(int),[vx,vy])
        x1,y1=np.minimum(np.floor(q.max(axis=0)-.5).astype(int),[vx+w-1,vy+h-1])
        if x1<x0 or y1<y0:
            continue
        a,b,c=q
        den=(b[1]-c[1])*(a[0]-c[0])+(c[0]-b[0])*(a[1]-c[1])
        if abs(den)<1e-9:
            continue
        y,x=np.ogrid[y0:y1+1,x0:x1+1]
        dx=x+.5-c[0]
        dy=y+.5-c[1]
        l0=((b[1]-c[1])*dx+(c[0]-b[0])*dy)/den
        l1=((c[1]-a[1])*dx+(a[0]-c[0])*dy)/den
        weights=np.stack([l0,l1,1-l0-l1],axis=-1)
        inside=np.min(weights,axis=-1)>=-1e-9
        perspective=weights[inside]/clip[ids,3]
        uv[y0:y1+1,x0:x1+1][inside]=(perspective@texcoords[ids])/perspective.sum(axis=1,keepdims=True)
    require(np.isfinite(uv[vy:vy+h,vx:vx+w]).all(),"viewport has uncovered dome pixels")
    flat=np.nan_to_num(uv)
    sky=cv2.remap(texture,(flat[:,:,0]*texture.shape[1]-.5).astype("f"),
                  np.clip(flat[:,:,1]*texture.shape[0]-.5,0,texture.shape[0]-1).astype("f"),
                  cv2.INTER_LINEAR,borderMode=cv2.BORDER_WRAP)
    sky[~np.isfinite(uv[:,:,0])]=0
    return sky


def film_to_game(image, shape, cam, film):
    h,w=shape[:2]
    y,x=np.indices((h,w))
    f=np.array(film["target"])-film["eye"]
    b=basis(f,film["up"])
    require(film["rollDeg"]==0 and not film.get("legacyMirror",False),"unsupported film basis")
    tangent=math.tan(math.radians(film["fovDeg"])/2)
    rays=np.stack([((x+.5)*2-w)/h*tangent,(1-(y+.5)*2/h)*tangent,np.ones(x.shape)],axis=2)@b
    # Directions have homogeneous W=0; translation is irrelevant at a sky.
    view=np.array(cam["view"]).reshape(4,4)
    p=np.array(cam["projection"]).reshape(4,4)
    v=rays@view[:3,:3]
    ndc=(v@p[:3,:2])/(v@p[:3,3:4])
    vx,vy,vw,vh=cam["viewport"]
    mx,my=(vx+(ndc[:,:,0]+1)*vw/2-.5).astype("f"),(vy+(1-ndc[:,:,1])*vh/2-.5).astype("f")
    overlap=(mx>=vx)&(mx<=vx+vw-1)&(my>=vy)&(my<=vy+vh-1)&(v[:,:,2]>0)
    return cv2.remap(image,mx,my,cv2.INTER_LINEAR),overlap


def de2000(lab1,lab2):
    # CIEDE2000, kL=kC=kH=1, using hue angles in radians.
    l1,a1,b1=lab1.astype(float).T
    l2,a2,b2=lab2.astype(float).T
    cm=(np.hypot(a1,b1)+np.hypot(a2,b2))/2
    gain=.5*(1-np.sqrt(cm**7/(cm**7+25**7)))
    a1,a2=a1*(1+gain),a2*(1+gain)
    c1,c2=np.hypot(a1,b1),np.hypot(a2,b2)
    h1,h2=np.arctan2(b1,a1)%(2*np.pi),np.arctan2(b2,a2)%(2*np.pi)
    zero=c1*c2==0
    dl,dc=l2-l1,c2-c1
    delta=h2-h1
    dh=np.where(zero,0,np.where(abs(delta)<=np.pi,delta,delta-np.sign(delta)*2*np.pi))
    dH=2*np.sqrt(c1*c2)*np.sin(dh/2)
    light,chr_=(l1+l2)/2,(c1+c2)/2
    hm=np.where(zero,h1+h2,np.where(abs(delta)<=np.pi,(h1+h2)/2,
                (h1+h2)/2+np.where(h1+h2<2*np.pi,np.pi,-np.pi)))
    t=1-.17*np.cos(hm-np.deg2rad(30))+.24*np.cos(2*hm)+.32*np.cos(3*hm+np.deg2rad(6))-.20*np.cos(4*hm-np.deg2rad(63))
    sl=1+.015*(light-50)**2/np.sqrt(20+(light-50)**2)
    sc=1+.045*chr_
    sh=1+.015*chr_*t
    rt=-2*np.sqrt(chr_**7/(chr_**7+25**7))*np.sin(np.deg2rad(60)*np.exp(-((np.rad2deg(hm)-275)/25)**2))
    return np.sqrt((dl/sl)**2+(dc/sc)**2+(dH/sh)**2+rt*(dc/sc)*(dH/sh))


def measured(a,b,mask):
    def lab(pic):
        # OpenCV float Lab is D65, L* in 0..100.
        return cv2.cvtColor(pic.astype("f")/255,cv2.COLOR_RGB2LAB)[mask]
    err=de2000(lab(a),lab(b))
    return {"pixels":len(err),"mean":float(err.mean()),"median":float(np.median(err)),
            "p95":float(np.percentile(err,95))}


# Conservative sky outlines in the 1268x642 review plates, traced independently
# of the output pixels. The last camera points mostly at flowers below the horizon.
SKYLINES={
    1600:[(0,320),(95,318),(176,300),(217,299),(225,195),(255,195),(267,282),
          (350,280),(400,287),(557,281),(599,235),(625,242),(726,188),(772,222),
          (823,151),(842,85),(865,83),(926,128),(970,166),(1003,153),(1025,154),
          (1112,281),(1164,280),(1203,247),(1267,208)],
    2460:[(0,238),(124,254),(141,244),(195,243),(220,248),(247,242),(294,244),
          (322,260),(451,260),(474,246),(536,257),(561,278),(654,275),(672,258),
          (730,264),(778,298),(1080,303),(1160,297),(1220,272),(1267,234)],
    7440:[(0,113),(76,109),(103,86),(225,86),(255,124),(360,112),(409,98),
          (500,93),(545,81),(595,76),(617,63),(649,70),(720,72),(770,64),
          (799,70),(896,70),(915,57)]
}


def corruption_checks(model):
    good=model.read_bytes()
    index=good.index(b"PVTX")+8
    layer=good.index(b"LAYS")+16
    cases={"truncated chunk":good[:-1],
           "trailing bytes":good+b"X",
           "index past last vertex":good[:index]+b"\xff\xff"+good[index+2:],
           "unshaded bit cleared":good[:layer]+struct.pack("<I",0xf0)+good[layer+4:],
           "unresolved texture reference":good.replace(b".tga\0",b".xxx\0",1)}
    results={}
    for label,bad in cases.items():
        try:
            decode(bad,model.stem,OUT)
        except ValueError as e:
            results[label]=str(e)
        else:
            raise AssertionError("accepted corruption: "+label)
    return results


def summary():
    pair=de2000(np.array([[50,2.6772,-79.7751]]),np.array([[50,0,-82.7485]]))
    require(abs(pair[0]-2.0425)<.00005,"CIE reference pair failed")
    PRE.mkdir(exist_ok=True,parents=True)
    stats={}
    sheet=Image.new("RGB",(1280,3*352),(25,26,27))
    draw=ImageDraw.Draw(sheet)
    native_sheet=sheet.copy()
    native_draw=ImageDraw.Draw(native_sheet)
    for row,(frame,(name,elevation)) in enumerate(STATES.items()):
        model=OUT/"Sonne/Sky"/(name+".mdx")
        points,ids,uv,texture=decode(model.read_bytes(),name,OUT)
        cam=war3_camera(frame)
        game=raster(points,ids,uv,texture,cam)
        Image.fromarray(game).save(PRE/f"{frame}-war3.png")
        path=FILM_PNG/f"G2_{frame}.png"
        ref=np.asarray(Image.open(path).convert("RGB"))
        film=load(WORK/str(frame)/"film.json")
        aligned,overlap=film_to_game(game,ref.shape,cam,film["camera"])
        mask=np.zeros(ref.shape[:2],np.uint8)
        line=SKYLINES[frame]
        cv2.fillPoly(mask,[np.array([(line[0][0],58),(line[-1][0],58),*line[::-1]],np.int32)],255)
        mask=cv2.erode(mask,np.ones((5,5),np.uint8)).astype(bool)&overlap
        require(mask.sum()>8000,"inadequate common sky")
        Image.fromarray(mask.astype("uint8")*255).save(PRE/f"{frame}-mask.png")
        Image.fromarray(aligned).save(PRE/f"{frame}-aligned.png")
        image=np.array(ref)
        image[mask]=aligned[mask]
        control=np.asarray(Image.open(WORK/str(frame)/"control/capture/frame_000001.png").convert("RGB"))
        stat=measured(aligned,ref,mask)
        stats[str(frame)]={"model":model.name,"vertices":len(points),"indices":ids.size,
                           "sunElevationDeg":elevation,"referenceSHA256":digest(path),
                           "reference":str(path),"settledWar3":cam,"filmCamera":film["camera"],
                           "commonSkyDeltaE00":stat,"skyOnlyFixtureVsFilm":measured(control,ref,mask),
                           "domeVsSkyOnlyFixture":measured(aligned,control,mask)}
        for col,pic in enumerate([ref,image]):
            sheet.paste(Image.fromarray(pic).resize((640,324),Image.Resampling.LANCZOS),(col*640,row*352+25))
        for col,pic in enumerate([ref,game]):
            native_sheet.paste(Image.fromarray(pic).resize((640,324),Image.Resampling.LANCZOS),(col*640,row*352+25))
        native_draw.text((8,row*352+5),f"G2 film frame {frame}",fill="white")
        native_draw.text((649,row*352+5),"MDX only  |  measured War3 view, projection and viewport",fill="white")
        draw.text((8,row*352+5),f"G2 film  |  {frame}  |  sun {elevation:+.1f} deg",fill="white")
        draw.text((649,row*352+5),f"MDX on common sky mask  |  mean DE00 {stat['mean']:.2f}  |  {stat['pixels']:,} px",fill="white")
        print(name,stat,flush=True)
    sheet.save(PRE/"sky-comparison.jpg",quality=94,subsampling=0)
    native_sheet.save(PRE/"film-and-war3-cameras.jpg",quality=94,subsampling=0)
    write(OUT/"comparison.json",{"hostSHA256":digest(HOST),"cameraTrace":str(TRACE),
                                 "cameraTraceSHA256":digest(TRACE),"states":stats,
                                 "negativeTests":corruption_checks(model)})
    selections={n: 'call SetSkyModel("Sonne\\\\Sky\\\\'+n+'.mdx")' for n,_ in STATES.values()}
    (OUT/"select-sky.j").write_text("\n".join(
        f"// {f}, sun {e:+.1f} degrees\n"+selections[n] for f,(n,e) in STATES.items()
    )+"\n",encoding="ascii")
    profiles={}
    for f,(n,e) in STATES.items():
        profile=load(WORK/str(f)/"detail-grade/config_000.json")
        profiles[n]={group:profile[group] for group in ("sun","moon","stars","atmosphere","clouds","grade","camera")}
    write(OUT/"bake-looks.json",profiles)
    write(OUT/"stock-reference.json",stock_reference())
    files={p.relative_to(OUT).as_posix():{"bytes":p.stat().st_size,"sha256":digest(p)}
           for p in sorted(OUT.rglob("*")) if p.is_file() and p!=OUT/"manifest.json"}
    write(OUT/"manifest.json",{"version":1,"importRoot":"Sonne/Sky","jass":selections,
                               "hashAlgorithm":"SHA-256","files":files})
    # A detached digest covers the manifest without a circular self-reference.
    (WORK.parent/"sky1-manifest.sha256").write_text(digest(OUT/"manifest.json")+"  manifest.json\n",encoding="ascii")


if __name__=="__main__":
    summary()
