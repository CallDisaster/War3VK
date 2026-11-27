"""No-game regression against the accepted U host, or archived registration background."""
import argparse
import os
import subprocess
from rt_stage_v_build import ART, FROZEN_HOST as HOST, prior
from rt_stage_v_shots import ARCHIVE,read,write
from rt_stage_v_probe import label
import rt_stage_s as sky

def controls(action,name,extent=(1902,963)):
    root=ART/label(name);root.mkdir()
    if action=="registration-plate":
        shot=ART/"shots/registration"
        cfg=read(shot/"config.json")
        cfg["capture"]["actorClock"]=False
        cfg["nativeActorOnly"]=False
        cfg["timeline"]=str(shot/"timeline.json")
        write(root/"config.json",cfg)
        sky.fixture(prior.LOCK,root,root/"config.json",host=HOST,lit=False,measured=False,extent=extent,
                    lease=lambda _:prior.lease("game"),timeout=145)
        return
    if action=="validation":
        cfg=ART/"native-mist/mist-14s-35-caster/config.json"
        settings=root/"vk_layer_settings.txt"
        settings.write_text("khronos_validation.validate_sync = true\n")
        env=dict(os.environ,DXVK_DEBUG="validation",VK_INSTANCE_LAYERS="VK_LAYER_KHRONOS_validation",
                 VK_LAYER_PATH=str(prior.SDK),VK_LAYER_SETTINGS_PATH=str(settings),VK_LAYER_VALIDATE_SYNC="1",
                 DXVK_LOG_PATH=str(root),WARVK_RT_DIRECT="0",DXVK_SHADER_CACHE="0",
                 PATH=os.pathsep.join((str(prior.LLVM),str(prior.SDK),os.environ["PATH"])))
        with prior.lease("game"),(root/"fixture.log").open("w") as log:
            prior.available()
            subprocess.run([HOST,"--rt-actor-shadow-fixture",cfg,root/"capture","1902","963","lh"],
                stdout=log,stderr=subprocess.STDOUT,env=env,timeout=145,check=True,
                creationflags=subprocess.BELOW_NORMAL_PRIORITY_CLASS)
        logs="\n".join(f.read_text(errors="replace") for f in root.glob("*.log"))
        loaded='Inserted device layer "VK_LAYER_KHRONOS_validation"' in logs
        diagnostics=[l for l in logs.splitlines() if "VUID-" in l or "SYNC-HAZARD" in l]
        write(root/"validation.json",dict(layerLoaded=loaded,diagnostics=diagnostics))
        if diagnostics:raise ValueError(diagnostics[:2])
        if not loaded:raise SystemExit(2)
        return
    if action=="placement-background":
        for old in ("figtest2","figtest8"):
            target=root/old;target.mkdir()
            sky.fixture(prior.LOCK,target,ARCHIVE/old/"job/config_000.json",
                        host=ART.parent/"rt_stage_s/host"/HOST.name,lit=False,measured=False,
                        lease=lambda _:prior.lease("game"),timeout=145)
        return
    if action=="background":
        sky.fixture(prior.LOCK,root,ARCHIVE/"figreg1/job/config_000.json",
                    host=ART.parent/"rt_stage_s/host"/HOST.name,lit=False,measured=False,
                    lease=lambda _:prior.lease("game"),timeout=145)
        return
    result={}
    for frame in (1900,2700,3053,3480):
        for view in ("A","M"):
            shot=f"{frame}{view}"
            source=ART.parent/"rt_stage_s/parity-control"/shot/"cfg/config_000.json"
            photos=[]
            for tag,host in [("U",ART.parent/"rt_stage_u/host"/HOST.name),("V",HOST)]:
                folder=root/(tag+shot);folder.mkdir()
                sky.fixture(prior.LOCK,folder,source,host=host,lit=True,measured=False,
                            lease=lambda _:prior.lease("game"),timeout=145)
                photos.append(folder/"capture/frame_000001.png")
            result[shot]=sky.compare_png(*photos)
            write(root/"parity.json",result)
            if result[shot]["different"]:
                raise ValueError((shot,result[shot]))
    print("U and V agree on all eight film-clock-off frames")
if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("action",choices=["background","placement-background","parity","validation","registration-plate"])
    p.add_argument("name");p.add_argument("--extent",nargs=2,type=int,default=(1902,963),metavar=("WIDTH","HEIGHT"))
    args=p.parse_args();controls(args.action,args.name,tuple(args.extent))
