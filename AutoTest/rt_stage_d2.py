"""Stage D2 film measurements. Every fixture launch owns a separate, bounded GPU lease."""
import argparse
from contextlib import contextmanager
import csv
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import time

from PIL import Image, ImageDraw, ImageFont
import rt_stage_d
from rt_stage_b import LLVM, SDK, ROOT
from rt_stage_c import HOST, INPUT

ART = ROOT / "AutoTest/artifacts/rt_stage_d2"
ACCEPTED = ART.parent / "rt_stage_d/accepted-host" / HOST.name
FILM = Path("E:/Work/War3MapDev/GurreLieder_Showcase/film")
CONTROLS = Path("D:/Video/GurreLieder_Cinema/claude/cull_control_00")
CONFIGS = ("r04_t2_B_02554", "r05_t2_A_03216", "r06_t3_M_03360", "r07_t3_B_03360", "r08_t4_A_03600")
PREVIEW = (2580, 2620, 2700, 2900)


def read(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def rows(path):
    return [json.loads(s) for s in path.read_text().splitlines()]


def write(path, value):
    path.write_text(json.dumps(value, indent=2), encoding="utf8")


@contextmanager
def game_lease(lock):
    def wait_for_machine():
        start = time.monotonic()
        while lock.with_name("PAUSE_HEAVY").exists():
            if time.monotonic() - start > 1800:
                raise RuntimeError("PAUSE_HEAVY remained set for 30 minutes")
            time.sleep(15)
    cmd = [sys.executable, "-I", str(lock)]
    while True:
        wait_for_machine()
        lease = subprocess.run([*cmd, "acquire", "game", "astra-rt", "600"])
        if lease.returncode == 3:
            continue
        lease.check_returncode()
        if not lock.with_name("PAUSE_HEAVY").exists():
            break
        subprocess.run([*cmd, "release", "game", "astra-rt"], check=True)
    try:
        yield
    finally:
        subprocess.run([*cmd, "release", "game", "astra-rt"], check=True)


def fixture(lock, folder, config, host=HOST, lit=True, measured=True, audit=False, validation=False, trace=False, extent=(1902,963), disc_check=False, late=False, lease=game_lease, timeout=170, pixels=False):
    env = dict(os.environ, WARVK_RT_DIRECT=str(int(lit)), WARVK_RT_DEVICE="0",
               WARVK_RT_CAMERA_CULL="0", WARVK_RT_MEASURE="0", WARVK_RT_DIRECT_PIXELS=str(int(pixels)),
               DXVK_LOG_PATH=str(folder), DXVK_SHADER_CACHE_PATH=str(folder),
               PATH=os.pathsep.join((str(LLVM), str(SDK), os.environ["PATH"])))
    for key in ("WARVK_RT_DIRECT_AUDIT", "WARVK_RT_DIRECT_REFERENCE", "WARVK_CLOUD_TRACE","WARVK_CLOUD_DISC_CHECK","WARVK_CLOUD_TRACE_LATE"):
        env.pop(key, None)
    if audit:
        env["WARVK_RT_DIRECT_AUDIT"] = str(folder)
    if late:env["WARVK_CLOUD_TRACE_LATE"]=str(late)
    if trace or disc_check or late:
        env["WARVK_CLOUD_TRACE"] = str(folder)
    if disc_check:env["WARVK_CLOUD_DISC_CHECK"]="1"
    if validation:
        settings = folder / "vk_layer_settings.txt"
        settings.write_text("khronos_validation.validate_sync = true\n")
        env.update(DXVK_DEBUG="validation", VK_INSTANCE_LAYERS="VK_LAYER_KHRONOS_validation",
                   VK_LAYER_PATH=str(SDK), VK_LAYER_SETTINGS_PATH=str(settings), VK_LAYER_VALIDATE_SYNC="1")
    cmd = [str(host.resolve()), "--rt-film-fixture", str(config.resolve()), str(folder / "capture"),
           str(extent[0]), str(extent[1]), "lh"]
    if not measured:
        cmd.append("off")
    with lease(lock), (folder / "fixture.log").open("w") as log:
        subprocess.run(cmd, env=env, cwd=folder, timeout=timeout, check=True, stdout=log, stderr=subprocess.STDOUT,
                       creationflags=subprocess.BELOW_NORMAL_PRIORITY_CLASS)
    if validation:
        logs = "\n".join(p.read_text(errors="replace") for p in folder.glob("*.log"))
        if "VUID-" in logs or "SYNC-HAZARD" in logs:
            raise RuntimeError("validation diagnostic in " + str(folder))
        return 'Inserted device layer "VK_LAYER_KHRONOS_validation"' in logs
    return True


def shot(lock, folder, first, count=1, stride=1, view="M", lock_camera=False, **options):
    import gl, shots
    take = 1 if lock_camera else int(first >= 2554)
    if not lock_camera and (first + (count-1)*stride >= 2554) != bool(take):
        raise ValueError("split capture at chorus cut")
    folder.mkdir()
    cfg = read(INPUT / "f2700-t2-M/config_000.json")
    cfg["scene"] = str(FILM / "scenes" / Path(shots.scene_for(take, view)).name)
    cfg["timeline"] = str(folder / "timeline.json")
    bank = gl.LookBank()
    keys = []
    for frame in range(first, first + count*stride, stride):
        state = shots.frame_state(bank, shots.TAKES[take], frame, virtual=view=="B")
        if lock_camera:
            state["camera"]=shots.TAKES[1][3](2554/24)
        state["clouds"].update(gl.QUALITY["draft"])
        keys.append(dict(t=frame/24, **gl._round(state)))
    # The real eye at the chorus entry governs cloud coverage throughout the shot,
    # including the reflected view. No view-dependent coordinate is read at runtime.
    cfg["sun"]["lightReferenceWorld"] = shots.TAKES[1][3](2554 / 24)["eye"]
    cfg["capture"].update(startTime=first/24, fps=24/stride, maxFrames=count, warmupFrames=2, endTime=0)
    write(folder / "timeline.json", keys)
    write(folder / "config.json", cfg)
    return fixture(lock, folder, folder/"config.json", **options)


def controls(lock, dest, validation=False):
    from rt_stage_c_control import make_control

    def run(name, altitude, transmission, source, shadow=65, authored=True):
        folder=dest/name
        folder.mkdir()
        cfg=make_control(folder)
        model=read(folder/"control.gltf")
        model["meshes"][0]["primitives"].pop()
        write(folder/"control.gltf",model)
        scene=read(folder/"scene.json")
        asset=scene["assets"][0]
        asset.update(subsurfaceStrength=transmission,subsurfaceColor=[1,.6,.3])
        if not authored:
            # A deliberately misleading filename must still receive light by default.
            (folder/"control.gltf").rename(folder/"tarn_mask.gltf")
            asset["path"]="tarn_mask.gltf"
        write(folder/"scene.json",scene)
        cfg.update(camera=dict(enabled=True,eye=[0,0,12],target=[0,0,0],up=[0,1,0],nearZ=.1,farZ=100,fovDeg=45),
                   atmosphere=dict(baseAltitudeKm=altitude,worldToKmScale=.001),
                   clouds=dict(enabled=False),rayTracedDirect=True,
                   sun=dict(elevationDeg=-1,azimuthDeg=0,intensity=(12 if source=="sun" else 0),
                            angularRadiusDeg=.44,shadowElevationDeg=shadow),
                   fire0=dict(position=[0,0,-3],intensity=(30 if source=="fire" else 0),color=[1,.6,.2],radius=.25,range=50))
        cfg["capture"].update(warmupFrames=1,maxFrames=1)
        write(folder/"config.json",cfg)
        validated=fixture(lock,folder,folder/"config.json",audit=True,validation=validation,extent=(320,192))
        return rows(folder/"direct.jsonl")[0], rows(folder/"capture/rt_film_timing.jsonl")[0],validated
    trials={}
    cases=[("low",0,1,"sun"),("high",3.58,1,"sun"),("flat",3.58,0,"sun"),
           ("fire",3.58,1,"fire"),("cold",3.58,0,"fire"),("partial",1,1,"sun"),
           ("legacy_angle",3.58,1,"sun",-70),("renamed",3.58,1,"sun",65,False)]
    for name,*args in cases:
        d,t,v=run(name,*args)
        trials[name]=dict(sun=d["sun_mean"],fire=d["fire_mean"],owned=d["owned"],
                          rays=d["sun_rays"],fraction=t["sun_disc_visible_fraction"],rgb=t["sun_reference_radiance_rgb"],validated=v)
    write(dest/"controls.json",trials)
    check_controls(trials)
    return all(t["validated"] for t in trials.values())


def check_controls(t):
    from math import acos, degrees, pi, sqrt
    if t["low"]["sun"]!=0 or t["low"]["fraction"]!=0:raise ValueError("subplanet light")
    if t["high"]["sun"]<=0 or abs(t["high"]["fraction"]-1)>1e-5:raise ValueError("summit underside missing")
    if t["flat"]["sun"]!=0:raise ValueError("sun leaked through opaque floor")
    if t["fire"]["fire"]<=0 or t["cold"]["fire"]!=0:raise ValueError("thin fire transmission")
    if t["high"]!=t["legacy_angle"]:raise ValueError("legacy override affected direct light")
    if t["high"]!=t["renamed"]:raise ValueError("filename changed receiver ownership")
    dip=degrees(acos(6360/6361))
    chord=(1-dip)/.44
    fraction=(acos(chord)-chord*sqrt(1-chord*chord))/pi
    if abs(t["partial"]["fraction"]-fraction)>.0005:raise ValueError("partial disc area")


def png_hash(path):
    with Image.open(path) as im:
        return hashlib.sha256(im.convert("RGBA").tobytes()).hexdigest()


def series(lock, dest):
    groups = [(2530, 4, 6), (2554, 48, 6), (2842, 40, 6), (3080, 1, 1),
              (2548, 6, 1), (2554, 47, 1), (3040, 27, 1)]
    images = dest / "frames"
    images.mkdir()
    records = {}
    for idx,(first,count,stride) in enumerate(groups):
        folder = dest / f"chunk-{idx}"
        view = "A" if first < 2554 else "M"
        shot(lock, folder, first, count, stride, view, audit=True)
        timing = rows(folder/"capture/rt_film_timing.jsonl")
        terms = rows(folder/"direct.jsonl")
        keys = read(folder/"timeline.json")
        for t,d,key,file in zip(timing,terms,keys,sorted((folder/"capture").glob("*.png")),strict=True):
            f = round(t["t"]*24)
            if abs(t["t"]-key["t"])>1e-5 or abs(d["t"]-t["t"])>1e-5:
                raise ValueError("film frame mismatch")
            entry = (f,key["sun"]["elevationDeg"],d["sun_mean"],t["sun_disc_visible_fraction"],
                     *t["sun_reference_radiance_rgb"],d["owned"],d["sun_rays"])
            if f in records and records[f] != entry:
                raise ValueError(f"overlapping measurements differ at {f}: {records[f]} vs {entry}")
            records[f] = entry
            with Image.open(file) as im:
                im.convert("RGB").save(images/f"{f:04}.jpg",quality=90)
            file.unlink()
    expected=set(range(2530,3081,6))|set(range(2548,2601))|set(range(3040,3067))|{3080}
    if set(records)!=expected:raise ValueError("missing or extra series frames")
    with (dest/"sun.csv").open("w",newline="") as out:
        writer=csv.writer(out)
        writer.writerow(("frame","elevation_deg","direct_mean","visible_fraction","reference_r","reference_g","reference_b","owned","rays"))
        writer.writerows(records[f] for f in sorted(records))


def preview(lock,dest):
    import film
    import numpy as np
    panel=Image.new("RGB",(1440,1580),(24,24,26))
    draw=ImageDraw.Draw(panel)
    font=ImageFont.truetype("C:/Windows/Fonts/segoeui.ttf",22)
    for j,title in enumerate(("Stage D", "Stage D2")):
        draw.text((j*720+12,6),title,font=font,fill="white")
    for i,frame in enumerate(PREVIEW):
        for j,(label,host) in enumerate((("D",ACCEPTED),("D2",HOST))):
            passes={}
            references=[]
            for view in ("M","B"):
                folder=dest/f"{frame}-{label}-{view}"
                shot(lock,folder,frame,view=view,host=host,audit=(label=="D2"))
                passes[view]=folder/"capture/frame_000001.png"
                if label=="D2":
                    t=rows(folder/"capture/rt_film_timing.jsonl")[0]
                    references.append((t["sun_disc_visible_fraction"],t["sun_reference_radiance_rgb"]))
            if references and references[0]!=references[1]:raise ValueError("reference depends on camera")
            result=film._picture(1,passes,frame)
            pic=Image.fromarray(np.uint8(np.clip(result*255+.5,0,255)))
            pic.save(dest/f"{frame}-{label}.png")
            pic.thumbnail((716,362),Image.Resampling.LANCZOS)
            panel.paste(pic,(720*j,40+385*i))
        draw.text((12,392+385*i),str(frame),font=font,fill="white")
    panel.save(dest/"owner-preview.jpg",quality=90,optimize=True)
    if (dest/"owner-preview.jpg").stat().st_size>=2000000: raise ValueError("sheet size")
    repeat=dest/"2700-repeat"
    shot(lock,repeat,2700,audit=True)
    if png_hash(repeat/"capture/frame_000001.png")!=png_hash(dest/"2700-D2-M/capture/frame_000001.png"):
        raise ValueError("2700 repeated frame differs")


def sweep(lock,dest,args):
    failures=0
    validated=True
    for name in args.configs:
        config=CONTROLS/name/"config_000.json"
        for i in range(args.repeats):
            receipts=[]
            for arm in ("a","b"):
                folder=dest/f"{name}-{i}-{arm}"
                folder.mkdir()
                loaded=fixture(lock,folder,config,host=args.host,lit=False,measured=True,
                               trace=args.trace,late=args.late,validation=args.validation)
                if not loaded:
                    print(f"{folder.name}: not validated here",flush=True)
                    validated=False
                files=sorted((folder/"capture").glob("frame_*.png"))
                hashes=[png_hash(p) for p in files]
                if len(files)!=48:raise ValueError("expected 48 frames")
                write(folder/"pixels.json",hashes)
                receipts.append(hashes)
            different=[j+1 for j,(a,b) in enumerate(zip(*receipts)) if a!=b]
            failures+=len(different)
            if args.trace or args.late:
                a,b=[rows(dest/f"{name}-{i}-{arm}"/"intermediates.jsonl") for arm in ("a","b")]
                count=57-args.late if args.late else 48
                if len(a)!=count or len(b)!=count:raise ValueError("incomplete intermediate trace")
                delta=[dict(capture=48-count+j+1,fields=[k for k in x if x[k]!=y[k]]) for j,(x,y) in enumerate(zip(a,b)) if x!=y]
                write(dest/f"{name}-{i}-intermediate-diff.json",delta)
                for frame in a+b:
                    if not args.late and frame["cloud_background_snapshot"]!=frame["post_sky"]:
                        raise ValueError("cloud snapshot disagrees with preceding sky colour")
            with (dest/"pairs.jsonl").open("a") as log:
                print(json.dumps(dict(config=name,repetition=i,different=different)),file=log)
            # Keep only discrepant PNGs once both hashes and the pair receipt are durable.
            for arm in ("a","b"):
                capture=dest/f"{name}-{i}-{arm}"/"capture"
                for index,frame in enumerate(sorted(capture.glob("frame_*.png")),1):
                    if index not in different:frame.unlink()
            print(name,i,different,flush=True)
    if failures:
        return 1
    return 0 if validated else 2


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--lock",type=Path,required=True)
    p.add_argument("action",choices=("build","series","preview","shot","sweep","live","controls","cut-control","parity","disc-check","phase-check","matrix","stage-c","stage-d-controls"))
    p.add_argument("name",nargs="?",default="run")
    p.add_argument("--host",type=Path,default=HOST)
    p.add_argument("--frame",type=int,default=2700)
    p.add_argument("--view",choices=("A","M","B"),default="M")
    p.add_argument("--off",action="store_true")
    p.add_argument("--validation",action="store_true")
    p.add_argument("--trace",action="store_true")
    p.add_argument("--late",type=int,nargs="?",const=36,choices=range(9,57),metavar="FIRST_HOST_FRAME",help="begin tracing after the final copy from this host frame (default 36)")
    p.add_argument("--repeats",type=int,default=3)
    p.add_argument("--configs",nargs="+",choices=CONFIGS,default=CONFIGS)
    p.add_argument("--config",type=Path)
    args=p.parse_args()
    ART.mkdir(parents=True,exist_ok=True)
    dest=ART/rt_stage_d.checked_name(args.name)
    sys.path.insert(0,str(FILM))
    if args.action in ("build","live"):
        rt_stage_d.ART=ART
        sys.argv=["stage-d","--lock",str(args.lock),args.action]
        if args.action=="live":
            sys.argv.extend(["--name",args.name,"--host",str(args.host),"--config",str(args.config)])
            if not args.off:sys.argv.append("--lit")
        return rt_stage_d.main()
    if args.action in ("matrix", "stage-c"):
        rt_stage_d.ART=ART
        sys.argv=["stage-d","--lock",str(args.lock),args.action,"--name",args.name]
        if args.action=="stage-c" and args.validation:
            sys.argv.append("--validation")
        return rt_stage_d.main()
    if args.action=="stage-d-controls":
        import rt_stage_d_review as review
        rt_stage_d.ART=ART
        partial=False
        def path(key):
            return ART/(args.name+"-"+key)
        def run(action,key,*flags):
            nonlocal partial
            sys.argv=["stage-d","--lock",str(args.lock),action,"--name",path(key).name,*flags]
            rc=rt_stage_d.main()
            if rc==2:
                partial=True
            elif rc:
                raise SystemExit(rc)
        review.render_group("controls",run)
        write(path("control-results.json"),dict(results=review.lighting_controls(path),
                                                rejected=review.fault_checks(path)))
        return 2 if partial else 0
    if args.action=="shot":
        return 0 if shot(args.lock,dest,args.frame,view=args.view,host=args.host,lit=not args.off,
                         audit=not args.off,validation=args.validation,trace=args.trace) else 2
    if args.action=="disc-check":
        validated=shot(args.lock,dest,2554,view="M",audit=True,disc_check=True,validation=args.validation)
        from rt_stage_d2_reference import compare_disc
        compare_disc(dest)
        return 0 if validated else 2
    if args.action=="cut-control":
        shot(args.lock,dest,2548,14,lock_camera=True,audit=True)
        return 0
    dest.mkdir()
    if args.action=="phase-check":
        # A freshly decoded frame uniform has jitter phase zero before the
        # cloud pass publishes its own uniform. Compare that concrete alternative.
        import numpy as np
        source=CONTROLS/CONFIGS[-1]
        config=read(source/"config_000.json")
        config["timeline"]=str(source/"timeline_000.json")
        config["capture"].update(startTime=config["capture"]["startTime"]+40/24,maxFrames=1,warmupFrames=0)
        path=dest/"config.json";write(path,config)
        fixture(args.lock,dest,path,lit=False,measured=True)
        im=np.asarray(Image.open(dest/"capture/frame_000001.png")).astype(int)
        answers={}
        for arm in ("cull0","cull1"):
            ref=np.asarray(Image.open(source/arm/"capture/frame_000041.png")).astype(int)
            diff=np.max(np.abs(im-ref),axis=2)
            answers[arm]=dict(differing=int((diff>0).sum()),maximum=int(diff.max()))
        write(dest/"phase-zero.json",answers)
        return 0
    if args.action=="parity":
        hosts=(("D2",HOST),("D",ACCEPTED),("C",ART.parent/"rt_stage_c/accepted-host"/HOST.name))
        for frame,stem in rt_stage_d.SHOTS.items():
            for view in ("M","B"):
                template=INPUT/(stem+"-"+view)
                cfg=read(template/"config_000.json")
                cfg["timeline"]=str(template/"timeline_000.json")
                cfg["capture"].update(maxFrames=2,warmupFrames=2,startTime=frame/24)
                config=dest/f"input-{frame}-{view}.json"
                write(config,cfg)
                signatures={}
                for label,exe in hosts:
                    folder=dest/f"{frame}-{view}-{label}"
                    folder.mkdir()
                    fixture(args.lock,folder,config,host=exe,lit=False,measured=False)
                    signatures[label]=[png_hash(p) for p in sorted((folder/"capture").glob("*.png"))]
                if len(signatures["D2"])!=2 or len({tuple(x) for x in signatures.values()})!=1:
                    raise ValueError(f"off-path mismatch {frame} {view}: {signatures}")
                with (dest/"parity.jsonl").open("a") as out:
                    print(json.dumps(dict(frame=frame,view=view,pixels=signatures)),file=out)
        return 0
    if args.action=="controls":return 0 if controls(args.lock,dest,args.validation) else 2
    if args.action=="series":series(args.lock,dest)
    if args.action=="preview":preview(args.lock,dest)
    if args.action=="sweep":return sweep(args.lock,dest,args)
    return 0


if __name__=="__main__":
    sys.exit(main())
