"""Assemble Stage U pictures and measure the upper-bank controls at native resolution."""
import argparse
import json
from pathlib import Path
import cv2
import numpy as np
from PIL import Image, ImageDraw

T=Path("AutoTest/artifacts/rt_stage_t")
CAMERAS=["east-m2","east-0","east-p25","overview","ending"]
NEGATIVE=["east-m6","east-m4","east-m2"]

def frame(path):
    with Image.open(path/"run/capture/frame_000001.png") as src:
        return src.convert("RGB")

def sheet(rows,path,size=(590,299)):
    w,h=size
    panel=Image.new("RGB",(w*len(rows[0]),(h+22)*len(rows)))
    labels=ImageDraw.Draw(panel)
    for y,row in enumerate(rows):
        for x,(label,img) in enumerate(row):
            panel.paste(img.resize(size,Image.Resampling.LANCZOS),(x*w,y*(h+22)+22))
            labels.text((x*w+7,y*(h+22)+4),label,fill="white")
    panel.save(path,quality=93)

def band(photo):
    return np.asarray(photo,dtype=np.float32)[90:325]@np.array([.2126,.7152,.0722],dtype=np.float32)

def streaks(values):
    # Bright compact features in the full-size T review band. A broad horizon
    # gradient cancels in this comparison against its local surround.
    low=cv2.GaussianBlur(values,(0,0),23)
    mask=(values>130)&(values-low>35)
    return int(mask.sum())

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("before",type=Path);p.add_argument("after",type=Path);p.add_argument("layers",type=Path)
    p.add_argument("output",type=Path)
    p.add_argument("--geometry",type=Path,help="completed optical-depth witness")
    args=p.parse_args()
    args.output.mkdir(exist_ok=True)
    def pair(case):
        return [(f"{case}    T",frame(args.before/case)),(f"{case}    U",frame(args.after/case))]
    sheet([pair(case) for case in CAMERAS],args.output/"summit-before-after.jpg")
    sheet([pair(case) for case in NEGATIVE],args.output/"summit-negative.jpg")
    # Native-size crops of the sea and the foot of a distant range.
    for case,box in [("east-m2",(550,465,1190,800)),("overview",(1180,330,1820,665))]:
        row=[(label,im.crop(box)) for label,im in pair(case)]
        sheet([row],args.output/(case+"-detail.jpg"),(640,335))
    data={};rows=[]
    for el in [-6,-4,-2]:
        original=frame(T/f"negative-final/{el}-full")
        clear=band(frame(T/f"negative-final/{el}-clear"))
        upper_off=band(frame(args.layers/f"{el}-upper-off"))
        lower_off=band(frame(args.layers/f"{el}-lower-off"))
        new=frame(args.layers/f"{el}-sea")
        no_beam=band(frame(args.layers/f"{el}-sea-no-beam"))
        old=band(original);after=band(new);bright=old>130
        data[str(el)]=dict(old_bright_pixels=int(bright.sum()),old_pixels_brighter_than_clear=int((old[bright]>clear[bright]+.1).sum()),
            upper_off_mae_vs_clear=float(np.abs(upper_off-clear).mean()),lower_off_mae_vs_full=float(np.abs(lower_off-old).mean()),
            old_high_contrast=streaks(old),new_high_contrast=streaks(after),
            old_p95=float(np.percentile(old,95)),new_p95=float(np.percentile(after,95)),
            new_no_beam_max=float(abs(after-no_beam).max()),new_no_beam_mean=float(abs(after-no_beam).mean()))
        rows.append([(f"{el} deg    T",original),(f"{el} deg    U",new)])
    sheet(rows,args.output/"old-set-upper-bank.jpg")
    (args.output/"upper-bank.json").write_text(json.dumps(data,indent=2)+"\n")
    if args.geometry:
        import matplotlib
        matplotlib.use("Agg")
        import matplotlib.pyplot as plt
        optical=args.geometry/"east-p25/run"
        with Image.open(optical/"capture/frame_000001.png") as photo:
            native=np.asarray(photo.convert("RGB")).copy()
        dist=np.fromfile(optical/"cloud-distance.r32","<f4").reshape(native.shape[:2])*.000025
        tr=np.fromfile(optical/"cloud-light.rgba16f","<f2").reshape(*native.shape[:2],4)[:,:,3]
        # Restrict each contour to opaque cloud, avoiding the geometry silhouette.
        cloud=(tr<.01).astype(np.uint8)
        interior=cv2.erode(cloud,np.ones((5,5),np.uint8))
        for limit,color in [(1,(243,140,60)),(2,(100,225,239))]:
            region=((dist<=limit)&(cloud!=0)).astype(np.uint8)
            edge=cv2.morphologyEx(region,cv2.MORPH_GRADIENT,np.ones((3,3),np.uint8))
            native[(edge*interior)>0]=color
        outline=Image.fromarray(native)
        ImageDraw.Draw(outline).text((35,35),"Opacity-weighted range    orange 1 km    cyan 2 km",fill="white")
        outline.save(args.output/"billows-by-distance.jpg",quality=92)
        profile=np.loadtxt(args.geometry/"tangent/run/horizon-profile.txt")
        fig,ax=plt.subplots(figsize=(6.5,3.1),layout="constrained")
        ax.plot(profile[:,0],profile[:,1],color="#29578a",label="Cloud plus dilute fringe")
        dense=args.geometry/"tangent-body/run/horizon-profile.txt"
        if dense.is_file():
            body=np.loadtxt(dense)
            ax.plot(body[:,0],body[:,1],color="#49834b",label="Dense cloud alone")
        ax.axvline(-.29762,color="#965b24",linestyle="--",label="Tangent to nominal top")
        ax.set(xlim=(-.44,.06),ylim=(-.03,1.03),xlabel="Ray elevation (degrees)",
               ylabel="Remaining transmittance",title="Tarn datum, 86 m above the nominal cloud top")
        ax.legend(loc="lower right",fontsize=8)
        fig.savefig(args.output/"curved-horizon.png",dpi=150)
        plt.close(fig)
if __name__=="__main__":
    main()
