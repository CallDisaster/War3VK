"""Verify one build with the final colour reconstruction. Only local measurement arms are serialized."""
import argparse
from rt_stage_e2 import ART,HOST,local_stream,read,write
from rt_stage_e2_window import window
from rt_stage_e2_archive import archive
from rt_stage_e2_proof import shot
from rt_stage_e2_preview import sheet
from rt_stage_d import checked_name
from rt_stage_e import compare_png
from pathlib import Path
import numpy as np

def main(prefix,host,reference_prefix):
    # Keep this group's local requests together. The shared game lock and
    # pause check are acquired independently for every fixture launch.
    with local_stream("game"):
        for scene,f,count,gain in (("day",3480,48,6),("night",1502,96,20)):
            name=prefix+"-"+scene
            window(name,f,count,1,["lighting.skyScale="+str(gain)],host,48)
        sheet(prefix+"-night",prefix+"-day",prefix+"-preview.jpg")
        for f in (1900,2700):
            name=prefix+"-"+str(f)
            raw=shot(name,f,[],host,True,True)
            rendered=shot(name+"-tile",f,[],host,False,True)
            diff=compare_png(raw/"capture/frame_000001.png",rendered/"capture/frame_000001.png")
            with np.load(raw/"terms.npz") as data:
                minimum={k:float(data[k].min()) for k in ("skyDiffuse","bounce")}
            write(ART/(name+"-resolve.json"),dict(tile_difference=diff,minimum=minimum))
            if diff["different"] or min(minimum.values())<0:raise RuntimeError("coverage resolve mismatch")
        shot(prefix+"-matte",1900,[],host,True,True,2,"M")
        shot(prefix+"-reflection",2700,[],host,False,True,2,"B")
    for scene,f,count in (("night",1502,96),("day",3480,48)):
        archive(prefix+"-"+scene,f,count,reference_prefix+"-"+scene,True)


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("prefix");p.add_argument("--host",type=Path,default=HOST)
    p.add_argument("--reference-prefix",default="yard")
    x=p.parse_args();main(checked_name(x.prefix),x.host,checked_name(x.reference_prefix))
