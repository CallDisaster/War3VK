"""Prepare timeline inputs, run a leased offscreen fixture, or explicitly run an owner's game probe."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
from rt_stage_c_support import discard_frame_dumps

ROOT=Path(__file__).resolve().parents[1]
FILM=Path("E:/Work/War3MapDev/GurreLieder_Showcase/film")
HOST=ROOT/"build64_render_host_rt_20261123_a/tools/render_host/dxvk_core/warvk-d3d9-host-dev.exe"
ART=ROOT/"AutoTest/artifacts/rt_stage_a"
MAPS=Path("E:/Work/War3_AutoTestSandbox/Maps")
DEFAULT_MAPS={"losttemple":MAPS/"(4)LostTemple.w3m","echoisles":MAPS/"FrozenThrone/(2)EchoIsles.w3x",
              "shengyusi":MAPS/"(4)生与死v1.28读档bug修复.w3x"}


def fresh(name):
    if not name or Path(name).name!=name or name in (".",".."):
        raise ValueError("run name must be one directory component")
    p=ART/name
    p.mkdir(parents=True,exist_ok=False)
    return p


def prepare(args):
    sys.dont_write_bytecode=True
    sys.path.insert(0,str(FILM))
    import gl
    import shots
    root=fresh(args.name)
    bank=gl.LookBank()
    jobs=[]
    for center in args.center:
        first=center-args.frames//2
        matches=[(i,p) for i,p,start,count in shots.runs() if start<=first and first+args.frames<=start+count]
        if not matches:
            raise ValueError(f"no continuous film take/pass covers frame {center}")
        for i,p in matches:
            folder=root/f"f{center}-t{i+1}-{p}"
            scene=(FILM/"jobs"/"stage-a"/shots.scene_for(i,p)).resolve()
            if args.scene:
                scene=FILM/"scenes"/args.scene
            states=[shots.frame_state(bank,shots.TAKES[i],f,virtual=p=="B") for f in range(first,first+args.frames)]
            path=gl.write_chunk(folder,0,states,first,shots.FPS,str(scene),"draft",args.warmup)
            cfg=json.loads(path.read_text("utf8"))
            cfg["stageATimers"]=True
            path.write_text(json.dumps(cfg,ensure_ascii=False,indent=1),encoding="utf8")
            def sha(path):
                return hashlib.sha256(path.read_bytes()).hexdigest()
            jobs.append(dict(center=center,take=i+1,view=p,config=str(path),config_sha256=sha(path),
                             timeline_sha256=sha(folder/cfg["timeline"]),scene_sha256=sha(scene)))
    (root/"jobs.json").write_text(json.dumps(jobs,indent=2),encoding="utf8")
    print(*(j["config"] for j in jobs),sep="\n")


def run(args):
    paused=args.lock.resolve().with_name("PAUSE_HEAVY").exists
    if paused():
        sys.exit("PAUSE_HEAVY: run deferred")
    folder=fresh(args.name)
    lock=[sys.executable,"-I",str(args.lock.resolve())]
    if args.cmd=="fixture":
        cmd=[str(HOST),"--rt-film-fixture",str(args.config.resolve()),str(folder/"capture"),
             "1902","963",args.hand]
        if args.off: cmd.append("off")
        timeout=110
    else:
        product=Path("E:/Work/War3")
        cmd=[sys.executable,"-B",str(ROOT/"AutoTest/run_x64_game_proxy_probe.py"),
             "--product-dll",str(product/"d3d9.dll"),"--proxy",str(product/"WarVK/x64/warvk-d3d9-front.dll"),
             "--host",str(args.host.resolve()),"--profile","stream-fixed-cmdring","--output",str(folder/"probe"),
             "--instance-id",args.name,"--seconds","190","--timeout-seconds","220","--dump-every","600"]
        if args.cmd=="film":
            cmd+=["--map",str(product/"Maps/GL_Dawn.w3x"),"--env",f"WARVK_CINEMATIC_CONFIG={args.config.resolve()}",
                  "--env",f"WARVK_CINEMATIC_CAPTURE_DIR={folder/'capture'}","--env",
                  "WARVK_RT_FILM_TIMERS="+("0" if args.off else "1")]
        else:
            cmd+=["--map",str(args.map.resolve() if args.map else DEFAULT_MAPS[args.kind])]
            if not args.baseline:
                cmd+=["--env",f"WARVK_RT_GEOMETRY_FILE={folder/'geometry.jsonl'}"]
                if args.blocker: cmd+=["--env",f"WARVK_RT_BLOCKER={args.blocker.resolve()}"]
                if args.subjects: cmd+=["--env",f"WARVK_RT_SUBJECTS={args.subjects.resolve()}"]
            acts=["5:size=1920x1080"]
            if args.kind=="shengyusi": acts += [f"{n}:key=SPACE" for n in (72,86,100,114)]
            cmd+=["--actions",",".join(acts)]
        # The probe owns its game watchdog and cleanup; do not interrupt cleanup.
        timeout=None
    holder="astra-rt" if args.cmd=="fixture" else "owner-rt-stage-a"
    subprocess.run([*lock,"acquire","game",holder,"600"],check=True)
    try:
        env=dict(os.environ,DXVK_LOG_PATH=str(folder),DXVK_SHADER_CACHE_PATH=str(folder))
        with (folder/"stdout.log").open("w") as stdout,(folder/"stderr.log").open("w") as stderr:
            if paused():
                sys.exit("PAUSE_HEAVY: run deferred")
            subprocess.run(cmd,cwd=folder if args.cmd=="fixture" else ROOT,timeout=timeout,check=True,
                           env=env,stdout=stdout,stderr=stderr,creationflags=subprocess.BELOW_NORMAL_PRIORITY_CLASS)
    finally:
        subprocess.run([*lock,"release","game",holder],check=True)
        if args.cmd in ("film", "game"):
            discard_frame_dumps(folder,args.keep_frames)


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    sub=p.add_subparsers(dest="cmd",required=True)
    prep=sub.add_parser("prepare")
    prep.add_argument("--name",required=True)
    prep.add_argument("--center",nargs="+",type=int,default=[1900,2700,3053,3480,5800])
    prep.add_argument("--frames",type=int,choices=range(1,49),default=48)
    prep.add_argument("--warmup",type=int,choices=range(17),default=8)
    prep.add_argument("--scene",choices=["summit_v2.json","summit_v2_night.json","summit_v2_reflect.json"])
    for name in ("fixture","film","game"):
        mode=sub.add_parser(name)
        mode.add_argument("--lock",type=Path,required=True)
        mode.add_argument("--name",required=True)
        if name!="game": mode.add_argument("--config",type=Path,required=True)
        if name!="fixture":
            mode.add_argument("--host",type=Path,default=HOST)
            mode.add_argument("--keep-frames",action="store_true")
        if name=="fixture": mode.add_argument("--hand",choices=["rh","lh"],default="lh")
        if name in ("fixture","film"): mode.add_argument("--off",action="store_true")
        if name=="game":
            mode.add_argument("--kind",choices=DEFAULT_MAPS,required=True)
            mode.add_argument("--map",type=Path)
            mode.add_argument("--blocker",type=Path)
            mode.add_argument("--subjects",type=Path)
            mode.add_argument("--baseline",action="store_true")
    args=p.parse_args()
    (prepare if args.cmd=="prepare" else run)(args)
