"""Leased Stage D experiments. Run from the repository root."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import time

import rt_stage_c as stage_c
from rt_stage_b import BUILD, ROOT, SDK, LLVM
from rt_stage_c import HOST, INPUT

ART=ROOT/"AutoTest/artifacts/rt_stage_d"
SHOTS={1900:"f1900-t1",2700:"f2700-t2",3053:"f3053-t2",3480:"f3480-t3"}


def checked_name(name):
    if not name or Path(name).name!=name or name in (".",".."):raise ValueError("invalid run name")
    return name


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--lock",type=Path,required=True)
    sub=p.add_subparsers(dest="action",required=True)
    sub.add_parser("build")
    live=sub.add_parser("live",help="owner-operated Warcraft film check")
    live.add_argument("--config",type=Path,required=True);live.add_argument("--name",required=True)
    live.add_argument("--host",type=Path,required=True);live.add_argument("--lit",action="store_true")
    live.add_argument("--fire",action="store_true")
    c=sub.add_parser("stage-c");c.add_argument("--name",required=True)
    c.add_argument("--validation",action="store_true")
    control=sub.add_parser("control")
    control.add_argument("--name",required=True)
    control.add_argument("--case",choices=("clear","block","native","native-off","legacy-sun","four","grazing","backleaf","backleaf-blocked","offscreen","offscreen-clear","behind","disc","ridge","two-lights"),required=True)
    control.add_argument("--validation",action="store_true")
    dev=sub.add_parser("matrix");dev.add_argument("--name",required=True)
    s=sub.add_parser("shot")
    s.add_argument("--name",required=True);s.add_argument("--center",type=int,choices=SHOTS,required=True)
    s.add_argument("--start",type=int);s.add_argument("--frames",type=int,default=1,choices=range(1,49))
    s.add_argument("--override",choices=("on","off"),help="override rayTracedDirect via WARVK_RT_DIRECT")
    s.add_argument("--no-timers",action="store_true")
    s.add_argument("--view",choices=("M","B"),default="M");s.add_argument("--host",type=Path,default=HOST)
    s.add_argument("--lit",action="store_true");s.add_argument("--fire",action="store_true")
    s.add_argument("--dark-fire",action="store_true",help="keep the fixture camp geometry and switch its light off")
    s.add_argument("--validation",action="store_true");s.add_argument("--audit",action="store_true")
    s.add_argument("--quality",choices=("sparse","normal","dense"),default="normal")
    s.add_argument("--terms",action="store_true",help="save ungraded float16 sun, visibility, fire, ownership")
    s.add_argument("--warmup",type=int,default=2);s.add_argument("--cull",action="store_true")
    args=p.parse_args();ART.mkdir(exist_ok=True,parents=True)
    lock=args.lock.resolve()
    def pause():
        if lock.with_name("PAUSE_HEAVY").exists():raise RuntimeError("PAUSE_HEAVY")
    if args.action=="live":
        from rt_stage_c_support import discard_frame_dumps
        name=checked_name(args.name);cfgfile=args.config.resolve()
        cfg=json.loads(cfgfile.read_text(encoding="utf-8-sig"))
        for key in ("scene","timeline","shaderSourceDir"):
            if key in cfg:cfg[key]=str((cfgfile.parent/cfg[key]).resolve())
        cfg["rayTracedDirect"]=args.lit
        folder=ART/name
        if folder.exists():raise FileExistsError(folder)
        staged=ART/(name+"-input");staged.mkdir()
        if args.fire:
            from rt_stage_d_fire import add_fire
            add_fire(cfg,staged)
        args.config=staged/"config.json";args.config.write_text(json.dumps(cfg))
        folder.mkdir()
        product=Path("E:/Work/War3")
        probe=[sys.executable,"-B",str(ROOT/"AutoTest/run_x64_game_proxy_probe.py"),
               "--product-dll",str(product/"d3d9.dll"),"--proxy",str(product/"WarVK/x64/warvk-d3d9-front.dll"),
               "--host",str(args.host.resolve()),"--map",str(product/"Maps/GL_Dawn.w3x"),
               "--profile","stream-fixed-cmdring","--output",str(folder/"probe"),"--instance-id",name,
               "--seconds","135","--timeout-seconds","165","--dump-every","600",
               "--env",f"WARVK_RT_DIRECT={int(args.lit)}","--env","WARVK_RT_DEVICE=0","--env","WARVK_RT_FILM_TIMERS=0",
               "--env",f"WARVK_CINEMATIC_CONFIG={args.config}","--env",f"WARVK_CINEMATIC_CAPTURE_DIR={folder/'capture'}"]
        env=dict(os.environ,WARVK_RT_DIRECT=str(int(args.lit)),WARVK_RT_CAMERA_CULL="0",WARVK_RT_GEOMETRY_FILE="")
        lease=[sys.executable,"-I",str(lock)]
        pause();subprocess.run([*lease,"acquire","game","owner-rt-stage-d","600"],check=True)
        try:
            pause()
            with (folder/"probe.log").open("w") as log:
                subprocess.run(probe,env=env,stdout=log,stderr=subprocess.STDOUT,timeout=178,check=True)
            manifest=json.loads((folder/"capture/capture_manifest.json").read_text())
            if not manifest["complete"] or not manifest["frames"]:raise RuntimeError("live capture incomplete")
        finally:
            subprocess.run([*lease,"release","game","owner-rt-stage-d"],check=True)
            discard_frame_dumps(folder,False)
        return 0
    if args.action=="stage-c":
        import rt_stage_c_results as results
        stage_c.ART=results.ART=ART
        prefix=checked_name(args.name);partial=False
        for shot in (*stage_c.SHOTS,"control"):
            cases=[("",[])]
            if shot!="control":cases.extend([("raster-",["--depth-only"]),("cull-",["--depth-only","--cull"])])
            if shot=="day3480":cases.append(("culled-rays-",["--cull"]))
            for tag,flags in cases:
                sys.argv=["stage-c","--lock",str(lock),"scene","--name",prefix+"-"+tag+shot,"--shot",shot,*flags]
                if args.validation:sys.argv.append("--validation")
                try:stage_c.main()
                except SystemExit as e:
                    if e.code!=2:raise
                    partial=True
        results.collect(prefix)
        return 2 if partial else 0
    build=args.action=="build"
    env=dict(os.environ,PATH=os.pathsep.join((str(LLVM),str(SDK),os.environ["PATH"])))
    if build:
        folder=ART;cmd=[shutil.which("ninja"),"-C",str(BUILD),"-j2"]
    elif args.action=="control":
        from rt_stage_c_control import make_control
        folder=ART/checked_name(args.name);folder.mkdir()
        cfg=make_control(folder)
        model_path=folder/"control.gltf";model=json.loads(model_path.read_text())
        model["materials"][0].update(emissiveFactor=[.075,.04,.02],pbrMetallicRoughness=dict(metallicFactor=0,roughnessFactor=.7))
        model["materials"][1].pop("alphaMode");model["materials"][1]["pbrMetallicRoughness"]={"metallicFactor":0}
        if args.case in ("clear","backleaf","grazing","offscreen-clear","disc"):model["meshes"][0]["primitives"].pop()
        if args.case in ("behind","ridge"):
            import struct
            buf=folder/"mesh.bin";raw=bytearray(buf.read_bytes())
            pos=model["meshes"][0]["primitives"][1]["attributes"]["POSITION"]
            view=model["bufferViews"][model["accessors"][pos]["bufferView"]];start=view["byteOffset"]
            for j in range(6):
                offset=start+12*j;x,y,z=struct.unpack_from("<3f",raw,offset)
                xyz=(x,y,6) if args.case=="behind" else (3,y*3,.08 if x>0 else -1)
                struct.pack_into("<3f",raw,offset,*xyz)
            buf.write_bytes(raw)
        model_path.write_text(json.dumps(model))
        cfg.update(rayTracedDirect=args.case!="native-off",camera=dict(enabled=True,eye=[0,0,12],target=[0,0,0],
                   up=[0,1,0],fovDeg=60,nearZ=.1,farZ=100),fire0=dict(position=[-4,0,4],radius=.45,range=30,
                   intensity=160,color=[1,.4,.1]),sun=dict(elevationDeg=-4,azimuthDeg=0,shadowElevationDeg=65 if args.case=="legacy-sun" else .25))
        if args.case.startswith("offscreen") or args.case=="behind":
            # At blocker z=2 the leftmost point of the frustum is x=4.34.
            # The card ends at x=3 but lies between every floor pixel and fire.
            cfg["camera"].update(eye=[5.8,0,12],target=[5.8,0,0],fovDeg=10)
            env["WARVK_RT_CAMERA_CULL"]="1"
        if args.case=="two-lights":cfg["sun"].update(elevationDeg=20,azimuthDeg=0,angularRadiusDeg=.44,intensity=12)
        if args.case=="grazing":
            scene_path=folder/"scene.json";manifest=json.loads(scene_path.read_text())
            manifest["instances"][0].update(pos=[-3200,1600,1900],scale=[120,120,1])
            scene_path.write_text(json.dumps(manifest))
            cfg["camera"].update(eye=[-3200,1600,13900],target=[-3200,1600,1900],nearZ=4,farZ=60000,fovDeg=7)
            cfg["sun"].update(elevationDeg=.7,angularRadiusDeg=.44,intensity=12)
        if args.case.startswith("backleaf"):
            scene_path=folder/"scene.json";manifest=json.loads(scene_path.read_text())
            manifest["assets"][0].update(subsurfaceStrength=.8,subsurfaceColor=[1,.6,.3])
            scene_path.write_text(json.dumps(manifest))
            cfg["camera"].update(eye=[0,0,-12])
            cfg["sun"].update(elevationDeg=70,azimuthDeg=0,angularRadiusDeg=.44,intensity=12)
        timeline=[]
        if args.case=="four":
            for i in range(1,4):cfg["fire"+str(i)]=dict(cfg["fire0"])
            timeline=[dict(t=0,fire3=dict(intensity=0)),dict(t=1/24,fire3=dict(intensity=160))]
        if args.case in ("disc","ridge"):
            # The analytic half-plane oracle puts the receiver at sea level.
            cfg["atmosphere"] = dict(baseAltitudeKm=0, seaLevelZ=0)
            cfg["fire0"]["intensity"]=0
            cfg["sun"].update(angularRadiusDeg=.44,intensity=10,azimuthDeg=0)
            timeline=[dict(t=i/24,sun=dict(elevationDeg=-2+i*.25)) for i in range(17)]
        cfg["capture"].update(maxFrames=max(2,len(timeline)),warmupFrames=2)
        cfg["timeline"]=str(folder/"timeline.json");(folder/"timeline.json").write_text(json.dumps(timeline))
        path=folder/"config.json";path.write_text(json.dumps(cfg))
        env.pop("WARVK_RT_DIRECT",None)
        env.update(WARVK_RT_DIRECT_AUDIT=str(folder),WARVK_RT_DIRECT_PIXELS="1",WARVK_RT_DEVICE="0",DXVK_LOG_PATH=str(folder))
        entry="--rt-ownership-fixture" if args.case.startswith("native") else "--rt-film-fixture"
        cmd=[str(HOST),entry,str(path),str(folder/"capture"),"320","192","lh"]
    elif args.action=="shot":
        folder=ART/checked_name(args.name);folder.mkdir()
        src=INPUT/(SHOTS[args.center]+"-"+args.view)
        cfg=json.loads((src/"config_000.json").read_text("utf8"))
        cfg["timeline"]=str(src/"timeline_000.json")
        first=args.center if args.start is None else args.start
        keys=json.loads((src/"timeline_000.json").read_text("utf8"))
        if first < round(keys[0]["t"]*24) or first+args.frames-1 > round(keys[-1]["t"]*24):
            # Regenerate outside the retained 48-key chunk from the original shot.
            # Check the frame shared with the retained input before accepting it.
            sys.path.insert(0,str(Path(cfg["scene"]).parent.parent))
            import gl,shots
            take={1900:0,2700:1,3053:1,3480:2}[args.center]
            bank=gl.LookBank()
            def key(f):
                s=shots.frame_state(bank,shots.TAKES[take],f,virtual=args.view=="B")
                s["clouds"].update(gl.QUALITY["draft"])
                return dict(t=f/24,**gl._round(s))
            anchor=next(k for k in keys if round(k["t"]*24)==args.center)
            if key(args.center)!=anchor:raise ValueError("film timeline differs from accepted camera keys")
            timeline=folder/"timeline.json";timeline.write_text(json.dumps([key(f) for f in range(first,first+args.frames)]))
            cfg["timeline"]=str(timeline)
        cfg["capture"].update(startTime=first/24,
                              maxFrames=args.frames,warmupFrames=args.warmup)
        cfg["rayTracedDirect"]=args.lit
        if args.fire:
            from rt_stage_d_fire import add_fire
            add_fire(cfg,folder)
        if args.dark_fire:
            if not args.fire:p.error("--dark-fire requires --fire")
            cfg["fire0"]["intensity"]=0
        path=folder/"config.json";path.write_text(json.dumps(cfg,indent=2))
        env.pop("WARVK_RT_DIRECT",None)
        if args.override:env["WARVK_RT_DIRECT"]=str(int(args.override=="on"))
        env.update(WARVK_RT_DEVICE="0",WARVK_RT_CAMERA_CULL=str(int(args.cull)),WARVK_RT_MEASURE="0",
                   DXVK_LOG_PATH=str(folder),DXVK_SHADER_CACHE_PATH=str(folder))
        env["WARVK_RT_DIRECT_REFERENCE"]=args.quality
        if (args.terms or args.quality!="normal") and not args.audit:p.error("--terms and reference sampling require --audit")
        env["WARVK_RT_DIRECT_PIXELS"]=str(int(args.terms))
        env.pop("WARVK_RT_DIRECT_AUDIT",None)
        if args.audit:env["WARVK_RT_DIRECT_AUDIT"]=str(folder)
        cmd=[str(args.host.resolve()),"--rt-film-fixture",str(path),str(folder/"capture"),"1902","963","lh"]
        if args.no_timers:cmd.append("off")
    if args.action in ("control","shot") and args.validation:
        settings=folder/"vk_layer_settings.txt";settings.write_text("khronos_validation.validate_sync = true\n")
        env.update(DXVK_DEBUG="validation",VK_INSTANCE_LAYERS="VK_LAYER_KHRONOS_validation",
                   VK_LAYER_PATH=str(SDK),VK_LAYER_SETTINGS_PATH=str(settings),VK_LAYER_VALIDATE_SYNC="1")
    lease=[sys.executable,"-I",str(lock)];kind="build" if build else "game"
    pause();subprocess.run([*lease,"acquire",kind,"astra-rt","600"],check=True)
    try:
        pause()
        if args.action=="matrix":
            from rt_stage_c_matrix import run_matrix
            return run_matrix(checked_name(args.name),env,pause,time.monotonic()+165,ART)
        with (folder/("build.log" if build else "fixture.log")).open("a",encoding="utf8") as log:
            subprocess.run(cmd,cwd=folder,env=env,check=True,timeout=None if build else 170,
                           creationflags=subprocess.BELOW_NORMAL_PRIORITY_CLASS,stdout=log,stderr=subprocess.STDOUT)
    finally:subprocess.run([*lease,"release",kind,"astra-rt"],check=True)
    if not build and args.validation:
        logs="\n".join(p.read_text(errors="replace") for p in folder.glob("*.log"))
        if "VUID-" in logs or "SYNC-HAZARD" in logs:raise ValueError("validation diagnostic")
        if 'Inserted device layer "VK_LAYER_KHRONOS_validation"' not in logs:
            print("not validated here");return 2
    return 0


if __name__=="__main__":
    sys.exit(main())
