"""Stage T no-game captures. Run from the repository root with a fresh receipt name."""
import argparse
import math
import sys
from pathlib import Path
from PIL import Image, ImageDraw
import rt_stage_e
import rt_stage_e2 as e2
import rt_stage_s as sky
from rt_stage_d import checked_name

ART=sky.ART.parent/"rt_stage_t"
STAND_IN=False

def east(root,host,elevation,ev=10.,settings=None,validate=False):
    source=sky.ART/"stock-control"/f"{elevation:+g}-stock"/"config_000.json"
    cfg=sky.film_config(root,elevation,ev,"spectral",source)
    data=sky.read(cfg);timeline=cfg.parent/data["timeline"];keys=sky.read(timeline)
    for obj in [data,*keys]:
        for group,fields in (settings or {}).items():obj.setdefault(group,{}).update(fields)
    sky.write(cfg,data);sky.write(timeline,keys)
    cap=sky.launch(root,cfg,host,lit=True,size=(1902,963),validation=validate)
    return e2.rows(cap/"spectral.jsonl")[0]

def hdr(root,host):
    rows={}
    for ev in (10.,14.):
        p=root/f"ev{ev:g}";p.mkdir()
        rows[str(ev)]=east(p,host,2.5,ev,validate=ev==10)
    p=root/"before-bloom";p.mkdir()
    rows["unblurred"]=east(p,host,2.5,10,settings={"grade":{"bloomIntensity":0}})
    sky.write(root/"hdr.json",rows)
    for r in rows.values():
        if r["pregrade_clipped_fraction"] or r["nonfinite_pixels"] or r["pregrade_peak_cd_m2"]<1e6:
            raise AssertionError("solar disc lost in the float path")
    if rows["10.0"]["frame_log_mean_cd_m2"]!=rows["14.0"]["frame_log_mean_cd_m2"]:
        raise AssertionError("exposure changed the unexposed scene")

def exposures(root,host):
    stock=root/"stock";stock.mkdir();sky.stock(stock,host)
    tile=(420,213)
    sheet=Image.new("RGB",(tile[0]*4,(tile[1]+22)*7));draw=ImageDraw.Draw(sheet)
    rows=[]
    for i,el in enumerate(sky.PICTURES):
        for j,k in enumerate((None,0,.5,1)):
            if k is None:
                directory=stock/f"{el:+g}-stock";label="Stock"
            else:
                directory=root/f"{el:+g}-k{k:g}";directory.mkdir()
                r=east(directory,host,el,settings={"atmosphere":{"exposureMode":"illuminance","adaptationFraction":k}})
                expected=9.977+k*math.log2(r["horizontal_lux"]/1006.5)
                if abs(r["ev100"]-expected)>.0001:raise ValueError((el,k,r))
                if el==0 and abs(r["log_mean_exposed"]-.18)>.012:raise ValueError(r)
                rows.append(dict(k=k,**r));sky.write(root/"exposures.json",rows)
                label=f"k {k:g}    EV100 {r['ev100']:.2f}"
            x=j*tile[0];y=i*(tile[1]+22)
            with Image.open(directory/"run/capture/frame_000001.png") as im:
                sheet.paste(im.convert("RGB").resize(tile,Image.Resampling.LANCZOS),(x,y+22))
            draw.text((x+5,y+4),f"{el:+g} deg    {label}",fill="white")
    sheet.save(root/"east.jpg",quality=91)

def continuity(root,host):
    angles=[i/100 for i in range(-15,16)]
    passes=[]
    for label,path in (("rising",angles),("setting",angles[::-1])):
        p=root/label;p.mkdir()
        rows=sky.clear(p,host,"film",21,angles=path,extra={"exposureMode":"illuminance"})
        passes.append([v["ev100"] for v in rows])
    rising,setting=passes
    delta=[b-a for a,b in zip(rising,rising[1:])]
    result=dict(angles=angles,ev100=rising,reverse_max_ev=max(abs(u-v) for u,v in zip(rising,setting[::-1])),
                min_step=min(delta),max_step=max(delta))
    sky.write(root/"continuity.json",result)
    if result["reverse_max_ev"]>1e-5 or min(delta)<0 or max(delta)>.015:
        raise AssertionError(result)

def twilight(root,host):
    import numpy as np
    ref=sky.read(sky.OFFLINE.parent/"prague"/"prague_ref.json")
    angles=(-4,-2,0,2,4)
    rows={};profiles=[]
    for mode,settings in (("directional",{"scatteringDiagnostic":"directionalFirstEvent"}),
                          ("full",{}),("black",{"groundAlbedo":0}),
                          ("single",{"groundAlbedo":0,"scatteringDiagnostic":"single"})):
        p=root/mode;p.mkdir()
        rows[mode]=sky.clear(p,host,"film",21,angles=angles,extra=settings)
    for i,el in enumerate(angles):
        pr=next(r for r in ref["cases"] if r["case"]=="film" and r["sun_deg"]==el)
        r=rows["full"][i];trial=rows["directional"][i]
        b=rows["black"][i];s=rows["single"][i]
        d=sky.read_dome(root/"full/film-21",i)
        val=dict(sun=el,directional_first_lux=trial["horizontal_lux"],prague_lux=pr["horizontal_lux"],
                 lux=r["horizontal_lux"],beam=r["direct_horizontal_lux"],single=s["diffuse_lux"],
                 multiple=b["diffuse_lux"]-s["diffuse_lux"],ground=r["diffuse_lux"]-b["diffuse_lux"],
                 zenith=r["zenith_cd_m2"],prague_zenith=pr["zenith_cd_m2"])
        for label,x in (("sunward",127),("antisun",255)):
            key=next(k for k in pr if (k==label or (label=="antisun" and "anti" in k)))
            # domeDirection puts the sun on the centre meridian and the antisun at the seam.
            column=(d[:,x,1]+d[:,(x+1)%256,1])*.5
            val[label]=[[deg,float(np.interp(deg,(np.arange(160)+.5)*180/160-90,column))/r["zenith_cd_m2"],
                         y/pr["zenith_cd_m2"]] for deg,y,*_ in pr[key]]
        profiles.append(val)
    sky.write(root/"profiles.json",profiles)
    profile_sheet(root,profiles)

def profile_sheet(root,profiles):
    image=Image.new("RGB",(940,630),"white");draw=ImageDraw.Draw(image)
    for row,record in enumerate(profiles[:2]):
        for col,key in enumerate(("sunward","antisun")):
            left,top=72+460*col,36+300*row
            draw.text((left,top-21),f"{record['sun']:+g} deg sun   |   {key}   |   luminance / zenith",fill="black")
            values=record[key]
            # Log spacing resolves the near-horizon gradient and dark antisolar dome.
            def point(deg,value):
                return left+math.log(deg/.5)/math.log(180)*370,top+235-(math.log10(max(.1,value))+1)*58
            for y in (.1,1,10,100,1000):
                _,py=point(1,y);draw.line((left,py,left+370,py),fill="#dedede")
                draw.text((left-35,py-6),f"{y:g}",fill="#404040")
            for x in (.5,2,10,45,90):
                px,py=point(x,.1);draw.text((px-5,py+4),f"{x:g}",fill="#404040")
            for j,color in ((1,"#2364ad"),(2,"#b74620")):
                coords=[point(r[0],r[j]) for r in values]
                draw.line(coords,fill=color,width=3)
    draw.text((60,601),"Viewing elevation (degrees)",fill="black")
    draw.text((420,601),"WarVK",fill="#2364ad");draw.text((495,601),"Prague",fill="#b74620")
    image.save(root/"vertical-profiles.png")

def clouds(root,host):
    import numpy as np
    sheet=Image.new("RGB",(1040,3*285));draw=ImageDraw.Draw(sheet)
    rows=[]
    for i,el in enumerate((-6,-4,-2)):
        images={}
        for mode in ("previous","full","diffuseOnly","clear"):
            p=root/f"{el}-{mode}";p.mkdir()
            opts={"enabled":False} if mode=="clear" else {"spectralDiagnostic":mode}
            r=east(p,host,el,settings={"clouds":opts,"atmosphere":{"exposureMode":"illuminance"}})
            with Image.open(p/"run/capture/frame_000001.png") as src:
                im=src.convert("RGB");images[mode]=np.array(im)[90:325].astype(float)
                if mode in ("previous","full"):
                    x=int(mode=="full")*520;y=i*285
                    sheet.paste(im.resize((520,263),Image.Resampling.LANCZOS),(x,y+21))
                    draw.text((x+5,y+4),f"{el} deg    {mode}    EV100 {r['ev100']:.2f}",fill="white")
        luma=np.array([.2126,.7152,.0722])
        bands={k:v@luma for k,v in images.items()}
        rows.append(dict(sun=el,band_rows=[90,325],
            previous=float(bands["previous"].mean()),full=float(bands["full"].mean()),
            beam_delta_max=float(np.abs(bands["full"]-bands["diffuseOnly"]).max()),
            p95_previous=float(np.percentile(bands["previous"],95)),p95_full=float(np.percentile(bands["full"],95)),
            clear=float(bands["clear"].mean())))
        sky.write(root/"clouds.json",rows)
    sheet.save(root/"negative-sun.jpg",quality=91)

def mist_config(p, first, count, mode):
    base=sky.ART/"stock-control/+2.5-stock/config_000.json"
    cfg=sky.film_config(p,2.5,10.58,"spectral",base)
    data=sky.read(cfg)
    # Translate the mountain layout so its figure meets this set's statue.
    reference=sky.read(Path("D:/Video/GurreLieder_Cinema/astra_mountain/StageC/film/fog_volumes.json"))
    volumes=[]
    for v in reference["volumes"]:
        if not v["active"]:continue
        center=[x+y for x,y in zip(v["position"],(-404,276,-68))]
        volumes.append(dict(position=center,halfSize=v["halfSize"],rotationDegrees=v["rotationDegrees"],
                            density=v["density"],shape="ellipsoid",edgeFeather=v["edgeFeather"]))
    data["summitMist"]=dict(enabled=mode!="off",phaseG=.78,sunShare=1,farWorld=1800,
                            volumes=volumes,unshadowedControl=mode=="unshadowed")
    data["sun"].update(elevationDeg=2.5,azimuthDeg=3,shadowElevationDeg=2.5)
    data["atmosphere"].update(exposureMode="fixed",exposureEV100=12.5)
    data["grade"]["letterboxAspect"]=2.39
    data["capture"].update(startTime=first/24,maxFrames=count,warmupFrames=1,fps=24)
    data.pop("fire0",None)
    data["camera"].update(eye=[-2890,1428,1970],target=[-2598,1428,1990],fovDeg=35)
    keys=[]
    for i in range(72):
        u=i/71
        keys.append(dict(t=i/24,camera=dict(eye=[-2890+28*u,1408+14*u,1970+36*u],
                                             target=[-2598,1428,1990+12*u])))
    if STAND_IN:
        from rt_stage_t_figure import add_figure
        add_figure(p,data)
        data["sun"]["azimuthDeg"]=9.
        data["atmosphere"]["exposureEV100"]=14.
        data["summitMist"]["phaseG"]=.83
        volumes.append(dict(position=[-2745,1420,1981],halfSize=[205,110,58],
                            density=1.7,edgeFeather=.8,shape="ellipsoid"))
        for i,key in enumerate(keys):
            u=i/71
            key["camera"]["eye"]=[-2845+34*u,1380+14*u,1953+51*u]
            key["camera"]["target"]=[-2598,1428,1980+19*u]
    sky.write(p/data["timeline"],keys);sky.write(cfg,data)
    return cfg

def mist(root,host):
    import numpy as np
    modes=("off","on","unshadowed")
    sheet=Image.new("RGB",(620*3,337));draw=ImageDraw.Draw(sheet);ims={}
    diagnostics={}
    for j,mode in enumerate(modes):
        p=root/mode;p.mkdir();cfg=mist_config(p,40 if STAND_IN else 32,1,mode)
        cap=sky.launch(p,cfg,host,lit=True,size=(1902,963),validation=mode=="on")
        with Image.open(cap/"frame_000001.png") as src:
            im=src.convert("RGB");ims[mode]=np.asarray(im).astype(int)
            sheet.paste(im.resize((620,314),Image.Resampling.LANCZOS),(620*j,22))
        draw.text((620*j+5,4),mode,fill="white")
        timing=e2.rows(cap/"rt_film_timing.jsonl")[0]
        diagnostics[mode]=timing["passes"].get("summit_mist")
        if mode=="on":
            meter=e2.rows(cap/"spectral.jsonl")[0]
            diagnostics["cascades"]=meter["mist_cascades"]
            diagnostics["sun_dot"]=meter["mist_sun_dot"]
            if not meter["mist_cascades"] or meter["mist_sun_dot"]<.99999:
                raise AssertionError("mist did not receive an aligned, current-frame CSM")
    delta=ims["unshadowed"]-ims["on"]
    diagnostics["shadow_pixels_gt3"]=int(np.sum(np.max(delta,axis=2)>3))
    diagnostics["shadow_peak"]=int(delta.max())
    sky.write(root/"mist.json",diagnostics);sheet.save(root/"mist.jpg",quality=92)
    if diagnostics["shadow_pixels_gt3"]<200:raise AssertionError("no visible occlusion in mist")

def figure(root,host):
    import numpy as np
    panels={}
    for mode in ("casts","no-statue-shadow"):
        p=root/mode;p.mkdir();cfg=mist_config(p,40 if STAND_IN else 32,1,"on")
        data=sky.read(cfg);source=Path(data["scene"]);scene=sky.read(source)
        if mode=="no-statue-shadow":
            selected=0
            for asset in scene["assets"]:
                asset["path"]=str((source.parent/asset["path"]).resolve())
                if asset["id"]==("summit_figure" if STAND_IN else "gothic_statue"):asset["castShadow"]=False;selected+=1
            if selected!=1:raise ValueError("expected one statue asset")
            sky.write(p/"scene.json",scene);data["scene"]="scene.json";sky.write(cfg,data)
        cap=sky.launch(p,cfg,host,lit=True,size=(1902,963))
        with Image.open(cap/"frame_000001.png") as im:panels[mode]=np.array(im.convert("RGB"))
    delta=panels["no-statue-shadow"].astype(float)-panels["casts"].astype(float)
    score=delta@np.array([.2126,.7152,.0722])
    sky.write(root/"figure.json",dict(brighter_without_statue_shadow=int(np.sum(score>3)),peak=float(score.max())))
    sheet=Image.new("RGB",(3*615,335));draw=ImageDraw.Draw(sheet)
    labels=[("Caster enabled",panels["casts"]),("Visible with caster disabled",panels["no-statue-shadow"])]
    for j,(label,pixels) in enumerate([*labels,("Light restored by removing this caster (x4)",
                        np.uint8(np.clip(4*delta,0,255)))]):
        sheet.paste(Image.fromarray(pixels).resize((615,311),Image.Resampling.LANCZOS),(615*j,22))
        draw.text((615*j+5,4),label,fill="white")
    sheet.save(root/("figure-caster.jpg" if STAND_IN else "statue-caster.jpg"),quality=92)
    if (score>3).sum()<200:raise AssertionError("statue did not cast measurable shafts")
    isolate_controls(root,host)

def isolate_controls(root,host):
    import numpy as np
    images={}
    for which in ("casts","no-statue-shadow"):
        source=root/which
        p=root/(which+"-clear");p.mkdir()
        config=sky.read(source/"config_000.json")
        config["scene"]=str((source/config["scene"]).resolve())
        config["timeline"]=str((source/config["timeline"]).resolve())
        config["summitMist"]["enabled"]=False
        cfg=p/"cfg.json";sky.write(cfg,config)
        cap=sky.launch(p,cfg,host,lit=True,size=(1902,963))
        for label,folder in (("fog",source/"run/capture"),("clear",cap)):
            with Image.open(folder/"frame_000001.png") as im:
                images[which,label]=np.asarray(im.convert("RGB"),dtype=float)@np.array([.2126,.7152,.0722])
    delta=lambda k:images["no-statue-shadow",k]-images["casts",k]
    clear=delta("clear");effect=delta("fog")-clear
    result=sky.read(root/"figure.json")
    result.update(clear_pixels_gt3=int(np.sum(np.abs(clear)>3)),mist_only_pixels_gt3=int(np.sum(effect>3)))
    sky.write(root/"figure.json",result)
    if result["mist_only_pixels_gt3"]<200:raise AssertionError("clear control explains the apparent shafts")

def sequence(root,host):
    import cv2
    import statistics
    name=root/"summit-rise.mp4";extent=(960,486)
    writer=cv2.VideoWriter(str(name),cv2.VideoWriter_fourcc(*"mp4v"),24,extent)
    if not writer.isOpened():raise RuntimeError("MP4 encoder unavailable")
    costs=[];keys=[]
    try:
        for first in (0,24,48):
            p=root/f"from-{first}";p.mkdir();cfg=mist_config(p,first,24,"on")
            cap=sky.launch(p,cfg,host,lit=True,size=extent)
            paths=sorted(cap.glob("frame_*.png"))
            if len(paths)!=24:raise AssertionError(len(paths))
            for im in paths:writer.write(cv2.imread(str(im)))
            for record in e2.rows(cap/"rt_film_timing.jsonl"):
                costs.append(record["passes"]["summit_mist"]["gpu_ms"])
                keys.append(record["camera_hash"])
    finally:writer.release()
    vid=cv2.VideoCapture(str(name))
    if int(vid.get(cv2.CAP_PROP_FRAME_COUNT))!=72 or len(set(keys))!=72:raise AssertionError("incomplete camera sequence")
    decoded=0
    while True:
        ok,frame=vid.read()
        if not ok:break
        if tuple(frame.shape[1::-1])!=extent:raise AssertionError("encoded frame dimensions")
        decoded+=1
    vid.release()
    if decoded!=72:raise AssertionError("incomplete MP4 decode")
    sky.write(root/"timing.json",dict(frames=len(costs),decoded=decoded,median_gpu_ms=statistics.median(costs),
              p95_gpu_ms=sorted(costs)[68],extent=extent))

def verify(root,host):
    cases=[
        ("hdr",ART/"hdr-final/ev10",True),("grey",ART/"east-final/+0-k0.5",False),
        ("clouds",ART/"negative-final/-6-full",False),("mist",ART/"ending-final/on",True)]
    comparisons={}
    for key,baseline,validation in cases:
        target=root/key;target.mkdir()
        cfg=baseline/"config_000.json"
        cap=sky.launch(target,cfg,host,lit=True,size=(1902,963),validation=validation)
        result=sky.compare_png(baseline/"run/capture/frame_000001.png",cap/"frame_000001.png")
        comparisons[key]=result;sky.write(root/"parity.json",comparisons)
        if result["different"]:raise AssertionError(f"{key}: {result}")

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("action",choices=("build","tests","freeze","hdr","off","exposures","continuity","twilight","clouds","mist","sequence","figure","live","verify"))
    p.add_argument("name",nargs="?")
    p.add_argument("--stand-in",action="store_true",help="use the raised-arm figure in the existing summit set")
    p.add_argument("--config",type=Path,help="configuration for an owner-operated live run")
    p.add_argument("--host",type=Path,default=sky.HOST)
    global STAND_IN
    args=p.parse_args();STAND_IN=args.stand_in;ART.mkdir(exist_ok=True)
    if args.action=="build":
        e2.ART=ART;e2.build();return
    if args.action=="tests":
        rt_stage_e.ART=ART;sys.exit(rt_stage_e.execute_action(args))
    if args.action=="live":
        if not args.config or not args.name:p.error("live requires a receipt name and --config")
        import rt_stage_d
        rt_stage_d.ART=ART
        sys.argv=["rt_stage_d","--lock",str(sky.LOCK),"live","--lit","--name",checked_name(args.name),
                  "--config",str(args.config),"--host",str(args.host)]
        sys.exit(rt_stage_d.main())
    if not args.name:p.error("this action requires a fresh receipt name")
    root=ART/checked_name(args.name)
    if args.action=="freeze":e2.freeze(args.host,root);return
    root.mkdir()
    import hashlib
    sky.write(root/"source.json",{"executable":str(args.host.resolve()),
                                "sha256":hashlib.sha256(args.host.read_bytes()).hexdigest()})
    if args.action=="off":sky.parity(root,args.host,sky.ART/"parity-control")
    else:globals()[args.action](root,args.host)

if __name__=="__main__":
    try:main()
    except RuntimeError as exc:
        if str(exc)!="PAUSE_HEAVY is set":raise
        print(str(exc),file=sys.stderr);sys.exit(2)
