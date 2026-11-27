"""Stage E2 final-host controls; each fixture run gets its own GPU lease."""
from pathlib import Path
import argparse
import contextlib
from rt_stage_e2 import ART,LOCK,HOST,ACCEPTED,lease,read,write,make_shot,fixture
from rt_stage_e2_proof import shot,compare_terms
from rt_stage_e import compare_png
from rt_stage_d import checked_name


def final(prefix,host):
    summary={}
    for f in (1900,2700):
        for mode,settings,validate in (
            ("production",[],True),("point",["lighting.coverageSamples=1","lighting.reconstruction=0"],False),
            ("dense",["lighting.samples=2048"],False)):
            name=f"{prefix}-{mode}-{f}"
            shot(name,f,settings,host,True,validate,0 if mode=="dense" else 2)
        ref=ACCEPTED.parent.parent/"dense"/str(f)
        point=ART/f"{prefix}-point-{f}"/"run"
        prod=ART/f"{prefix}-production-{f}"/"run"
        dense=ART/f"{prefix}-dense-{f}"/"run"
        summary[f]=dict(point=compare_terms(point,ref),production=compare_terms(prod,dense))
        write(ART/(prefix+"-error.json"),summary)
    shot(prefix+"-matte",1900,[],host,True,True,2,"M")
    shot(prefix+"-reflection",2700,[],host,False,True,2,"B")
    repeat=shot(prefix+"-repeat",2700,[],host,False,False,2)
    a=ART/f"{prefix}-production-2700/run/capture/frame_000001.png"
    diff=compare_png(a,repeat/"capture/frame_000001.png")
    write(ART/(prefix+"-repeat.json"),diff)
    if diff["different"]:raise ValueError(diff)


def references(prefix,host):
    result={}
    for frame in (1900,2700):
        measured=ART/f"{prefix}-{frame}"/"run"
        if not (measured/"terms.npz").is_file():raise FileNotFoundError(measured)
        dense=shot(f"{prefix}-reference-{frame}",frame,["lighting.samples=2048"],host,True,False,0)
        result[frame]=compare_terms(measured,dense)
        write(ART/(prefix+"-reference-errors.json"),result)


def off(prefix,host):
    out=ART/prefix;out.mkdir()
    values={}
    for f in (1900,2700,3053,3480):
        # Four short off captures share one hold. Each process has a strict
        # 35-second timeout and checks the pause flag immediately beforehand.
        from rt_stage_e2 import available
        with lease("game"):
            for view in ("A","M"):
                key=str(f)+view
                cfg=make_shot(out/(key+"-cfg"),f,1,view,[],False,8)
                files=[]
                for label,exe in (("accepted",ACCEPTED),("new",host)):
                    dest=out/(key+"-"+label);dest.mkdir()
                    available()
                    fixture(LOCK,dest,cfg,host=exe,lit=False,measured=False,
                            timeout=35,lease=lambda _:contextlib.nullcontext())
                    files.append(dest/"capture/frame_000001.png")
                values[key]=compare_png(*files);write(out/"parity.json",values)
                if values[key]["different"]:raise ValueError(values[key])


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("mode",choices=("quality","off","references"));p.add_argument("prefix");p.add_argument("--host",type=Path,default=HOST)
    args=p.parse_args()
    {"quality":final,"off":off,"references":references}[args.mode](checked_name(args.prefix),args.host)
