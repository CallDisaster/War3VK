"""No-game Stage E2 measurement groups. Each launch owns a bounded GPU lease."""
import os
import sys
from rt_stage_e2 import ART,ACCEPTED,HOST,available
from rt_stage_e2_window import window
from rt_stage_e2_proof import shot,errors

def main():
    job=sys.argv[1]
    candidate=ART/"coverage-bin"/HOST.name
    filter_host=ART/"filter-bin"/HOST.name
    if job=="proof":
        shot("production-1900",1900,[],candidate,True,True,8)
        shot("production-2700",2700,[],candidate,True,True,8)
        shot("production-3480",3480,[],candidate,False,True,8)
        shot("matte-2700",2700,[],candidate,True,True,2,"M")
        shot("reflection-2700",2700,[],candidate,False,True,2,"B")
    elif job=="accuracy":
        for f in (1900,2700):
            if not (ART/("point-"+str(f))/"status.json").exists():shot("point-"+str(f),f,["lighting.reconstruction=0"],ACCEPTED,True)
            if not (ART/("dense-"+str(f))/"status.json").exists():shot("dense-"+str(f),f,["lighting.samples=2048"],candidate,True,False,0)
            errors()
    elif job in ("single","coverage"):
        for scene,first,count,gain in (("night",1502,96,20),("day",3480,48,6)):
            settings=["lighting.skyScale="+str(gain)]
            if job=="coverage":
                window("cover-"+scene,first,count,1,settings,candidate,24)
            else:
                os.environ["WARVK_RT_FILTER_DEPTH_ONLY"]="1"
                try:window("split-"+scene,first,count,1,settings,filter_host,24)
                finally:os.environ.pop("WARVK_RT_FILTER_DEPTH_ONLY",None)
                window("gated-"+scene,first,count,1,settings,filter_host,24)
    else:raise ValueError(job)

if __name__=="__main__":main()
