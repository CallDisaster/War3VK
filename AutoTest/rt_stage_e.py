"""Stage E no-game film measurements, with the same leases as the D2 fixture."""
import argparse
import contextlib
import json
import shutil
import subprocess
import time
import os
import hashlib
import sys
from pathlib import Path
import numpy as np
from PIL import Image

import rt_stage_d
from rt_stage_d2 import game_lease, FILM, ART as D2, CONTROLS, CONFIGS, fixture, read, write, png_hash, rows
from rt_stage_c import HOST

ART = D2.parent / "rt_stage_e"
ACCEPTED = D2 / "host" / HOST.name


def make_shot(folder, frame, count, view, settings, fixed, warmup=2):
    sys.path.insert(0, str(FILM))
    import gl
    import rt_still
    import shots
    take = rt_still.take_of(frame)
    bank = gl.LookBank()
    fires = read(FILM / "fire_proposal.json")
    scene = Path(shots.scene_for(take, view))
    scene = FILM / "scenes" / (scene.stem + "_fire.json")
    if fixed:
        folder.mkdir(parents=True,exist_ok=True)
        data=read(scene)
        for asset in data["assets"]:
            asset["windSway"]=0
            asset["path"]=str((scene.parent/asset["path"]).resolve())
        scene=folder/"fixed_scene.json"
        write(scene,data)
    states = []
    for f in range(frame, frame + count):
        state = shots.frame_state(bank, shots.TAKES[take], f, virtual=view=="B")
        for i, fire in enumerate(fires):
            state["fire"+str(i)] = rt_still.fire_state(fire, f / 24)
        if fixed and states:
            state["camera"] = states[0]["camera"]
        if fixed:state["clouds"]["windSpeedXY"]=[0,0]
        states.append(state)
    cfg = gl.write_chunk(folder,0,states,frame,24,str(scene),"draft",warmup=warmup)
    data = read(cfg)
    for key in settings:
        pair, value = key.split("=",1)
        group, field = pair.split(".",1)
        decoded=json.loads(value)
        data.setdefault(group,{})[field] = decoded
        timeline=cfg.parent/Path(data["timeline"])
        timeline_rows=read(timeline)
        for keyframe in timeline_rows:
            if field in keyframe.get(group,{}):keyframe[group][field]=decoded
        write(timeline,timeline_rows)
    write(cfg,data)
    return cfg


TERMS=("sun","fires","skyDiffuse","skySpecular","bounce","emission")


def display(rgb):
    rgb=np.maximum(rgb,0)
    encoded=np.where(rgb<=.0031308,12.92*rgb,1.055*rgb**(1/2.4)-.055)
    return Image.fromarray(np.uint8(np.clip(encoded*255+.5,0,255)))


def extract(folder):
    # Convert the sole measured frame's linear exports before the next launch.
    # Preserve the original signed half-float values for numerical comparisons.
    sky=folder/"sky-1.rgba16f"
    if not sky.exists():return
    env=np.fromfile(sky,"<f2").reshape(256,512,4)
    if not np.isfinite(env).all():raise ValueError("non-finite sky radiance")
    elevation=np.pi*(.5-(np.arange(256)+.5)/256)
    display(env[np.clip(((1+np.sin(elevation))*128).astype(int),0,255),:,:3].astype("f4")).save(folder/"sky.png")
    np.savez_compressed(folder/"environment.npz",linear=env)
    own=np.fromfile(folder/"position-1.rgba32f","<f4").reshape(963,1902,4)[:,:,3]>0
    packed=folder/"terms-1.bin"
    if packed.exists():
        data=np.memmap(packed,"<u4","r",shape=(963,1902,16))
        values=data[:,:,:12].copy().view("<f2").reshape(963,1902,6,4)
        values[~own]=0
        if not np.isfinite(values).all():raise ValueError("non-finite transport term")
        terms={name:values[:,:,i,:3] for i,name in enumerate(TERMS)}
        for name,rgb in terms.items():display(rgb.astype("f4")).save(folder/(name+".png"))
        final=np.fromfile(folder/"result-1.rgba16f","<f2").reshape(963,1902,4)[own,:3].astype("f4")
        residual=final-sum(rgb[own].astype("f4") for rgb in terms.values())
        write(folder/"sum.json",dict(pixels=int(own.sum()),mae=float(np.abs(residual).mean()),
              maximum=float(np.abs(residual).max()),emissive=int(np.any(terms["emission"][own]!=0,axis=1).sum())))
        counts=data[:,:,12:].sum(axis=(0,1),dtype="u8").tolist()
        write(folder/"rays.json",dict(zip(("shadow","nearest","material_reads","mask_candidates"),counts)))
        del data
        np.savez_compressed(folder/"terms.npz",owner=own,**terms)
        packed.unlink()
    if (folder/"raster-1.rgba16f").exists():
        a,b=[np.fromfile(folder/(name+"-1.rgba16f"),"<f2").reshape(963,1902,4)[own] for name in ("raster","compute")]
        diff=np.max(abs(a.astype("f4")-b.astype("f4")),axis=1)
        write(folder/"fill_witness.json",dict(owned=int(own.sum()),different=int((diff>0).sum()),maximum=float(diff.max())))
    for path in list(folder.glob("*-1.rgba16f"))+[folder/"position-1.rgba32f"]:path.unlink()


def run_one(args,out,name,frame,view,settings=(),host=None,raw=False,off=False,count=1,fixed=False,
            warmup=2,lease=game_lease,timeout=170,audit=False):
    folder=out/name
    folder.mkdir()
    cfg=make_shot(folder/"config",frame,count,view,[*args.set,*settings],fixed,warmup)
    os.environ.pop("WARVK_RT_FILL_WITNESS",None)
    os.environ.pop("WARVK_RT_EXPORT",None)
    if raw:os.environ["WARVK_RT_EXPORT"]=str(folder)
    validated=fixture(args.lock,folder,cfg,host=host or args.host,lit=not off,validation=args.validation,
                      lease=lease,timeout=timeout,audit=audit,pixels=audit)
    return folder,validated


def retain_cloud_evidence(run,changed):
    # Keep reproducible decoded-pixel hashes for every view and concrete PNG
    # witnesses around divergences. These controls are independent of the
    # complete windows retained for the motion assessment.
    keep={1,24,41,45,48,*changed[:2],*changed[-2:]}
    capture=(run/"capture").resolve()
    root=ART.resolve()
    if root not in capture.parents:raise ValueError("capture outside Stage E artifacts")
    for pattern in ("frame_*.png","sky-*.png"):
        paths=sorted(capture.glob(pattern))
        if not paths:continue
        write(run/("hash-"+("sky" if pattern.startswith("sky") else "film")+".json"),[png_hash(p) for p in paths])
        for i,p in enumerate(paths,1):
            if i not in keep:p.unlink()


def compare_png(a,b):
    x,y=[np.asarray(Image.open(p).convert("RGB"),dtype="i2") for p in (a,b)]
    d=np.abs(x-y).max(axis=2)
    return {"different":int((d>0).sum()),"over_one":int((d>1).sum()),"max":int(d.max())}


def suite(args,out):
    validated=True
    if args.action=="window":
        folder,validated=run_one(args,out,"window",args.frame,args.view,count=args.count,fixed=args.fixed,warmup=args.warmup)
        source=folder/"capture"
        shimmer=subprocess.run([sys.executable,"-B",str(FILM/"shimmer.py"),str(source),"frame_*.png"],capture_output=True,text=True,check=True)
        (out/"shimmer.txt").write_text(shimmer.stdout)
        import gl
        ffmpeg=shutil.which("ffmpeg") or str(gl.FFMPEG)
        subprocess.run([ffmpeg,"-v","error","-framerate","24","-i",str(source/"frame_%06d.png"),
                        "-vf","pad=ceil(iw/2)*2:ceil(ih/2)*2","-pix_fmt","yuv420p","-crf","16",str(out/"window.mp4")],check=True)
        return 0 if validated else 2
    schedule=[(f,v) for f in (1900,2700,3480) for v in ("M","B")] if args.action in ("budget","warm-budget") else [(f,args.view) for f in (1900,2700,3053,3480)]
    if args.action=="repeat":schedule=[(args.frame,args.view)]
    for frame,view in schedule:
        if args.action=="reference":
            folder,v=run_one(args,out,str(frame),frame,args.view,["lighting.samples=2048"],raw=True,warmup=0)
            validated &= v
            extract(folder)
            continue
        with game_lease(args.lock):
            deadline=time.monotonic()+166
            def launch(name,view,**kw):
                nonlocal validated
                if args.lock.with_name("PAUSE_HEAVY").exists():raise RuntimeError("pause requested between launches")
                remaining=deadline-time.monotonic()
                if remaining<8:raise RuntimeError("insufficient time on GPU lease")
                folder,v=run_one(args,out,name,frame,view,lease=lambda _:contextlib.nullcontext(),timeout=remaining,**kw)
                validated &= v
                return folder
            if args.action=="transfer":
                settings=['lighting.term="d2Fill"']
                a=launch(str(frame),view,settings=settings,audit=True)
                b=launch(str(frame)+"-D2",view,settings=settings,audit=True,host=ACCEPTED)
                x,y=[np.fromfile(next(z.glob("terms_*.rgba16f")),"<f2").reshape(-1,4) for z in (a,b)]
                d=compare_png(a/"capture/frame_000001.png",b/"capture/frame_000001.png")
                d["unequal_half_terms"]=np.count_nonzero(x!=y,axis=0).tolist()
                d["max_term_delta"]=np.abs(x.astype("f4")-y.astype("f4")).max(0).tolist()
                write(a/"comparison.json",d)
                np.savez_compressed(a/"owner.npz",owner=(x[:,3]>0).reshape(963,1902))
                for z in (a,b):next(z.glob("terms_*.rgba16f")).unlink()
                if d["over_one"] or any(d["unequal_half_terms"][k] for k in (0,1,3)):
                    raise ValueError(f"D2 transfer changed the picture, sun, visibility or ownership at {frame}: {d}")
            elif args.action=="repeat":
                a=launch("a",view,raw=True);b=launch("b",view,raw=True)
            elif args.action=="preview":
                launch(str(frame),view)
                launch(str(frame)+"-D2",view,host=ACCEPTED)
            elif args.action=="pictures":
                candidate=launch(str(frame),args.view,raw=True)
                launch(str(frame)+"-D2",args.view,host=ACCEPTED)
            elif args.action=="off-parity":
                a=launch(str(frame),args.view,off=True)
                b=launch(str(frame)+"-D2",args.view,off=True,host=ACCEPTED)
                report=compare_png(a/"capture/frame_000001.png",b/"capture/frame_000001.png")
                write(a/"comparison.json",report)
                if report["different"]:raise ValueError(report)
            elif args.action=="warm-budget":
                launch(f"{frame}-{view}-all",view,count=3,warmup=8)
            elif args.action=="budget":
                launch(f"{frame}-{view}-off",view,off=True,count=3)
                for term in ("all","sun","fires","skyDiffuse","skySpecular","bounce","emission"):
                    launch(f"{frame}-{view}-{term}",view,settings=["lighting.term="+json.dumps(term),"lighting.writeTerm=false"],count=3)
                if frame==2700 and view=="M":
                    for term in ("shadowCost","nearestCost"):
                        folder=launch(f"{frame}-{view}-{term}",view,settings=["lighting.term="+json.dumps(term)],raw=True)
                        extract(folder)
        if args.action=="pictures":extract(candidate)
        if args.action=="repeat":
            report=compare_png(a/"capture/frame_000001.png",b/"capture/frame_000001.png")
            for file in ("sky-1.rgba16f","terms-1.bin","position-1.rgba32f"):
                report[file]=hashlib.file_digest((a/file).open("rb"),"sha256").hexdigest()==hashlib.file_digest((b/file).open("rb"),"sha256").hexdigest()
            write(out/"identity.json",report)
            extract(a);extract(b)
            if report["different"] or not all(report[k] for k in ("sky-1.rgba16f","terms-1.bin","position-1.rgba32f")):raise ValueError(report)
    if args.action=="preview":analyze(out)
    return 0 if validated else 2


def compare(out,production,frame=None):
    result={}
    frames=(1900,2700,3053,3480) if frame is None else (frame,)
    from PIL import ImageDraw
    sheet=Image.new("RGB",(1440,len(frames)*269))
    draw=ImageDraw.Draw(sheet)
    for row,frame in enumerate(frames):
        p=production/str(frame);r=out/str(frame)
        if (p/"candidate").exists():p=p/"candidate"
        if (r/"candidate").exists():r=r/"candidate"
        for col,(name,folder) in enumerate((("D2",production/(str(frame)+"-D2")),("E",p),("2048 samples",r))):
            if not (folder/"capture/frame_000001.png").exists():continue
            with Image.open(folder/"capture/frame_000001.png") as im:
                sheet.paste(im.convert("RGB").resize((480,243),Image.Resampling.LANCZOS),(col*480,row*269+24))
            draw.text((col*480+8,row*269+4),f"{frame}   {name}",fill="white")
        with np.load(p/"terms.npz") as est,np.load(r/"terms.npz") as ref:
            own=ref["owner"]
            if not np.array_equal(own,est["owner"]):raise ValueError("ownership mismatch")
            result[frame]={}
            for name in TERMS:
                a=est[name][own].astype("f4");b=ref[name][own].astype("f4")
                d=a-b;mae=float(np.abs(d).mean())
                result[frame][name]={"mae":mae,"p95_abs":float(np.percentile(np.abs(d),95)),
                    "rmse":float(np.sqrt(np.mean(d*d))),"reference_mean":float(b.mean())}
    sheet.save(out/"reference-preview.jpg",quality=92,optimize=True)
    write(out/"error.json",result)
    return 0


def analyze(out):
    from PIL import ImageDraw
    sheet=Image.new("RGB",(1280,4*350))
    draw=ImageDraw.Draw(sheet)
    for i,frame in enumerate((1900,2700,3053,3480)):
        for j,tag in enumerate(("-D2","")):
            folder=out/(str(frame)+tag)
            with Image.open(folder/"capture/frame_000001.png") as pic:sheet.paste(pic.convert("RGB").resize((640,324),Image.Resampling.LANCZOS),(640*j,350*i+24))
            draw.text((640*j+8,350*i+4),f"{frame}   "+("D2" if tag else "E"),fill="white")
    sheet.save(out/"owner-preview.jpg",quality=92,optimize=True)
    if (out/"owner-preview.jpg").stat().st_size>=2_000_000:raise ValueError("preview size")
    return 0


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--lock",type=Path,required=True)
    p.add_argument("action",choices=("build","shot","fill-parity","cloud-inputs","pictures","reference","window","off-parity","budget","warm-budget","analyze","compare","tests","transfer","preview","repeat","live","matrix","stage-c","sky-repeat","stage-d-preview","d2-controls","disc-check","stage-d-controls","dark-control","direct-comparison","cloud-bindings"))
    p.add_argument("name",nargs="?",default="run")
    p.add_argument("--frame",type=int,default=2700)
    p.add_argument("--late",type=int,choices=range(9,57),metavar="9..56",help="collect GPU hashes only after final colour copy from this host frame")
    p.add_argument("--control",choices=CONFIGS,help="select a single stock cloud control")
    p.add_argument("--single",action="store_true",help="compare only --frame")
    p.add_argument("--config",type=Path,help="generated film config for the owner-operated live check")
    p.add_argument("--count",type=int,default=1,choices=range(1,49),metavar="1..48")
    p.add_argument("--view",choices=("M","A","B"),default="M")
    p.add_argument("--host",type=Path,default=HOST)
    p.add_argument("--validation",action="store_true")
    p.add_argument("--term",choices=("all","sun","fires","skyDiffuse","skySpecular","bounce","emission","sky","d2Fill","shadowCost","nearestCost","d2Specular"),default="all")
    p.add_argument("--samples",type=int,default=96)
    p.add_argument("--production",default="pictures")
    p.add_argument("--warmup",type=int,default=2)
    p.add_argument("--raw",action="store_true")
    p.add_argument("--witness",action="store_true")
    p.add_argument("--off",action="store_true")
    p.add_argument("--fixed",action="store_true")
    p.add_argument("--set",action="append",default=[])
    args=p.parse_args()
    return execute(args)


def execute(args):
    if args.action not in ("tests","build","analyze","compare"):
        import ctypes
        from ctypes import wintypes
        k=ctypes.WinDLL("kernel32",use_last_error=True)
        k.CreateMutexW.argtypes=[ctypes.c_void_p,wintypes.BOOL,wintypes.LPCWSTR]
        k.CreateMutexW.restype=wintypes.HANDLE
        k.WaitForSingleObject.argtypes=[wintypes.HANDLE,wintypes.DWORD]
        k.ReleaseMutex.argtypes=k.CloseHandle.argtypes=[wintypes.HANDLE]
        guard=k.CreateMutexW(None,False,"Local\\WarVK-rt-stage-e-single-gpu-stream")
        if not guard:raise ctypes.WinError(ctypes.get_last_error())
        try:
            status=k.WaitForSingleObject(guard,0xffffffff)
            if status not in (0,0x80):raise ctypes.WinError(ctypes.get_last_error())
            try:return execute_action(args)
            finally:k.ReleaseMutex(guard)
        finally:k.CloseHandle(guard)
    return execute_action(args)


def execute_action(args):
    ART.mkdir(exist_ok=True)
    if args.action=="tests":
        from rt_stage_b import LLVM,BUILD
        info=read(BUILD/"meson-info"/"intro-tests.json")
        cases=[s["name"] for s in info if s["name"].startswith(("warvk-rt","warvk-nextgen","warvk-condition"))]
        env=dict(os.environ,PATH=str(LLVM)+os.pathsep+os.environ["PATH"])
        with (ART/"tests.log").open("w") as log:
            proc=subprocess.run(["meson","test","-C",str(BUILD),"--no-rebuild","--print-errorlogs",*cases],env=env,stdout=log,stderr=subprocess.STDOUT)
        print((ART/"tests.log").read_text(errors="replace"))
        return proc.returncode
    if args.action in ("d2-controls","disc-check","stage-d-controls"):
        import rt_stage_d2
        rt_stage_d2.ART=ART
        action="controls" if args.action=="d2-controls" else args.action
        sys.argv=["stage-d2","--lock",str(args.lock),action,rt_stage_d.checked_name(args.name)]
        if args.validation:sys.argv.append("--validation")
        return rt_stage_d2.main()
    if args.action in ("live","matrix","stage-c"):
        rt_stage_d.ART=ART
        sys.argv=["stage-d","--lock",str(args.lock),args.action,"--name",rt_stage_d.checked_name(args.name)]
        if args.action=="live":
            if args.config is None:raise ValueError("live requires --config")
            sys.argv.extend(["--host",str(args.host),"--config",str(args.config)])
            if not args.off:sys.argv.append("--lit")
        elif args.action=="stage-c" and args.validation:sys.argv.append("--validation")
        status=rt_stage_d.main()
        if args.action=="stage-c" and status in (0,2):
            # The inherited suite has already compared the full D32 images. Keep
            # reproducible digests, then release the bulky comparison inputs.
            files=sorted(ART.glob(rt_stage_d.checked_name(args.name)+"-*/capture/scene_*.d32"))
            if any(ART.resolve() not in f.resolve().parents for f in files):
                raise ValueError("depth capture outside Stage E artifacts")
            if files:
                write(ART/(args.name+"-depth-hashes.json"),
                      {str(f.relative_to(ART)):hashlib.sha256(f.read_bytes()).hexdigest() for f in files})
                for f in files:f.unlink()
        return status
    if args.action=="build":
        rt_stage_d.ART=ART
        sys.argv=["stage-d","--lock",str(args.lock),args.action]
        return rt_stage_d.main()
    out=ART/rt_stage_d.checked_name(args.name)
    if args.action=="analyze":
        return analyze(out)
    if args.action=="compare":
        return compare(out,ART/rt_stage_d.checked_name(args.production),args.frame if args.single else None)
    out.mkdir()
    if args.action in ("pictures","reference","budget","fill-parity","off-parity"):
        (out/"binary").mkdir()
        private_host=out/"binary"/HOST.name
        shutil.copy2(args.host,private_host)
        write(out/"host.json",dict(source=str(args.host),sha256=hashlib.sha256(private_host.read_bytes()).hexdigest()))
        args.host=private_host
    args.set.extend(["lighting.term="+json.dumps(args.term), "lighting.samples="+str(args.samples)])
    if args.action in ("pictures","reference","off-parity","budget","warm-budget","window","transfer","preview","repeat"):
        return suite(args,out)
    if args.action=="direct-comparison":
        evidence={}
        for frame in (1900,2700,3053,3480):
            dest,ok=run_one(args,out,str(frame),frame,args.view,host=ACCEPTED,audit=True)
            raw=next(dest.glob("terms_*.rgba16f"))
            d2=np.fromfile(raw,"<f2").reshape(963,1902,4)
            with np.load(ART/rt_stage_d.checked_name(args.production)/str(frame)/"terms.npz") as data:
                owner=data["owner"]
                if not np.array_equal(owner,d2[:,:,3]>0):raise ValueError("ownership differs from D2")
                evidence[frame]={}
                for term,col in (("sun",0),("fires",2)):
                    prod=data[term][owner].astype("f4") @ np.array([.2126,.7152,.0722],"f4")
                    base=d2[:,:,col][owner].astype("f4")
                    evidence[frame][term]=dict(mean_E=float(prod.mean()),mean_D2=float(base.mean()),
                                                mae=float(np.abs(prod-base).mean()))
            raw.unlink()
            write(out/"physical-vs-d2.json",evidence)
            if not ok:return 2
        return 0
    if args.action=="dark-control":
        dest,valid=run_one(args,out,"dark",1502,"A",settings=("sun.intensity=0","fire0.intensity=0","lighting.skyScale=0","lighting.skySpecularScale=0","lighting.bounceScale=0"),raw=True)
        extract(dest)
        with np.load(dest/"terms.npz") as data:
            leaking=[term for term in TERMS[:-1] if np.any(data[term]!=0)]
        check=read(dest/"sum.json")
        if leaking or check["maximum"]>1e-4 or not check["emissive"]:
            raise ValueError(f"zero-light control: {leaking}, {check}")
        return 0 if valid else 2
    if args.action=="stage-d-preview":
        from PIL import ImageDraw
        stage_d=D2.parent/"rt_stage_d/accepted-host"/HOST.name
        sheet=Image.new("RGB",(1280,1400))
        draw=ImageDraw.Draw(sheet)
        for row,frame in enumerate((1900,2700,3053,3480)):
            folder,okay=run_one(args,out,str(frame),frame,args.view,host=stage_d)
            if not okay:return 2
            for col,(label,source) in enumerate((("D",folder),("E",ART/rt_stage_d.checked_name(args.production)/str(frame)))):
                with Image.open(source/"capture/frame_000001.png") as pic:
                    sheet.paste(pic.convert("RGB").resize((640,324),Image.Resampling.LANCZOS),(640*col,350*row+24))
                draw.text((640*col+8,350*row+4),f"{frame}   {label}",fill="white")
        sheet.save(out/"owner-preview.jpg",quality=92,optimize=True)
        if (out/"owner-preview.jpg").stat().st_size>=2_000_000:raise ValueError("preview size")
        return 0
    if args.action=="sky-repeat":
        # The two late-frame controls from the owner's sweep. The directional
        # image and final colour leave the GPU after the final colour copy.
        results={}
        for name in CONFIGS[-2:]:
            template=CONTROLS/name/"config_000.json"
            cfg=read(template)
            for field in ("scene","timeline","shaderSourceDir"):
                if field in cfg:cfg[field]=str((template.parent/cfg[field]).resolve())
            cfg["lighting"]={"term":"sky"}
            path=out/(name+".json");write(path,cfg)
            hashes=[]
            for arm in ("a","b"):
                dest=out/(name+"-"+arm);dest.mkdir()
                ok=fixture(args.lock,dest,path,host=args.host)
                record=rows(dest/"capture/lighting_terms.jsonl")
                linear=[line["linear_fp16_sha1"] for line in record]
                if len(linear)!=48:raise ValueError("incomplete FP16 panorama series")
                if not ok:raise RuntimeError("sky repeat failed")
                capture=dest/"capture"
                def sequence(pattern):
                    images=sorted(capture.glob(pattern))
                    if len(images)!=48:raise ValueError(f"{name} {pattern} has {len(images)} images")
                    return [png_hash(p) for p in images]
                hashes.append(dict(panorama=sequence("sky-*.png"),film=sequence("frame_*.png"),linear=linear))
                write(dest/"hashes.json",hashes[-1])
            results[name]={k:[i for i,(a,b) in enumerate(zip(hashes[0][k],hashes[1][k]),1) if a!=b] for k in hashes[0]}
            write(out/"comparison.json",results)
            if results[name]["panorama"] or results[name]["linear"]:raise RuntimeError("panorama differs")
            for arm in ("a","b"):retain_cloud_evidence(out/(name+"-"+arm),results[name]["film"])
        return 0
    if args.action=="cloud-bindings":
        report={}
        for scene in ((args.control,) if args.control else CONFIGS[-2:]):
            launches=[]
            for arm in ("a","b"):
                folder=out/(scene+"-"+arm);folder.mkdir()
                os.environ["WARVK_CLOUD_INPUT_LOG"]=str(folder/"inputs.bin")
                try:fixture(args.lock,folder,CONTROLS/scene/"config_000.json",host=args.host,lit=False,measured=False,late=args.late)
                finally:os.environ.pop("WARVK_CLOUD_INPUT_LOG",None)
                raw=(folder/"inputs.bin").read_bytes()
                if len(raw)!=56*560:raise ValueError("incomplete frame uniforms")
                uniforms=[hashlib.sha256(raw[i:i+560]).hexdigest() for i in range(0,len(raw),560)]
                binding=rows(folder/"inputs.bin.bindings.jsonl")
                if len(binding)!=56:raise ValueError("incomplete dispatch bindings")
                # Handles and storage addresses are process-local. Compare their
                # alias and reuse sequences after numbering by first appearance.
                identities=[{}, {}, {}];normalized=[]
                for row in binding:
                    normalized.append((row["sampler_index"],[
                        [identities[k].setdefault(v,len(identities[k])) for k,v in enumerate(slot)]
                        for slot in row["bindings_2_to_9"]]))
                pics=sorted((folder/"capture").glob("frame_*.png"))
                if len(pics)!=48:raise ValueError("incomplete late series")
                launches.append(dict(uniforms=uniforms,bindings=normalized,screen=[png_hash(p) for p in pics]))
            diff={k:[i for i,(a,b) in enumerate(zip(launches[0][k],launches[1][k]),1) if a!=b] for k in launches[0]}
            if args.late:
                traces=[rows(out/(scene+"-"+arm)/"intermediates.jsonl") for arm in ("a","b")]
                if not all(len(t)==57-args.late for t in traces):raise ValueError("missing late GPU trace")
                diff["gpu_host_frames"]={k:[i for i,(a,b) in enumerate(zip(*traces),args.late) if a[k]!=b[k]] for k in traces[0][0]}
            report[scene]=diff;write(out/"comparison.json",report)
            for arm in ("a","b"):retain_cloud_evidence(out/(scene+"-"+arm),diff["screen"])
        return 0
    if args.action=="cloud-inputs":
        # No queries or extra GPU work before host frame 49. The CPU input
        # collector writes at process exit. Use the owner's identical source.
        fields=[]
        for arm in ("a","b"):
            folder=out/arm
            folder.mkdir()
            os.environ["WARVK_CLOUD_INPUT_LOG"]=str(folder/"inputs.bin")
            fixture(args.lock,folder,CONTROLS/CONFIGS[-1]/"config_000.json",host=args.host,lit=False,late=49)
            raw=(folder/"inputs.bin").read_bytes()
            if len(raw)!=56*560: raise ValueError("incomplete CPU frame inputs")
            inputs=[hashlib.sha256(raw[i:i+560]).hexdigest() for i in range(0,len(raw),560)]
            pngs=sorted((folder/"capture").glob("frame_*.png"))
            if len(pngs)!=48:raise ValueError("missing comparison frame")
            fields.append(dict(cpu=inputs,gpu=rows(folder/"intermediates.jsonl"),pictures=[png_hash(p) for p in pngs]))
            write(folder/"hashes.json",fields[-1])
            for i,png in enumerate(pngs,1):
                if i not in (41,45):png.unlink()
        result={k:[i for i,(x,y) in enumerate(zip(fields[0][k],fields[1][k]),1) if x!=y] for k in fields[0]}
        write(out/"diff.json",result)
        print(result)
        return 0
    frames=(1900,2700,3053,3480) if args.action=="fill-parity" else (args.frame,)
    if args.action=="fill-parity":args.set.append('lighting.term="d2Fill"')
    summary={}
    validated=True
    for frame in frames:
        cfg=make_shot(out/str(frame),frame,args.count,args.view,args.set,args.fixed,args.warmup)
        for name,host in (("candidate",args.host),("D2",ACCEPTED)) if args.action=="fill-parity" else (("candidate",args.host),):
            folder=out/str(frame)/name
            folder.mkdir()
            if args.raw and name=="candidate":os.environ["WARVK_RT_EXPORT"]=str(folder)
            else:os.environ.pop("WARVK_RT_EXPORT",None)
            if args.witness and name=="candidate":os.environ["WARVK_RT_FILL_WITNESS"]="1"
            else:os.environ.pop("WARVK_RT_FILL_WITNESS",None)
            validated &= fixture(args.lock,folder,cfg,host=host,lit=not args.off,validation=args.validation and name=="candidate")
        if args.action=="fill-parity":
            images=[np.array(Image.open(out/str(frame)/n/"capture/frame_000001.png").convert("RGB"),dtype=int) for n in ("candidate","D2")]
            delta=np.max(np.abs(images[0]-images[1]),axis=2)
            summary[frame]=dict(different=int((delta>0).sum()),over_one=int((delta>1).sum()),maximum=int(delta.max()))
            write(out/"comparison.json",summary)
            print(frame,summary[frame],flush=True)
    if any(v["over_one"] for v in summary.values()):
        return 1
    if args.raw:
        for frame in frames:extract(out/str(frame)/"candidate")
    return 0 if validated else 2


if __name__=="__main__":
    sys.exit(main())
