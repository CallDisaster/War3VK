"""Summarise Stage A captures. Exit 2 for invalid data. Missing reference stays unmeasured."""
import argparse
from collections import Counter, defaultdict
import json
import math
from pathlib import Path
import statistics
import sys

PASSES = ("frame", "camera_color", "mask_depth", "cascade_map", "cascade_receiver",
          "sky", "clouds", "grade", "readback_copy", "readback_wait", "png_encode_write",
          "png_publish_manifest", "scene_upload", "set_inclusive", "png_encode", "png_file_stream")
CPU_ONLY = {"readback_wait", "png_encode_write", "png_publish_manifest", "png_encode", "png_file_stream"}
GROUPS = {
    "materials": ("opaque_state", "alpha_test", "blend"),
    "dynamic": ("static_buffers", "dynamic_vb", "dynamic_ib", "both_dynamic"),
    "vb_history": ("first_seen", "revision_changed", "revision_seen_earlier_frame"),
    "ib_history": ("first_seen", "revision_changed", "revision_seen_earlier_frame"),
    "tagged": ("unit", "building", "doodad", "destructible", "other", "terrain"),
    "admitted": ("unit", "building", "doodad", "destructible", "other", "terrain"),
    "outcomes": ("caster", "dynamic_refusal", "layout_refusal", "range_refusal", "water"),
}
COLUMNS = ("draws", "triangles", "vertices", "declared_vb_bytes", "draw_ib_bytes")
DYNAMIC = {"walking_unit", "dying_unit", "animated_building", "attachment"}
NAMED = {"hero", "tree", "off_camera_blocker", "alpha_card"}
CASES = DYNAMIC | NAMED


def require(ok, message):
    if not ok:
        raise ValueError(message)


def jsonl(path):
    with path.open(encoding="utf-8-sig") as stream:
        for n, line in enumerate(stream, 1):
            try:
                yield json.loads(line)
            except ValueError as error:
                raise ValueError(f"{path}:{n}: {error}") from error


def stats(values):
    if not values:
        return None
    require(all(math.isfinite(x) and x >= 0 for x in values), "invalid timing")
    s = sorted(values)
    return dict(n=len(s), median=statistics.median(s), p95=s[math.ceil(.95*len(s))-1],
                p99=s[math.ceil(.99*len(s))-1])


def timing(directory):
    manifest = json.loads((directory/"capture_manifest.json").read_text("utf8"))
    records = list(jsonl(directory/"rt_film_timing.jsonl"))
    require(manifest["complete"] and records and len(records) == len(manifest["frames"]),
            "timings and completed capture length differ")
    frames = set()
    for row, picture in zip(records, manifest["frames"]):
        require(row["frame"] == picture["sourceFrame"] and abs(row["t"]-picture["t"]) < 1e-7
                and row["frame"] not in frames, "timing/PNG identity mismatch")
        frames.add(row["frame"])
        require((directory/picture["file"]).is_file(), "missing capture PNG")
        require(set(row["passes"]) == set(PASSES), "incomplete pass table")
        require(row["declined_draws"] == 0, "DXVK declined a film draw")
    table = {}
    for name in PASSES:
        samples = [row["passes"][name] for row in records]
        # Zero calls means the pass did not run. Report it as zero cost in the
        # per-view distribution, but never silently turn a missing query into 0.
        gpu = [x["gpu_ms"] for x in samples if x["gpu_ms"] is not None]
        table[name] = dict(calls=sum(x["calls"] for x in samples), cpu_ms=stats([x["cpu_ms"] for x in samples]),
                           gpu_ms=stats(gpu), missing_gpu=0 if name in CPU_ONLY else len(samples)-len(gpu))
    return dict(frames=len(records), passes=table, cold_load_ms=records[0]["load_ms"],
                view_interval_ms=stats([r["view_interval_ms"] for r in records if r["view_interval_ms"] is not None]),
                sampled_peak_local_committed_bytes=max(x["local_committed_bytes"] for x in records),
                missing_gpu=sum(x["missing_gpu"] for x in table.values()))


def compare(fixture, film):
    timing(fixture)
    timing(film)
    rows = {round(r["t"], 7): r for r in jsonl(film/"rt_film_timing.jsonl")}
    keys = ("pose_hash", "camera_hash", "placed", "triangles", "mask_triangles", "legacy_accepted")
    checked = 0
    for a in jsonl(fixture/"rt_film_timing.jsonl"):
        b = rows.get(round(a["t"], 7))
        require(b and a["placed"] > 0, "missing matching film time or empty fixture")
        for k in keys:
            require(a[k] == b[k], f"fixture differs at t={a['t']} field={k}: {a[k]} vs {b[k]}")
        checked += 1
    return {"matched_film_views": checked, "compared": keys}


def identity(row):
    return (row["map"], row["device"], row["frame"])


def accumulate_labels(trace, reference):
    """Independent reference and same-frame observed blocker-ID masks, on eligible receiver pixels.
    0 = no blocker; 65535 = ignore (reference only). Pixel equality includes the blocker identity.
    Each positive ID has a class and case list. 'outside' labels denote independently verified
    off-camera blockers. A map author may reuse an invariant PNG across a held-camera interval.
    """
    import numpy as np
    from PIL import Image
    evidence = list(jsonl(reference))
    seen = set()
    counts = defaultdict(Counter)
    cases, recovery = set(), set()
    ghost_frames = set()
    ghost_ids = defaultdict(set)
    missing_required = 0
    for item in evidence:
        key = identity(item)
        require(key in trace and key not in seen, f"missing or duplicate reference identity {key}")
        seen.add(key)
        row = trace[key]
        require(item["game_frame"] == row.get("game_frame") and item["game_frame"] is not None,
                "reference game frame differs")
        def mask(field):
            with Image.open(reference.parent / item[field]) as im:
                require(im.mode in ("I;16","I","L") and im.size == (row["width"],row["height"]),
                        f"invalid {field} ID mask/extent")
                return np.asarray(im, dtype=np.int32)
        ref, submitted, accepted = (mask(k) for k in ("reference","submitted","accepted"))
        valid = ref != 65535
        require(valid.any(), "empty reference domain")
        ids = np.union1d(np.unique(ref[valid]), np.union1d(np.unique(submitted[valid]),np.unique(accepted[valid])))
        for number in ids:
            if not number:
                continue
            label = item["labels"][str(number)]
            gold, sent, got = ref == number, submitted == number, accepted == number
            elig = int(np.count_nonzero(gold))
            values = Counter(eligible=elig, submitted=int(np.count_nonzero(gold & sent)),
                             accepted=int(np.count_nonzero(gold & got)),
                             wrong_or_missing=int(np.count_nonzero(gold & ~sent)),
                             ghost=int(np.count_nonzero(valid & ~gold & (sent|got))))
            if values["ghost"]:
                ghost_frames.add(key)
                ghost_ids[(key[0],key[1],int(number))].add(key[2])
            for group in {"all", label["class"], *label.get("cases", [])}:
                counts[group].update(values)
            if elig:
                cases.update(label.get("cases", []))
                cases.add(label["class"])
                if label.get("outside"):
                    counts["outside_camera"].update(values)
        if item.get("first_valid_after_fault"):
            recovery.add(bool(np.array_equal(submitted[valid], ref[valid]) and
                              np.array_equal(accepted[valid], ref[valid])))
        if "first_valid_after_fault" in item and item.get("first_valid_after_fault") and not row["has_shadow_frame"]:
            missing_required += 1
    # A missing/extra identity cannot be hidden by cherry-picking labelled scenes.
    cover_all = seen == set(trace)
    overall = counts["all"]
    ratio = lambda c: c["submitted"]/c["eligible"] if c["eligible"] else None
    failures = []
    for group, threshold in [("all",.99), *((c,.98) for c in sorted(DYNAMIC))]:
        share = ratio(counts[group])
        if share is not None and min(share, counts[group]["accepted"]/counts[group]["eligible"]) < threshold:
            failures.append(group)
    # Named controls use pixel-perfect masks over their declared control ROI.
    for group in sorted(NAMED):
        if (counts[group]["wrong_or_missing"] or counts[group]["ghost"] or
                counts[group]["accepted"] != counts[group]["eligible"]):
            failures.append(group)
    if False in recovery or missing_required:
        failures.append("first_valid_recovery")
    persistent=sum(any(frame+1 in frames for frame in frames) for frames in ghost_ids.values())
    if persistent:
        failures.append("persistent_ghost")
    # Withhold a pass even for a single unreviewed ghost.
    enough = (cover_all and len(seen)>=1000 and CASES <= cases and counts["outside_camera"]["eligible"]
              and recovery == {True} and not ghost_frames and overall["eligible"])
    return dict(decision="NO_GO" if failures else "COVERAGE_PASS" if enough else "UNDETERMINED",
                measured_frames=len(seen), failures=failures, missing_cases=sorted(CASES-cases),
                ghost_frames=len(ghost_frames), persistent_ghost_ids=persistent, first_valid_recovery=sorted(recovery),
                counts={k: dict(v, submitted_fraction=ratio(v)) for k,v in counts.items()})


def geometry(path, reference=None, window=0):
    frames, totals = {}, defaultdict(Counter)
    front=Counter()
    series=defaultdict(list)
    extents=Counter()
    target=None
    if window:
        observed=Counter((r["width"],r["height"]) for r in jsonl(path)
                         if "game_frame" in r and min(r["width"],r["height"])>0)
        if observed: target=observed.most_common(1)[0][0]
    material_states=defaultdict(Counter)
    material_evidence=Counter()
    all_1080p=True
    incomplete = 0
    for row in jsonl(path):
        if window and len(frames)==window:
            break
        if "incomplete_scene" in row:
            if frames or not window:
                incomplete += 1
            continue
        if window and not frames and ((row["width"],row["height"])!=target or "game_frame" not in row):
            continue
        k = identity(row)
        require(k not in frames, f"duplicate world frame {k}")
        frames[k] = {key:row.get(key) for key in ("width","height","game_frame","has_shadow_frame")}
        extents[f"{row['width']}x{row['height']}"]+=1
        all_1080p &= (row["width"],row["height"])==(1920,1080)
        for key in ("geometry_refs","bones_refs","declared","received","refused","omitted","poses","skinned","copied_bytes"):
            front[key]+=row[key]
        for key in ("interval_ms","command_bytes","x86_process_cpu_ms","host_process_cpu_ms"):
            if key in row: series[key].append(row[key])
        if "material_states" in row:
            for name,v in zip(("opaque","alpha_only","blend_only","alpha_and_blend"),row["material_states"],strict=True):
                material_states[name].update(dict(zip(COLUMNS,v,strict=True)))
            for name in ("annotated_material_draws","replay_material_disagreements"):
                material_evidence[name]+=row[name]
        for group,names in GROUPS.items():
            require(len(row[group]) == len(names), f"bad {group} width")
            for name,values in zip(names,row[group]):
                require(len(values)==len(COLUMNS) and all(type(v) is int and v>=0 for v in values),
                        f"bad {group} counters")
                totals[group, name].update(dict(zip(COLUMNS,values)))
    require(frames, "no measured world frames")
    sent = sum(totals["materials",n]["draws"] for n in GROUPS["materials"])
    tagged = sum(totals["tagged",n]["draws"] for n in GROUPS["tagged"])
    require(sent>=tagged, "more classified casters than submitted draws")
    outcome = accumulate_labels(frames,reference) if reference else dict(decision="UNDETERMINED", reason="no independent ID masks")
    if outcome["decision"]=="COVERAGE_PASS" and (len(extents)!=1 or incomplete):
        outcome["decision"]="UNDETERMINED"
    unknown=totals["materials","opaque_state"]+totals["materials","alpha_test"]+totals["materials","blend"]
    for name in GROUPS["tagged"]: unknown.subtract(totals["tagged",name])
    return dict(frames=len(frames), incomplete_scenes=incomplete, all_1080p=all_1080p, client_extents=dict(extents),
                material_states=dict(material_states), material_evidence=dict(material_evidence),
                untagged_geometry=dict(unknown), performance={k:stats(v) for k,v in series.items()},
                untagged_draws=sent-tagged, coverage=outcome,
                front=dict(front),
                census={g:{n:dict(totals[g,n]) for n in names} for g,names in GROUPS.items()})


def pictures(a,b):
    import hashlib
    from PIL import Image
    def capture(path):
        manifest=json.loads((path/"capture_manifest.json").read_text("utf8"))
        require(manifest["complete"], "unfinished pixel capture")
        return manifest["frames"]
    left,right=capture(a),capture(b)
    require(len(left)==len(right) and left, "different capture length")
    for x,y in zip(left,right):
        require(abs(x["t"]-y["t"])<1e-7, "different picture time")
        with Image.open(a/x["file"]) as first, Image.open(b/y["file"]) as second:
            require(first.size==second.size, "different picture extent")
            digest=lambda img:hashlib.sha256(img.convert("RGBA").tobytes()).digest()
            require(digest(first)==digest(second), f"picture differs at t={x['t']}")
    return dict(identical_before_ui_frames=len(left))

def pace(off,on):
    # Read the frozen front's existing per-frame histogram in BOTH arms, even
    # when the host observer is absent. Importing this function starts no run.
    from run_x64_phase52_ab_gate import frame_times
    def arm(path):
        receipt=json.loads(path.read_text("utf8"))
        require(receipt["ok"], f"probe failed: {path}")
        control=receipt["observer"]["controlPlane"]
        times=frame_times(control["framePaceSettled"],control["framePaceEnd"])
        require(times and times["frames"]>=1000 and all(times[k] is not None for k in ("p50Ms","p95Ms","p99Ms")),
                "incomplete 1000-frame product pacing window or percentile exceeds histogram range")
        return times
    left,right=arm(off),arm(on)
    return dict(baseline=left,candidate=right,
                delta_ms={k:right[k]-left[k] for k in ("p50Ms","p95Ms","p99Ms")},
                median_percent=100*(right["p50Ms"]/left["p50Ms"]-1),
                p99_percent=100*(right["p99Ms"]/left["p99Ms"]-1))

def main():
    p=argparse.ArgumentParser(description=__doc__)
    sub=p.add_subparsers(dest="cmd",required=True)
    for kind in ("timing","geometry","compare","pictures","pace"):
        q=sub.add_parser(kind)
        q.add_argument("input",type=Path)
        q.add_argument("--json",type=Path)
        if kind=="geometry":
            q.add_argument("--reference",type=Path)
            q.add_argument("--window",type=int,default=0,help="first N world frames at the recorded client extent")
        if kind in ("compare","pictures","pace"): q.add_argument("film",type=Path)
    args=p.parse_args()
    if args.cmd=="timing":
        report=timing(args.input)
        print("pass                     calls    CPU median/p95/p99 ms       GPU median/p95/p99 ms     missing GPU")
        for name, v in report["passes"].items():
            def fmt(x):
                return "n/a" if x is None else "/".join(f"{x[k]:.3f}" for k in ("median","p95","p99"))
            print(f"{name:23} {v['calls']:5} {fmt(v['cpu_ms']):>25} {fmt(v['gpu_ms']):>25} {v['missing_gpu']:5}")
    elif args.cmd in ("compare","pictures","pace"):
        report={"compare":compare,"pictures":pictures,"pace":pace}[args.cmd](args.input,args.film)
        print(json.dumps(report))
    else:
        require(args.window>=0,"invalid window size")
        report=geometry(args.input,args.reference,args.window)
        print("group / kind                               draws   triangles     vertices     VB bytes    IB bytes")
        for group,names in report["census"].items():
            for n,values in names.items():
                print(f"{group+'/'+n:40}", *(f"{values[k]:11}" for k in COLUMNS))
        print(json.dumps({k:v for k,v in report.items() if k!="census"}, indent=2))
    if args.json:
        args.json.write_text(json.dumps(report,indent=2)+"\n",encoding="utf8")
    if args.cmd=="timing":
        print(f"cold load {report['cold_load_ms']:.2f} ms, view intervals {report['view_interval_ms']}")
    return 0


if __name__=="__main__":
    try:
        sys.exit(main())
    except (OSError,ValueError,KeyError,TypeError) as error:
        sys.exit(f"invalid measurement: {error}")
