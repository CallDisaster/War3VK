"""Collate the completed Stage X captures and plot the measured flux and exposure."""
import argparse
import hashlib

import numpy as np
from PIL import Image, ImageDraw
from rt_stage_x_views import ART,DATA,label,read,write,e
from rt_stage_x_convert import ZERO_LUX


def collate(prefix):
    root=ART
    run=lambda item:root/f"{prefix}-{item}"
    output=run("receipt");output.mkdir()
    stars=read(run("stars")/"result.json")
    series=read(run("motion")/"exposure-series.json")
    parity=read(run("parity")/"parity.json")
    winding=read(run("camera")/"winding.json")
    water=read(run("water")/"native.json")
    markers=read(run("camera")/"markers.json")
    scores=[r["offsetDeg"] for r in stars["named"].values()]
    if len(scores)<10 or max(scores)>.05 or len(parity)!=8 or any(r["different"] for r in parity.values()):
        raise ValueError("camera or parity acceptance failed")
    if len(series)!=564 or water["repeatDifferentPixels"] or water["changed"]<200:
        raise ValueError("incomplete motion or water result")
    checks={}
    for what in ("validation","validation-rt"):
        path=run(what)
        log="\n".join(p.read_text(encoding="utf-8",errors="replace") for p in path.glob("*.log"))
        checks[what]=dict(loaded=read(path/"validation.json")["loaded"],vuid=log.count("VUID-"),sync=log.count("SYNC-HAZARD"))
        if list(checks[what].values())!=[True,0,0]:raise ValueError(checks)
    captures={}
    for z in (-18,-15,-12,-9,-6):
        r=e.rows(run("views")/f"south{z}/capture/spectral.jsonl")[-1]
        captures[str(z)]={k:r[k] for k in ("ev100","horizontal_lux","pregrade_log_mean_cd_m2")}
    halos={}
    bins=(4096,8192)
    atlas=np.memmap(DATA/"converted/sonne-8192.atlas","<f2","r",16,shape=(*bins,4))
    for name,ra,dec in [("NGC 7000",314.75,44.33),("M8",270.92,-24.38),("M20",270.60,-23.03),("Sigma Sco",245.30,-25.59)]:
        x=round(((.5-ra/360)%1)*8192-.5);y=round((.5-dec/180)*4096-.5)
        halos[name]=dict(J2000=[ra,dec],rayleigh=float(atlas[y,x,3]))
    with (root/"host"/e.HOST.name).open("rb") as f:digest=hashlib.file_digest(f,"sha256").hexdigest()
    summary=dict(hostSHA256=digest,
                 namedStars=len(scores),maxErrorDeg=max(scores),slope=stars["slope"],scatterDex=stars["scatterDex"],
                 apertures=stars["apertures"],legacyPixelsDifferent=sum(v["different"] for v in parity.values()),
                 maxMarkerErrorPx=max(r["residualPx"] for group in markers.values() for r in group),
                 winding=winding,validation=checks,water=water,halpha=halos,twilight=captures,
                 motion=read(run("motion")/"continuity.json"),cost=read(run("cost")/"cost.json"))
    write(output/"summary.json",summary)
    # Reproducible public-facing sheet contains only fixture imagery.
    sheet=Image.new("RGB",(1440,1130),(16,18,23))
    draw=ImageDraw.Draw(sheet)
    for file,box,caption in [
        (run("wide")/"summit-panorama.jpg",(0,0,1440,560),"Summit panorama   |   compass 20 to 224 degrees   |   LST 17.60 h"),
        (run("views")/"south-18/capture/frame_000001.png",(0,606,720,1020),"South   |   summit eye  (-2194, 1152, 2100)"),
        (run("views")/"tarn/capture/frame_000001.png",(720,606,1440,1020),"The Stage E tarn   |   north shore, looking south")]:
        im=Image.open(file).convert("RGB");im.thumbnail((box[2]-box[0],box[3]-box[1]),Image.Resampling.LANCZOS)
        sheet.paste(im,(box[0],box[1]));draw.text((box[0]+8,box[1]+im.height+10),caption,fill="white")
    sheet.crop((0,0,1440,1010)).save(output/"owner-preview.jpg",quality=94)
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    entries=[r for r in read(run("stars")/"apertures.json") if r["isolated"]]
    m=np.array([r["V"] for r in entries]);y=np.log10([r["fluxLux"] for r in entries])
    fig,ax=plt.subplots(1,2,figsize=(10.4,3.5),layout="constrained")
    ax[0].scatter(m,y,s=3,alpha=.23,color="#21689c")
    x=np.array([m.min(),m.max()]);ax[0].plot(x,np.log10(ZERO_LUX)-.4*x,"k--",lw=1,label="V-magnitude law")
    ax[0].set(xlabel="Visual magnitude",ylabel="log10 (aperture flux / lx)",title=f"{len(entries):,} isolated GPU apertures")
    ax[0].legend()
    ax[1].plot([r["sun"] for r in series],[r["ev"] for r in series],color="#aa5226")
    ax[1].set(xlabel="Solar elevation (degrees)",ylabel="Exposure (EV100)",title=f"{len(series)} consecutive film samples")
    for a in ax:a.grid(alpha=.2)
    fig.savefig(output/"measurements.png",dpi=160);plt.close(fig)
    print(output,flush=True)

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("prefix",default="final",nargs="?")
    collate(label(p.parse_args().prefix))

