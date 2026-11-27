"""Check that the picture-based phase comparison rejects a held or accelerated pose."""
import argparse

import numpy as np

from rt_stage_v_build import ART
from rt_stage_v_probe import label
from rt_stage_v_review import arm_span, phase_evidence, rgb
from rt_stage_v_shots import write


def run(source):
    folder=ART/label(source)
    frames=np.rint(np.linspace(10092,10356,24)).astype(int).tolist()
    values=[arm_span(rgb(folder/f"F{f}"/"capture/frame_000001.png")) for f in frames]
    time=np.array(frames)-frames[0]
    cases={}
    for speed in (0.,1.,2.5,10.):
        series=np.interp(time*speed,time,values)
        result=phase_evidence(frames,values,series)
        if result["resolvesRaise"]!=(speed==1.) or (speed and result["closestSpeed"]!=speed):
            raise AssertionError((speed,result))
        cases[str(speed)]=result
    write(folder/"phase-controls.json",dict(frames=frames,armSpanInScreenWidths=values,cases=cases))
    print("Authored timing accepted. Held, 2.5x and 10x picture curves rejected.")


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference",default="final-reference",nargs="?")
    run(parser.parse_args().reference)
