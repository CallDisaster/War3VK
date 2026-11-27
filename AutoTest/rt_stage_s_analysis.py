"""Summarize exact UTC-independent fixture records and show the sulfate intervention in linear light."""
import argparse
from collections import defaultdict
from statistics import median
import numpy as np
from PIL import Image,ImageDraw
from rt_stage_s import ART, ANGLES, CASES, read, write, read_dome
from rt_stage_e2 import rows
from rt_stage_d import checked_name

RGB=np.array([[3.2406,-1.5372,-.4986],[-.9689,1.8758,.0415],[.0557,-.204,1.057]])

def rgb(x):return np.maximum(x@RGB.T,0)

def purple(root,index):
    d=[read_dome(root/(k+"-21"),index) for k in ("summit","volc")]
    az=(np.arange(256)+.5)/256*360-180
    el=(np.arange(160)+.5)/160*180-90
    mask=(np.abs(az[None,:])<40)&(el[:,None]>=10)&(el[:,None]<=40)
    region={}
    for name,xyz in zip(("background","raised"),d):
        r=rgb(xyz[mask]);r/=np.maximum(1e-12,r[:,1:2])
        out=dict(red_over_green=float(np.median(r[:,0])),blue_over_green=float(np.median(r[:,2])),
                 magenta_fraction=float(((r[:,0]>1)&(r[:,2]>1)).mean()))
        k=(np.abs(az)<5)[None,:]&(np.abs(el[:,None]-20)<1)
        a=xyz[k].mean(0)
        out['xy20']=(a[:2]/a.sum()).tolist()
        # Toward the sun, above the bright orange horizon band.
        k=(np.abs(az)<3)[None,:]&(np.abs(el[:,None]-35)<1)
        patch=rgb(xyz[k]).mean(0)
        out['rgb_over_green_35deg']=(patch/patch[1]).tolist()
        region[name]=out
    return region

def summarize(root,reference):
    comp=read(root/"comparison.json");result={}
    independent=reference/"reference.json"
    if independent.is_file():
        for key,val in read(independent).items():
            if key in comp:comp[key]['offline']=val
    for k,v in comp.items():
        if v["offline"]:v["lux_error_percent"]=100*(v["production"]["horizontal_lux"]/v["offline"]["lux"]-1)
    result["checks"]=comp
    result["purple"]={str(e):purple(root,i) for i,e in enumerate(ANGLES) if e in (-6,-4,-2)}
    reference_rows=[v for v in comp.values() if v.get("offline")]
    limits={
        "complete_sweep":set(comp)=={f"{k} {e}" for k in CASES for e in ANGLES},
        "sampling_p95_duv_below_0.0025":all(v["error"]["p95_duv"]<.0025 for v in comp.values()),
        "sampling_relative_Y_below_0.005":all(v["error"]["rel_abs_Y"]<.005 for v in comp.values()),
        "clear_lux_within_5_percent":all(abs(v["lux_error_percent"])<5 for v in reference_rows) if reference_rows else None,
    }
    band=result["purple"]["-4"]
    low,high=[band[k]["rgb_over_green_35deg"] for k in ("background","raised")]
    limits["sulfate_purple_band"]=low[0]<1<high[0] and high[2]>1
    result["regression_checks"]=dict(reference_rows=len(reference_rows),**limits)
    for count in (21,41):
        passes=defaultdict(list);cold={}
        for i,row in enumerate(rows(root/f"film-{count}"/"run/capture/rt_film_timing.jsonl")):
            for k,v in row["passes"].items():
                if k.startswith("spectral_") and v["calls"]:
                    if i==0:cold[k]=v["gpu_ms"]
                    elif v["gpu_ms"] is not None:passes[k].append(v["gpu_ms"])
        result["gpu_"+str(count)]={"cold_ms":cold,"steady_median_ms":{k:median(v) for k,v in passes.items()}}
    write(root/"summary.json",result)
    # Identical exposure and response for the physical AOD pair.
    imgs=[Image.open(root/(name+"-21")/"run/capture/frame_000002.png").convert("RGB") for name in ("summit","volc")]
    w,h=imgs[0].size;sheet=Image.new("RGB",(2*w,h+25),(24,24,26));draw=ImageDraw.Draw(sheet)
    for k,(img,label) in enumerate(zip(imgs,("AOD 0.005","AOD 0.060"))):
        sheet.paste(img,(k*w,25));draw.text((k*w+7,6),label,fill="white")
    sheet.save(root/"sulfate.jpg",quality=94)
    if any(v is False for v in limits.values()):
        raise ValueError("atmosphere regression: "+str(limits))
    return result

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("name")
    p.add_argument("--reference",default="author-358",help="Stage S independent reference receipt")
    x=p.parse_args();result=summarize(ART/checked_name(x.name),ART/checked_name(x.reference))
    print("cold/steady ms",result["gpu_21"],"purple",result["purple"])
