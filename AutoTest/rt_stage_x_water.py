"""Native water evidence with identical geography, changing only the sidereal hour."""
import argparse
from pathlib import Path
import numpy as np
from PIL import Image
from rt_stage_x_views import ART,label,config,write,panel,e
from rt_stage_x_camera import fixture

def run(name,host,validation=False):
    root=ART/label(name);root.mkdir()
    photos=[]
    for title,sidereal in [("core",17.6),("rotated",23.6),("repeat",17.6)]:
        p=root/title;p.mkdir()
        cfg=config(p,180,-10,76,[-18],eye=(-3050,1945,1995),stars=dict(localSiderealTimeHours=sidereal),
                   scene=False,clouds=False,warmup=1)
        fixture(host,"--rt-catalog-water-fixture",p,cfg,validation=validation)
        photos.append(p/"capture/frame_000001.png")
    a,b,again=[np.array(Image.open(path).convert("RGB")).astype(float) for path in photos]
    # Inside the native plane; the fixture bed below it has constant black RGB.
    roi=np.s_[580:760,820:1080,:]
    residual=np.max(np.abs(a[roi]-b[roi]),axis=2)
    repeated=int(np.count_nonzero(np.any(a!=again,axis=2)))
    write(root/"native.json",dict(repeatDifferentPixels=repeated,roi=[820,580,1080,760],pixels=residual.size,
          changed=int(np.count_nonzero(residual)),meanMaxChannel=float(np.mean(residual))))
    if repeated:raise ValueError("repeat at the same sample time changed")
    if np.count_nonzero(residual)<200:raise ValueError("no measurable native reflection")
    panel([[(photos[0],"Native water, LST 17.60 h"),(photos[1],"Same draw, LST 23.60 h")]],root/"native-water.jpg")
if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("name");p.add_argument("--host",type=Path,default=e.HOST)
    p.add_argument("--validation",action="store_true")
    a=p.parse_args();run(a.name,a.host.resolve(),a.validation)

