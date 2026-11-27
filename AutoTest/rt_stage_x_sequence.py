"""Fixture measurements of the moving sky and a wide panorama from one summit point."""
import argparse
import html
import statistics
from pathlib import Path

import cv2
import numpy as np
from rt_stage_x_views import ART,DATA,label,e,config,read,write,render,panel


def ramp(root,host):
    width,height=640,324
    fps,count=24,564
    movie=cv2.VideoWriter(str(root/"twilight.mp4"),cv2.VideoWriter_fourcc(*"mp4v"),fps,(width,height))
    if not movie.isOpened():raise RuntimeError("MP4 encoder unavailable")
    rows=[];panels=[]
    try:
        for start in range(0,count,48):
            stop=min(count,start+48)
            p=root/f"chunk-{start:03d}";p.mkdir()
            angles=[-21.+15*i/(count-1) for i in range(start,stop)]
            config(p,180,20,88,angles,meter=True,warmup=1)
            tl=read(p/"timeline.json")
            for i,t in enumerate(tl,start):
                t["stars"]=dict(localSiderealTimeHours=17.2+.64*i/(fps*15))
            write(p/"timeline.json",tl)
            render(p,host,(width,height))
            stats=e.rows(p/"capture/spectral.jsonl")[-len(angles):]
            paths=sorted((p/"capture").glob("frame_*.png"))
            for i,(path,r,z) in enumerate(zip(paths,stats,angles,strict=True),start):
                im=cv2.imread(str(path));movie.write(im)
                rows.append(dict(index=i,sun=z,lst=tl[i-start]["stars"]["localSiderealTimeHours"],
                                 ev=r["ev100"],meanLuma=float(np.mean(im,axis=(0,1))@[.0722,.7152,.2126]),
                                 meterLux=r["meter_lux"]))
                if i%72==0 or i==count-1:panels.append((path,f"{i/fps:.2f} s   Sun {z:.2f} deg"))
                else:path.unlink()
    finally:movie.release()
    panel([panels[i:i+3] for i in range(0,len(panels),3)],root/"strip.jpg",320)
    write(root/"exposure-series.json",rows)
    write(root/"continuity.json",dict(frames=len(rows),fps=fps,maximumSiderealDegPerSecond=.64,
        maxAdjacentEV=float(np.max(np.abs(np.diff([r["ev"] for r in rows])))),
        maxAdjacentMeanLuma=float(np.max(np.abs(np.diff([r["meanLuma"] for r in rows]))))))


def panorama(root,host):
    # Choose the closest optical axis from five overlapping perspective views.
    # Every tile uses the same lens, entrance pupil, atmosphere and exposure.
    w,h=1800,700
    lon,alt=np.meshgrid(np.radians(np.linspace(20,224,w)),np.radians(np.linspace(82,-15,h)))
    rays=np.stack([np.sin(lon)*np.cos(alt),np.cos(lon)*np.cos(alt),np.sin(alt)],axis=-1)
    best=np.full((h,w),-1.);img=np.zeros((h,w,3),dtype="uint8")
    for az in (30,76,122,168,214):
        p=root/f"bearing-{az}";p.mkdir()
        config(p,az,31,105,[-18],stars=dict(localSiderealTimeHours=17.6))
        frame=cv2.imread(str(render(p,host,(1240,840))))
        a,b=np.radians([az,31]);fx=840/(2*np.tan(np.radians(52.5)))
        f=np.array([np.sin(a)*np.cos(b),np.cos(a)*np.cos(b),np.sin(b)])
        right=[np.cos(a),-np.sin(a),0];up=np.cross(right,f)
        d=rays@f
        px=(620+fx*(rays@right)/np.maximum(d,1e-8)).astype("f4")
        py=(420-fx*(rays@up)/np.maximum(d,1e-8)).astype("f4")
        mask=(d>best)&(px>=0)&(px<1239)&(py>=0)&(py<839)
        img[mask]=cv2.remap(frame,px,py,cv2.INTER_LINEAR)[mask];best[mask]=d[mask]
    if np.min(best)<0:raise ValueError("incomplete panorama coverage")
    cv2.imwrite(str(root/"summit-panorama.jpg"),img,[cv2.IMWRITE_JPEG_QUALITY,96])
    ref=(DATA/"reference/sanencuo_reference.webp").as_uri()
    (root/"private-panorama.html").write_text('<meta charset=utf-8><title>Sonne / 三嗯措</title><body style="margin:0;background:#111;color:white"><div style="display:flex;align-items:center"><img style="width:50%" src="'+html.escape(ref)+'"><img style="width:50%" src="summit-panorama.jpg"></div>Private reference (local original) &nbsp; / &nbsp; Sonne, bearings 20 to 224 degrees',encoding="utf-8")


def cost(root,host):
    config(root,180,20,88,np.linspace(-18,-17.91,10).tolist(),warmup=3)
    render(root,host)
    rows=e.rows(root/"capture/rt_film_timing.jsonl")[2:]
    times={k:dict(cpuMedianMs=statistics.median(r["passes"][k]["cpu_ms"] for r in rows),
           gpuMedianMs=statistics.median(r["passes"][k]["gpu_ms"] for r in rows)
              if all(r["passes"][k]["gpu_ms"] is not None for r in rows) else None)
           for k in rows[0]["passes"] if rows[0]["passes"][k]["calls"]}
    write(root/"cost.json",dict(frames=len(rows),width=1902,height=963,passes=times,
          medianViewMs=statistics.median(r["view_interval_ms"] for r in rows)))

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("action",choices=["ramp","panorama","cost"])
    p.add_argument("name");p.add_argument("--host",type=Path,default=e.HOST)
    a=p.parse_args();root=ART/label(a.name);root.mkdir()
    {"ramp":ramp,"panorama":panorama,"cost":cost}[a.action](root,a.host.resolve())

