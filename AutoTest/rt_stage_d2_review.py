"""Review measured D2 data and exercise the acceptance checks with failing controls."""
import argparse
import copy
import csv
import json
import numpy as np
from PIL import Image
from rt_stage_d2 import ART, PREVIEW, check_controls, png_hash, rows


def review_sun_track(data):
    # Regression tolerances for this recorded film timing. The 2554 cut changes
    # the set and pixel population, while the light reference spans the cut.
    frames = sorted(data)
    for first, last in zip(frames, frames[1:]):
        for field, limit in (("visible_fraction", .02), ("reference_r", .02), ("direct_mean", .00006)):
            if field == "direct_mean" and first < 2554 <= last:
                continue
            change = abs(float(data[last][field]) - float(data[first][field]))
            if not np.isfinite(change) or change > limit * (last - first):
                raise ValueError(f"{field} discontinuity at {last}")


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for arg,default in (("series","rise"),("pictures","pictures"),("cut","cut01"),("controls","physics"),("disc","disc01")):
        parser.add_argument("--"+arg, default=default)
    args=parser.parse_args()
    with (ART/args.series/"sun.csv").open() as f:
        data={int(r["frame"]):r for r in csv.DictReader(f)}
    expected=set(range(2530,3081,6))|set(range(2548,2601))|set(range(3040,3067))|{3080}
    if set(data)!=expected:raise ValueError("series is incomplete")
    refs=[float(data[f]["visible_fraction"]) for f in sorted(data)]
    if min(refs)<0 or max(refs)>1.00001 or any(not np.isfinite(x) for x in refs):
        raise ValueError("invalid visible aperture")
    review_sun_track(data)
    cut=rows(ART/args.cut/"direct.jsonl")
    if len(cut)!=14 or max(abs(a["sun_mean"]-b["sun_mean"]) for a,b in zip(cut,cut[1:]))>.00001:
        raise ValueError("first-light discontinuity under fixed camera")
    controls=json.loads((ART/args.controls/"controls.json").read_text())
    check_controls(controls)
    rejected=[]
    for name,key,value in (("low","fraction",1),("high","sun",0),("flat","sun",1),("fire","fire",0),("legacy_angle","sun",1),("renamed","owned",0),("partial","fraction",1)):
        bad=copy.deepcopy(controls)
        bad[name][key]=value
        try:check_controls(bad)
        except ValueError as e:rejected.append(str(e))
        else:raise ValueError("escaped negative control "+name)
    for frame, field in ((2554, "visible_fraction"), (2580, "reference_r"), (3053, "direct_mean")):
        bad = dict(data)
        bad[frame] = dict(data[frame])
        bad[frame][field] = float(bad[frame][field]) + .1
        try:
            review_sun_track(bad)
        except ValueError as error:
            rejected.append(str(error))
        else:
            raise ValueError("escaped discontinuity in " + field)
    ref=json.loads((ART/args.disc/"reference.json").read_text())
    if abs(ref["camera_visible"]-ref["shader_visible"])>.035:raise ValueError("wrong reference camera")
    folder=ART/args.pictures
    frames={}
    for frame in PREVIEW:
        old,new=[np.asarray(Image.open(folder/f"{frame}-{which}.png")).astype(int) for which in ("D","D2")]
        red=new[:,:,0]-old[:,:,0]
        recs=[rows(folder/f"{frame}-D2-{v}/capture/rt_film_timing.jsonl")[0] for v in ("M","B")]
        if any(recs[0][k]!=recs[1][k] for k in ("sun_disc_visible_fraction","sun_reference_radiance_rgb")):raise ValueError("camera-dependent light")
        if red.max()<=0:raise ValueError("no positive red pixels")
        frames[frame]=dict(red_increases=int((red>0).sum()),max_red=int(red.max()))
    if png_hash(folder/"2700-D2-M/capture/frame_000001.png")!=png_hash(folder/"2700-repeat/capture/frame_000001.png"):
        raise ValueError("2700 not identical")
    print(json.dumps(dict(frames=len(data),preview=frames,rejected_mutations=rejected,disc=ref),indent=2))


if __name__=="__main__":main()
