"""Run Stage S in the x64 no-game fixture. Output names are new directories under rt_stage_s."""
import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import sys
import numpy as np
from PIL import Image,ImageDraw
import rt_stage_e2
import rt_stage_e
from rt_stage_e2 import ART as E2, HOST, LOCK, lease, fixture, make_shot, read, write, freeze
from rt_stage_d import checked_name
from rt_stage_e import compare_png
ART=E2.parent/"rt_stage_s"
ANGLES=(-6,-4,-2,0,2,4)
PICTURES=(-6,-4,-2,-1,0,1,2.5)
# Independent data path is optional when reproducing on another machine.
OFFLINE=Path(r"D:/tmp/AppData/ADMINI~1/Local/Temp/claude/a66d1abe2490ff62/7f8b45fd-f5f4-4c42-ab52-fb3f2e6fe281/scratchpad/film/sky/out")
CASES={
 "sea":(.002,0,.06,.18,1.,.5,.97,.02,.005),
 "summit":(3.,2.85,.80,.04,2.,1.3,.95,0.,.005),
 "film":(3.58,0.,.80,.04,2.,1.3,.95,0.,.005),
 "deck358":(3.58,2.85,.80,.04,2.,1.3,.95,0.,.005),
 "volc":(3.,2.85,.80,.04,2.,1.3,.95,0.,.060),
}
FROZEN=E2/"host"/HOST.name

def launch(path,cfg,host,lit=False,size=(384,240),validation=False,dome=False):
    run=path/"run"
    run.mkdir()
    if dome:os.environ["WARVK_SPECTRAL_EXPORT_XYZ"]="1"
    try:
        validated=fixture(LOCK,run,cfg,host=host,lit=lit,extent=size,validation=validation,timeout=165,
                          lease=lambda _:lease("game"))
    finally:os.environ.pop("WARVK_SPECTRAL_EXPORT_XYZ",None)
    cap=run/"capture"
    write(path/"status.json",{"validation_requested":validation,"validated":validated if validation else None})
    return cap

def physical_settings(case,count):
    h,lower,albedo,trop,height,angstrom,ssa,bg,strat=CASES[case]
    return dict(model="spectral",measure=True,spectralSamples=count,baseAltitudeKm=h,seaLevelZ=0,
        worldToKmScale=.001,groundAltitudeKm=lower,groundAlbedo=albedo,ozoneDU=300,
        visibilityKm=3.912023/(trop+.013557+bg),aerosolHeightKm=height,angstromExponent=angstrom,
        aerosolAlbedo=ssa,backgroundAerosolPerKm=bg,stratosphericAOD=strat,exposureEV100=10)

def clear(root,host,case,count,validation=False,angles=ANGLES,extra=None):
    p=root/(case+"-"+str(count));p.mkdir()
    settings=physical_settings(case,count);settings.update(extra or {})
    write(p/"scene.json",{"assets":[],"instances":[]})
    write(p/"timeline.json",[dict(t=i,sun=dict(elevationDeg=el)) for i,el in enumerate(angles)])
    cfg=dict(enabled=True,scene="scene.json",timeline="timeline.json",atmosphere=settings,
        camera=dict(enabled=True,eye=[0,0,0],target=[1000,0,230],fovDeg=80),
        sun=dict(azimuthDeg=0,angularRadiusDeg=.2666),moon=dict(intensity=0),stars=dict(intensity=0),
        grade=dict(tonemap="aces"),capture=dict(enabled=True,startTime=0,fps=1,maxFrames=len(angles),warmupFrames=0))
    write(p/"cfg.json",cfg)
    cap=launch(p,p/"cfg.json",host,validation=validation,dome=True)
    records=rt_stage_e2.rows(cap/"spectral.jsonl")
    if not np.allclose([r['sun_deg'] for r in records],angles,atol=.001):raise ValueError(records)
    return records

def read_dome(p,i):
    return np.fromfile(p/"run/capture"/f"dome-{i+1}.rgba32f","<f4").reshape(160,256,4)[:,:,:3].astype("f8")

def uv(x):
    d=x[...,0]+15*x[...,1]+3*x[...,2]
    return np.stack([4*x[...,0],9*x[...,1]],-1)/np.maximum(d[...,None],1e-12)

def spectral_error(coarse,dense):
    # Area-weighted upper hemisphere. CIE 1976 chromaticity is independent of exposure.
    a,b=coarse[80:],dense[80:];w=np.broadcast_to(np.cos((np.arange(80)+.5)[:,None]*np.pi/160),a.shape[:2])
    delta=np.linalg.norm(uv(a)-uv(b),axis=-1)
    order=np.argsort(delta.ravel());cdf=np.cumsum(w.ravel()[order])
    return dict(mean_duv=float(np.average(delta,weights=w)),p95_duv=float(delta.ravel()[order][np.searchsorted(cdf,.95*cdf[-1])]),
        rel_abs_Y=float(np.sum(w*abs(a[:,:,1]-b[:,:,1]))/np.sum(w*b[:,:,1])))

def independent_reference(root):
    # Import the supplied equations with all writes restricted to this receipt.
    # Only the requested hemispheric quadrature and zenith ray are evaluated.
    import importlib.util
    path=OFFLINE.parent/"twilight_sheet.py"
    spec=importlib.util.spec_from_file_location("author_sky_reference",path)
    module=importlib.util.module_from_spec(spec)
    argv=sys.argv
    try:
        sys.argv=[str(path),str(root)]
        spec.loader.exec_module(module)
    finally:sys.argv=argv
    values={}
    for name,lower in (("film",0.),("deck358",2.85)):
        a=module.Atmosphere(dict(module.CASES[0],h_obs=3.58,h_g=lower))
        for el in ANGLES:
            sun=module.sun_dir(el)
            diffuse=module.dome_irradiance(a,sun)
            direct=module.ESUN*a.sun_t(np.array([3.58]),np.array([sun[2]]))[0]*max(0.,sun[2])
            zen=a.radiance(np.array([[0.,0.,1.]]),sun)[0][0]@module.CMF
            values[name+" "+str(el)]=dict(lux=float((direct+diffuse)@module.CMF[:,1]),
                zenith_xy=(zen[:2]/zen.sum()).tolist(),zenith_cd_m2=float(zen[1]))
        write(root/"reference.json",values)

def series(root,host):
    refs=read(OFFLINE/"twilight_numbers.json") if (OFFLINE/"twilight_numbers.json").exists() else {}
    result={}
    for key in CASES:
        pair={}
        for count in (21,41):
            pair[count]=clear(root,host,key,count,validation=key=="film" and count==21)
        for i,el in enumerate(ANGLES):
            p21=root/(key+"-21");p41=root/(key+"-41")
            result[key+" "+str(el)]=dict(production=pair[21][i],dense=pair[41][i],
                error=spectral_error(read_dome(p21,i),read_dome(p41,i)),offline=refs.get(f"{key} {el:+.0f}"))
        write(root/"comparison.json",result)

def film_config(root,el,ev,model,base=None):
    original=base or make_shot(root,2700,1,"A",[],False,1)
    data=read(original);keys=read(original.parent/data["timeline"])
    cfg=root/original.name;timeline=root/data["timeline"]
    for obj in [data,*keys]:
        obj["sun"]["elevationDeg"]=el
        if model=="spectral":
            obj["atmosphere"].update(model=model,measure=True,exposureEV100=ev,
                                     visibilityKm=3.912023/(.04+.013557))
        # Same response for every arm. A key at the 8-bit grade cannot recover clipped input.
        obj["grade"].update(exposure=0,saturation=1,contrast=1,lift=[0,0,0],gamma=[1,1,1],gain=[1,1,1],tonemap="aces",vignette=0)
    write(cfg,data);write(timeline,keys)
    return cfg

def stock(root,host):
    for el in PICTURES:
        p=root/f"{el:+g}-stock";p.mkdir()
        cfg=film_config(p,el,10,"stock")
        launch(p,cfg,host,lit=True,size=(1902,963))
    write(root/"stock.json",{"host_sha256":hashlib.sha256(host.read_bytes()).hexdigest(),"angles":PICTURES})

def film(root,host,stock_source=None,fixed=14.):
    if stock_source:
        rec=read(stock_source/"stock.json")
        if rec["host_sha256"]!=hashlib.sha256(FROZEN.read_bytes()).hexdigest() or tuple(rec["angles"])!=PICTURES:
            raise ValueError("incompatible stock control")
        write(root/"stock-source.json",dict(directory=stock_source.name,**rec))
    result={}
    for el in PICTURES:
        for mode in (("fixed",) if stock_source else ("stock","fixed")):
            p=root/f"{el:+g}-{mode}";p.mkdir()
            base=stock_source/f"{el:+g}-stock"/"config_000.json" if stock_source else None
            cfg=film_config(p,el,fixed,"stock" if mode=="stock" else "spectral",base)
            cap=launch(p,cfg,host,lit=True,size=(1902,963),dome=mode=="fixed",validation=(el==0 and mode=="fixed"))
            if mode=="fixed":result[str(el)]=rt_stage_e2.rows(cap/"spectral.jsonl")[0]
    anchor=result["0"]["frame_log_mean_cd_m2"]
    for el in PICTURES:
        ev=fixed+.5*math.log2(result[str(el)]["frame_log_mean_cd_m2"]/anchor)
        p=root/f"{el:+g}-half";p.mkdir()
        cfg=film_config(p,el,ev,"spectral",root/f"{el:+g}-fixed"/"config_000.json")
        cap=launch(p,cfg,host,lit=True,size=(1902,963))
        result[str(el)]["half_EV100"]=ev
    write(root/"exposures.json",result)
    tile=(540,274)
    sheet=Image.new("RGB",(3*tile[0],(tile[1]+25)*len(PICTURES)),(28,28,31))
    draw=ImageDraw.Draw(sheet)
    for row,el in enumerate(PICTURES):
        for col,mode in enumerate(("stock","fixed","half")):
            source=stock_source if mode=="stock" and stock_source else root
            picture=source/f"{el:+g}-{mode}"/"run/capture/frame_000001.png"
            with Image.open(picture) as im:
                x=col*tile[0];y=row*(tile[1]+25)
                ev=fixed if mode=="fixed" else result[str(el)]["half_EV100"]
                label=mode if mode=="stock" else f"{mode}   EV100 {ev:.2f}"
                draw.text((x+6,y+5),f"{el:+g} deg   {label}",fill="white")
                sheet.paste(im.convert("RGB").resize(tile,Image.Resampling.LANCZOS),(x,y+25))
    sheet.save(root/"owner-preview.jpg",quality=91)

def controls(root,host):
    angles=(-12,-9,-6,0,15,60)
    receipt={}
    for du in (300,0):
        folder=root/f"ozone-{du}";folder.mkdir()
        receipt[str(du)]=clear(folder,host,"film",21,angles=angles,extra={"ozoneDU":du})
    for view in ("A","B"):
        folder=root/view;folder.mkdir()
        cfg=make_shot(folder/"cfg",2700,4,view,['atmosphere.model="spectral"',
            'atmosphere.measure=true','atmosphere.exposureEV100=12'],False,1)
        cap=launch(folder,cfg,host,lit=True,size=(1902,963),validation=view=="B")
        receipt[view]=rt_stage_e2.rows(cap/"spectral.jsonl")
    write(root/"controls.json",receipt)

def boundary(root,host):
    cfg=make_shot(root/"cfg",2700,1,"A",[],False,0)
    data=read(cfg)
    data["atmosphere"].update(model="spectral",measure=True)
    data["clouds"]["enabled"]=False
    data["sun"].update(elevationDeg=-1.1,angularRadiusDeg=.11,lightReferenceWorld=[0,0,1980])
    data["capture"].update(startTime=0,endTime=0,fps=1,maxFrames=4,warmupFrames=0)
    write(cfg,data)
    write(cfg.parent/data["timeline"],[
        dict(t=i,atmosphere=dict(groundAltitudeKm=ground,spectralSamples=count))
        for i,(ground,count) in enumerate(((0,21),(3.55,21),(3.55,41),(0,21)))])
    cap=launch(root,cfg,host,lit=True,size=(384,240),validation=True)
    result=[dict(fraction=r["sun_disc_visible_fraction"],rgb=r["sun_reference_radiance_rgb"])
            for r in rt_stage_e2.rows(cap/"rt_film_timing.jsonl")]
    write(root/"boundary.json",result)
    if not np.allclose([r["fraction"] for r in result],[1,0,0,1],atol=1e-5):
        raise AssertionError("RT and sky disagree on the opaque horizon")
    if result[0]!=result[-1] or max(result[0]["rgb"])<=0 or any(any(r["rgb"]) for r in result[1:3]):
        raise AssertionError("unexpected beam after replacing the atmosphere tables")

def parity_base(root,host):
    for f in (1900,2700,3053,3480):
        for view in ("A","M"):
            p=root/(str(f)+view);p.mkdir()
            cfg=make_shot(p/"cfg",f,1,view,[],False,8)
            launch(p,cfg,host,lit=True,size=(1902,963))
    write(root/"baseline.json",{"host_sha256":hashlib.sha256(host.read_bytes()).hexdigest()})

def parity(root,host,baseline=None):
    scores={}
    for frame in (1900,2700,3053,3480):
        for view in ("A","M"):
            key=str(frame)+view;p=root/key;p.mkdir()
            if baseline:
                cfg=baseline/key/"cfg/config_000.json"
                new=launch(p,cfg,host,lit=True,size=(1902,963))/"frame_000001.png"
                scores[key]=compare_png(baseline/key/"run/capture/frame_000001.png",new)
                write(root/"parity.json",scores)
                if scores[key]["different"]:raise AssertionError(scores[key])
                continue
            cfg=make_shot(p/"cfg",frame,1,view,[],False,8)
            pair=[]
            for name,exe in (("E2",FROZEN),("S",host)):
                arm=p/name;arm.mkdir()
                pair.append(launch(arm,cfg,exe,lit=True,size=(1902,963))/"frame_000001.png")
            scores[key]=compare_png(*pair);write(root/"parity.json",scores)
            if scores[key]["different"]:raise AssertionError(scores[key])

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("action",choices=("build","tests","reference","clear","series","controls","boundary","stock","film","parity-base","parity","live","freeze"))
    p.add_argument("name",nargs="?");p.add_argument("--host",type=Path,default=HOST)
    p.add_argument("--baseline",help="prior stock or parity-base stage-S receipt")
    p.add_argument("--ev100",type=float,default=14.,help="fixed and zero-degree anchor EV for film stills")
    p.add_argument("--config",type=Path,help="cinematic config for the owner-operated live check")
    args=p.parse_args();ART.mkdir(exist_ok=True)
    if args.action=="build":
        rt_stage_e2.ART=ART;rt_stage_e2.build();return
    if args.action=="tests":
        rt_stage_e.ART=ART;sys.exit(rt_stage_e.execute_action(args))
    if args.action=="freeze":
        freeze(args.host,ART/"host");return
    if args.action=="live":
        if not args.config:p.error("live requires --config")
        import rt_stage_d
        rt_stage_d.ART=ART
        sys.argv=["rt_stage_d","--lock",str(LOCK),"live","--lit","--name",checked_name(args.name),
                  "--config",str(args.config),"--host",str(args.host)]
        sys.exit(rt_stage_d.main())
    root=ART/checked_name(args.name);root.mkdir()
    if args.action=="reference":independent_reference(root)
    elif args.action=="clear":clear(root,args.host,"film",21,True)
    elif args.action=="parity-base":parity_base(root,FROZEN)
    elif args.action=="stock":stock(root,FROZEN)
    elif args.action in ("film","parity"):
        baseline=ART/checked_name(args.baseline) if args.baseline else None
        if baseline and args.action=="parity" and read(baseline/"baseline.json")["host_sha256"]!=hashlib.sha256(FROZEN.read_bytes()).hexdigest():
            raise ValueError("off control host mismatch")
        if args.action=="film":film(root,args.host,baseline,args.ev100)
        else:parity(root,args.host,baseline)
    else:globals()[args.action](root,args.host)

if __name__=="__main__":
    try:
        main()
    except RuntimeError as error:
        if str(error)!="PAUSE_HEAVY is set":
            raise
        print("PAUSED before the next heavy operation. Completed captures are retained.",file=sys.stderr)
        sys.exit(2)
