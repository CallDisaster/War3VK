"""Stage U photographs and cloud controls, using the cooperative no-game fixture."""
import argparse
from contextlib import ExitStack, nullcontext
import hashlib
import os
import statistics
import time
import sys
from pathlib import Path

import rt_stage_e as e
import rt_stage_e2 as e2
import rt_stage_s as sky
from rt_stage_d import checked_name

ART = sky.ART.parent / "rt_stage_u"
T = sky.ART.parent / "rt_stage_t"
STILLS = Path("D:/Video/GurreLieder_Cinema/claude/arete01")
SCENE = Path("D:/Video/GurreLieder_Cinema/astra_mountain/StageD/film/summit_arete.json")
VIEWS = [
    ("east-m2", "east_m2", -2), ("east-0", "east_00", 0),
    ("east-p25", "east_p25", 2.5), ("overview", "overview", 2.5),
    ("ending", "ending0", 2.5), ("east-m6", "east_m2", -6), ("east-m4", "east_m2", -4)]

class PhotoBatch:
    """Short contiguous launches with one queue ticket and a hard per-hold deadline."""
    def __init__(self):
        self.stack=ExitStack()
        self.count=0
        self.start=0.
    def __enter__(self):
        return self
    def __exit__(self,*exc):
        self.stack.close()
    def launch(self,path,cfg,host,validation=False):
        if self.count==0 or self.count>=4 or time.monotonic()-self.start>50:
            self.stack.close()
            self.stack.enter_context(sky.lease("game"))
            self.start=time.monotonic()
            self.count=0
        e2.available()
        self.count+=1
        run=path/"run"
        run.mkdir()
        timeout=min(150,168-(time.monotonic()-self.start))
        validated=sky.fixture(sky.LOCK,run,cfg,host=host,lit=True,extent=(1902,963),validation=validation,
                              lease=lambda _:nullcontext(),timeout=timeout)
        sky.write(path/"status.json",dict(validation_requested=validation,validated=validated if validation else None))
        return run/"capture"

def render(batch,path, source, host, settings, mountain=True, validation=False):
    path.mkdir()
    cfg = sky.read(source)
    timeline = sky.read(source.parent / cfg["timeline"])
    cfg["timeline"] = "timeline.json"
    if mountain:
        cfg["scene"] = str(SCENE)
    else:
        cfg["scene"] = str((source.parent / cfg["scene"]).resolve())
    cfg["capture"].update(warmupFrames=3, maxFrames=3)
    # Keep animation running at film cadence with a constant authored camera and sun.
    cfg["capture"]["fps"] = 24
    for obj in [cfg, *timeline]:
        for group, fields in settings.items():
            obj.setdefault(group, {}).update(fields)
    sky.write(path / "timeline.json", timeline)
    config = path / "config.json"
    sky.write(config, cfg)
    cap = batch.launch(path,config,host,validation)
    rows = e2.rows(cap / "rt_film_timing.jsonl")[-3:]
    timing = {key:statistics.median(v["passes"][key]["gpu_ms"] for v in rows)
              for key in rows[-1]["passes"] if all(v["passes"].get(key,{}).get("gpu_ms") is not None for v in rows)}
    return dict(gpu_ms=timing, frame_ms=timing.get("frame"),
                photometry=e2.rows(cap / "spectral.jsonl")[-1], frames=len(rows))

def paired_fixtures(case,config,reference,host):
    # Both arms are short identical shots. Yield the GPU before setup of the
    # next pair. The second arm inherits only the remaining hold time.
    pictures=[]
    with sky.lease("game"):
        deadline=time.monotonic()+168
        for arm,exe in (("T",reference),("U",host)):
            e2.available()
            run=case/arm/"run"
            run.mkdir(parents=True)
            remaining=deadline-time.monotonic()
            if remaining<=1:raise TimeoutError("paired fixture exceeded hold")
            sky.fixture(sky.LOCK,run,config,host=exe,extent=(1902,963),lit=True,
                        lease=lambda _:nullcontext(),timeout=min(remaining,150))
            pictures.append(run/"capture/frame_000001.png")
    return pictures

def old_spectral(root,host):
    reference=T/"host"/host.name
    results={}
    for frame in (1900,2700,3053,3480):
        for view in ("A","M"):
            label=f"{frame}{view}"
            src=sky.ART/"parity-control"/label/"cfg/config_000.json"
            cfg=sky.read(src)
            cfg["scene"]=str((src.parent/cfg["scene"]).resolve())
            keys=sky.read(src.parent/cfg["timeline"])
            for obj in [cfg,*keys]:
                obj.setdefault("atmosphere",{}).update(model="spectral",exposureMode="illuminance",anchorEV100=11.5)
            case=root/label
            case.mkdir()
            cfg["timeline"]="timeline.json"
            sky.write(case/cfg["timeline"],keys)
            sky.write(case/"config.json",cfg)
            pics=paired_fixtures(case,case/"config.json",reference,host)
            results[label]=sky.compare_png(*pics)
            sky.write(root/"parity.json",results)
            if results[label]["different"]:
                raise AssertionError((label,results[label]))

def witness(root,host,baseline):
    from rt_stage_u_checks import examine
    rows={}
    cases=["east-p25","overview","tangent"]
    if sky.read(baseline/"east-p25/config.json")["clouds"].get("realScaleSea",False):
        cases.append("tangent-body")
    for case in cases:
        tangent=case.startswith("tangent")
        name="east-p25" if tangent else case
        src=baseline/name/"config.json"
        cfg=sky.read(src)
        keys=sky.read(src.parent/cfg["timeline"])
        dest=root/case
        dest.mkdir()
        if tangent:
            sky.write(dest/"empty.json",{"assets":[],"instances":[]})
            cfg["scene"]="empty.json"
            # Narrow field across the cloud horizon, just above the tarn datum.
            for obj in [cfg,*keys]:
                obj["camera"].update(eye=[0,0,1900],target=[4000,0,1879],fovDeg=2)
                obj["grade"].update(bloomIntensity=0,letterboxAspect=0)
                if case=="tangent-body":
                    obj["clouds"]["seaFringeExtinctionPerKm"]=0
        cfg["timeline"]="timeline.json"
        cfg["capture"].update(warmupFrames=1,maxFrames=1)
        sky.write(dest/cfg["timeline"],keys)
        sky.write(dest/"config.json",cfg)
        run=dest/"run"
        run.mkdir()
        os.environ["WARVK_CLOUD_SEA_CHECK"]="1"
        try:
            sky.fixture(sky.LOCK,run,dest/"config.json",host=host,lit=not tangent,late=1,
                        extent=(1902,963),lease=lambda _:sky.lease("game"),timeout=165)
        finally:
            os.environ.pop("WARVK_CLOUD_SEA_CHECK",None)
        rows[case]=examine(run,case,cfg["clouds"].get("realScaleSea",False))
        sky.write(root/"geometry.json",rows)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("action",choices=["build","tests","freeze","before","after","parity","layers","old-spectral","witness","live"])
    p.add_argument("name",nargs="?")
    p.add_argument("--host",type=Path,default=e2.HOST)
    p.add_argument("--baseline",type=Path,help="photographic run to audit")
    p.add_argument("--view",choices=[v[0] for v in VIEWS],action="append",help="limit photographs to selected views")
    p.add_argument("--fringe-height",type=float,default=12,help="summit droplet fringe scale height in metres")
    p.add_argument("--fringe-extinction",type=float,default=.075,help="summit fringe extinction per km")
    p.add_argument("--config",type=Path,help="configuration for an owner-operated live capture")
    args=p.parse_args()
    ART.mkdir(exist_ok=True)
    if args.action=="build":
        e2.ART=ART
        return e2.build()
    if args.action=="tests":
        e.ART=ART
        raise SystemExit(e.execute_action(args))
    if args.action=="live":
        if not args.config or not args.name:p.error("live requires a receipt name and --config")
        import rt_stage_d
        rt_stage_d.ART=ART
        sys.argv=["rt_stage_d","--lock",str(sky.LOCK),"live","--lit","--name",checked_name(args.name),
                  "--config",str(args.config),"--host",str(args.host)]
        raise SystemExit(rt_stage_d.main())
    root=ART/checked_name(args.name)
    if args.action=="freeze":
        return e2.freeze(args.host,root)
    root.mkdir()
    sky.write(root/"source.json",dict(host=str(args.host.resolve()),sha256=hashlib.sha256(args.host.read_bytes()).hexdigest()))
    if args.action=="parity":
        reference=sky.ART/"parity-control"
        scores={}
        with PhotoBatch() as batch:
            for frame in (1900,2700,3053,3480):
                for view in ("A","M"):
                    key=f"{frame}{view}"
                    target=root/key
                    target.mkdir()
                    cap=batch.launch(target,reference/key/"cfg/config_000.json",args.host)
                    scores[key]=sky.compare_png(cap/"frame_000001.png",reference/key/"run/capture/frame_000001.png")
                    sky.write(root/"parity.json",scores)
                    if scores[key]["different"]:raise AssertionError((key,scores[key]))
        return
    if args.action=="old-spectral":
        return old_spectral(root,args.host)
    if args.action=="witness":
        if not args.baseline:p.error("witness requires --baseline pointing to a photographic run")
        return witness(root,args.host,args.baseline)
    with PhotoBatch() as batch:
        photographs(batch,args,root)

def photographs(batch,args,root):
    records={}
    if args.action=="layers":
        for el in (-6,-4,-2):
            for key,fields in [("sea",{"realScaleSea":True}),("sea-no-beam",{"realScaleSea":True,"spectralDiagnostic":"diffuseOnly"}),
                               ("upper-off",{"cirrusCoverage":0}),("lower-off",{"coverage":0})]:
                src=T/f"negative-final/{el}-full/config_000.json"
                case=f"{el}-{key}"
                records[case]=render(batch,root/case,src,args.host,{"clouds":fields},False)
                sky.write(root/"records.json",records)
        return
    for label,source,el in VIEWS:
        if args.view and label not in args.view:
            continue
        src,=STILLS.glob(f"_job_{source}_*/config_000.json")
        settings={"sun":{"elevationDeg":el}, "camera":{"farZ":240000,"nearZ":3},
                  "clouds":{"enabled":True,"fullRes":True,"baseZ":-3940,"topZ":-1540,
                            "noiseScale":.00008,"coverage":.84,"cirrusCoverage":0,
                            "realScaleSea":args.action=="after","seaFringeHeightM":args.fringe_height,
                            "seaFringeExtinctionPerKm":args.fringe_extinction},
                  "atmosphere":{"model":"spectral","measure":True,"exposureMode":"illuminance",
                                "adaptationFraction":.5,"anchorEV100":12.,
                                "baseAltitudeKm":3.5325,"worldToKmScale":.000025}}
        records[label]=render(batch,root/label,src,args.host,settings,validation=label=="ending" and args.action=="after")
        sky.write(root/"records.json",records)

if __name__=="__main__":
    try:
        main()
    except RuntimeError as exc:
        if str(exc)!="PAUSE_HEAVY is set":
            raise
        raise SystemExit("PAUSE_HEAVY is set")
