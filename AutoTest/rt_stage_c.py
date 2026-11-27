"""Run Stage C in the production film fixture. All output is local to this experiment."""
import argparse
import rt_stage_b as stage_b
from rt_stage_c_support import discard_frame_dumps
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import time

from rt_stage_b import BUILD, LLVM, SDK, ROOT
from rt_stage_a_summary import pictures

ART = ROOT/"AutoTest/artifacts/rt_stage_c"
INPUT = ROOT/"AutoTest/artifacts/rt_stage_a/film-input"
HOST = BUILD/"tools/render_host/dxvk_core/warvk-d3d9-host-dev.exe"
SHOTS = {"day2700":(2700,"f2700-t2-M"), "day3480":(3480,"f3480-t3-M"),
         "night":(1900,"f1900-t1-M"), "reflection":(3480,"f3480-t3-B")}


def compare(a,b):
    pa,pb = ART/a/"capture",ART/b/"capture"
    print(pictures(pa,pb))
    left,right=sorted(pa.glob("*.d32")),sorted(pb.glob("*.d32"))
    if not left or [p.name for p in left] != [p.name for p in right]:
        raise ValueError("depth frames differ")
    for x,y in zip(left,right):
        if x.read_bytes()!=y.read_bytes():
            raise ValueError("D32 pixel differs: "+x.name)
    print(len(left),"bit-identical depth frames")


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--lock",type=Path)
    sub=p.add_subparsers(dest="action",required=True)
    sub.add_parser("build")
    matrix=sub.add_parser("matrix",help="device checks with explicit validation coverage")
    matrix.add_argument("--name",required=True)
    film=sub.add_parser("film",help="owner-operated live film parity")
    film.add_argument("--name",required=True)
    film.add_argument("--host",type=Path,default=HOST)
    film.add_argument("--config",type=Path,required=True)
    film.add_argument("--keep-frames",action="store_true")
    s=sub.add_parser("scene")
    f=sub.add_parser("fixture",help="stock no-game film path with every experiment switch off")
    f.add_argument("--shot",choices=SHOTS,required=True)
    f.add_argument("--name",required=True)
    f.add_argument("--host",type=Path,default=HOST)
    s.add_argument("--shot",choices=(*SHOTS,"control"),required=True)
    s.add_argument("--name",required=True)
    s.add_argument("--cull",action="store_true")
    s.add_argument("--depth-only",action="store_true")
    s.add_argument("--validation",action="store_true")
    c=sub.add_parser("compare"); c.add_argument("a");c.add_argument("b")
    args=p.parse_args()
    if args.action=="compare":
        compare(args.a,args.b);return
    if not args.lock: p.error("--lock required")
    lock=args.lock.resolve()
    if args.action=="matrix":
        sys.exit(subprocess.call([sys.executable,"-B",str(Path(__file__).with_name("rt_stage_c_matrix.py")),
                                  "--lock",str(lock),"--name",args.name]))
    def pause():
        if lock.with_name("PAUSE_HEAVY").exists(): raise SystemExit("PAUSE_HEAVY")
    pause()
    ART.mkdir(parents=True,exist_ok=True)
    env=dict(os.environ,PATH=os.pathsep.join((str(LLVM),str(SDK),os.environ["PATH"])))
    if args.action=="film":
        if not args.name or Path(args.name).name!=args.name or args.name in (".",".."):
            p.error("invalid name")
        stage_b.ART=ART
        args.enable=args.measure=False
        env.update(WARVK_RT_CAMERA_CULL="0",WARVK_RT_GEOMETRY_FILE="",WARVK_RT_FILM_TIMERS="0")
        lease=[sys.executable,"-I",str(lock)]
        subprocess.run(lease+["acquire","game","owner-rt-stage-c","600"],check=True)
        existing=False
        try:
            stage_b.run_case(args,env,pause,time.monotonic()+180)
        except FileExistsError:
            existing=True
            raise
        finally:
            subprocess.run(lease+["release","game","owner-rt-stage-c"],check=True)
            if not existing:
                discard_frame_dumps(ART/args.name,args.keep_frames)
        return
    build=args.action=="build"
    if build:
        commands=[[shutil.which("ninja"),"-C",str(BUILD),"-j2"]]
        folder=ART
    else:
        if Path(args.name).name!=args.name or args.name in (".","..",""): raise ValueError("invalid name")
        folder=ART/args.name
        folder.mkdir()
        size=["1902","963"]
        if args.shot=="control":
            from rt_stage_c_control import make_control
            config=make_control(folder)
            size=["320","192"]
        else:
            center,source=SHOTS[args.shot]
            config=json.loads((INPUT/source/"config_000.json").read_text("utf8"))
            config["timeline"]=str(INPUT/source/"timeline_000.json")
            config["capture"].update(startTime=(center-1)/24,warmupFrames=0,maxFrames=3)
        cfg=folder/"config.json";cfg.write_text(json.dumps(config),encoding="utf8")
        tracing=args.action=="scene" and not args.depth_only
        env.update(WARVK_RT_DEVICE=str(int(tracing)),WARVK_RT_MEASURE=str(int(tracing)),
                   WARVK_RT_CAMERA_CULL=str(int(getattr(args,"cull",False))),
                   DXVK_LOG_PATH=str(folder),DXVK_SHADER_CACHE_PATH=str(folder))
        if getattr(args,"validation",False):
            (folder/"vk_layer_settings.txt").write_text("khronos_validation.validate_sync = true\n")
            env.update(DXVK_DEBUG="validation",VK_LAYER_PATH=str(SDK),VK_INSTANCE_LAYERS="VK_LAYER_KHRONOS_validation",
                       VK_LAYER_VALIDATE_SYNC="1",VK_LAYER_SETTINGS_PATH=str(folder/"vk_layer_settings.txt"))
        if args.action=="fixture":
            commands=[[str(args.host.resolve()),"--rt-film-fixture",str(cfg),str(folder/"capture"),*size,"lh","off"]]
        else:
            commands=[[str(HOST),"--rt-depth-fixture" if args.depth_only else "--rt-scene-test",str(cfg),str(folder/"capture"),*size]]
    kind="build" if build else "game"; lease=[sys.executable,"-I",str(lock)]
    subprocess.run(lease+["acquire",kind,"astra-rt","600"],check=True)
    try:
        for cmd in commands:
            pause()
            with (folder/("build.log" if build else "scene.log")).open("a",encoding="utf8") as log:
                subprocess.run(cmd,env=env,cwd=folder,stdout=log,stderr=subprocess.STDOUT,check=True,
                               timeout=None if build else 170,creationflags=subprocess.BELOW_NORMAL_PRIORITY_CLASS)
    finally:
        subprocess.run(lease+["release",kind,"astra-rt"],check=True)
    if args.action=="scene" and not args.depth_only:
        from rt_stage_c_results import read_shot
        read_shot(folder/"capture",args.shot=="control")
    if not build and getattr(args,"validation",False):
        logs="\n".join(x.read_text(errors="replace") for x in folder.glob("*.log"))
        if "SYNC-HAZARD" in logs or "VUID-" in logs: raise ValueError("validation error: "+str(folder))
        if 'Inserted device layer "VK_LAYER_KHRONOS_validation"' not in logs:
            print("not validated here"); sys.exit(2)


if __name__=="__main__":
    main()
