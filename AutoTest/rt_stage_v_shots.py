"""Create ending shots at absolute 24 fps in the Stage V artifact directory."""
import argparse
import copy
import json
from pathlib import Path
import sys

from rt_stage_v_build import ART
from rt_stage_v_probe import label

MOUNTAIN = Path("D:/Video/GurreLieder_Cinema/astra_mountain")
FILM = Path("E:/Work/War3MapDev/GurreLieder_Showcase/film")
ARCHIVE = Path("D:/Video/GurreLieder_Cinema/claude/unitmap")
def read(p):
    return json.loads(p.read_text(encoding="utf-8-sig"))
def write(p,v):
    p.write_text(json.dumps(v,ensure_ascii=False,indent=1),encoding="utf-8")

def job(name,start,count,*,fixed=False,density=0,heavy=False,control=False,water=False,
        write_ms=5000,wait_ms=45000,reg=False):
    if start<10020 or start+count>10621 or count<1:
        raise ValueError("outside the authored 601-frame ending")
    dest=ART/"shots"/label(name)
    dest.mkdir(parents=True,exist_ok=True)
    sys.path.insert(0,str(FILM))
    import gl, shots
    bank=gl.LookBank()
    frames=read(MOUNTAIN/"StageD/film/ending_frames.json")["D2"]
    poses={round(r["film_time_s"]*24):r for r in frames}
    # Published Stage E volumes; author and film use War3 world units.
    cfg=read(ARCHIVE/"endU1/job/config_000.json")
    cfg["scene"]=str(MOUNTAIN/"StageE/film/summit_arete.json")
    cfg["timeline"]="timeline.json"
    cfg["shaderHotReload"]=False
    cfg["nativeActorOnly"]=not (control or water)
    cfg["capture"].update(enabled=True,maxFrames=count,startTime=start/24,
                          fps=24,warmupFrames=8,actorClock=not control,actorWaitTimeoutMs=wait_ms,
                          actorWriteTimeoutMs=write_ms)
    fog=read(MOUNTAIN/"StageE/film/fog_volumes.json")["volumes"]
    volumes=[dict(shape="ellipsoid",**{k:v[k] for k in ["position","rotationDegrees","halfSize","density","edgeFeather"]})
             for v in fog if v.get("active",1)][:8]
    timeline=[]
    for absolute in range(start,start+count):
        state=shots.frame_state(bank,shots.TAKES[7],absolute)
        row=poses[10356 if fixed else absolute]
        eye=row["world_War3"];fwd=row["forward"];matrix=row["matrix_blender_m"]
        state["camera"].update(enabled=True, eye=eye, target=[x+1000*d for x,d in zip(eye,fwd)],
                               up=[matrix[i][1] for i in range(3)],fovDeg=row["vfov_deg"],nearZ=1,farZ=240000,rollDeg=0)
        if reg:
            camera=read(ARCHIVE/"figreg7/cams.json")[1]
            state["camera"].update({k:camera[k] for k in ("eye","up","target")},fovDeg=40)
        state["clouds"].update({k:cfg["clouds"][k] for k in ("baseZ","topZ","coverage","valleyCenterXY","noiseScale",
            "cirrusCoverage","enabled","realScaleSea","billowSizeM","billowReliefM","seaExtinctionPerM",
            "seaFringeHeightM","seaFringeExtinctionPerKm")})
        state["clouds"]["fullRes"]=heavy
        state["atmosphere"].update(model="spectral",baseAltitudeKm=3.5325,worldToKmScale=.000025,
            groundAlbedo=.8,exposureMode="illuminance",adaptationFraction=.5,anchorEV100=12)
        state["summitMist"]=dict(enabled=density>0,phaseG=.78,sunShare=1.,farWorld=1800,
                                  densityScale=density if density else 1.,volumes=volumes)
        state["t"]=absolute/24
        timeline.append(state)
    cfg.update({k:copy.deepcopy(v) for k,v in timeline[0].items() if k!="t"})
    for path,data in [(dest/"config.json",cfg),(dest/"timeline.json",timeline)]:
        if path.exists():
            if read(path)!=data:raise ValueError(f"existing shot differs: {path}")
        else:
            write(path,data)
    return dest

def suite():
    for heavy in (False,True):
        load="full" if heavy else "half"
        for tag,start,count in [("continuous-from-stand",10091,280),("cut426",10224,3),("cut432",10368,3)]:
            job(f"{tag}-{load}",start,count,fixed=True,heavy=heavy)
    for tag,start,count in [("phase-1",10092,88),("phase-2",10180,88),("phase-3",10268,89)]:
        job(tag,start,count)
    for tag,start in [("14s",10356),("18s",10452)]:
        for density in (0,.35,1):
            job(f"mist-{tag}-{round(density*100)}",start,1,density=density,heavy=True)
    job("registration",10368,2,reg=True)
    job("control",10224,3,fixed=True,control=True)
    job("missing",10224,2,fixed=True,wait_ms=5000)
    job("slow",10224,3,fixed=True,write_ms=1)
    job("lost",10224,40,fixed=True)

if __name__=="__main__":
    arg=argparse.ArgumentParser(description=__doc__)
    arg.add_argument("action",choices=["suite"])
    arg.parse_args()
    suite()
