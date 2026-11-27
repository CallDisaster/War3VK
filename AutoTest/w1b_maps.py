"""Build and reopen the W1b threshold and G2 pitch maps without running Warcraft."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile

import numpy as np

from rt_stage_e2 import available, lease
from w1_build import ROOT, OUTPUT
from w1_maps import MAPS, S3, digest
from w1f_archive import checked_loadfile, survey_filename, verify_script_only

R2 = Path("D:/Video/GurreLieder_Cinema/claude/sonne_maps/r2")
DATA = R2.parent / "s3/ledgetest"
CLI = Path("D:/Apps/Audastra-Pre/bin/war3-map-cli.exe")
SANDBOX = Path("E:/Work/War3_AutoTestSandbox")
YDWE = Path("E:/Work/War3/YDWE1.32.13 - MemoryHack")
COUNTS = (16000, 16383, 16384, 16385, 16862, 20000, 21845, 21846, 23000, 24000)


def chunks(b):
    offset = 4
    while offset < len(b):
        tag, size = struct.unpack_from("<4sI", b, offset)
        start = offset+8
        if start+size > len(b):
            raise ValueError("truncated MDX chunk")
        yield tag, b[start:start+size]
        offset = start+size


def array(g, offset, tag, dtype, width):
    found, count = struct.unpack_from("<4sI", g, offset)
    if found != tag:
        raise ValueError(f"expected {tag!r}, found {found!r}")
    a = np.frombuffer(g, dtype, count*width, offset+8).reshape(count,width)
    return a, offset+8+a.nbytes


def pack(tag, values):
    return tag + struct.pack("<I", len(values)) + values.tobytes()


def variant(model, target):
    """8,000 unchanged source triangles. Split shared corners until the exact count."""
    sections = list(chunks(model))
    g, = [body for tag, body in sections if tag == b"GEOS"]
    if struct.unpack_from("<I", g)[0] != len(g):
        raise ValueError("expected the single-geoset whole control")
    p, off = array(g, 4, b"VRTX", "<f4", 3)
    n, off = array(g, off, b"NRMS", "<f4", 3)
    typ, off = array(g, off, b"PTYP", "<u4", 1)
    groups, off = array(g, off, b"PCNT", "<u4", 1)
    idx, off = array(g, off, b"PVTX", "<u2", 1)
    bones, off = array(g, off, b"GNDX", "u1", 1)
    uv_at = g.index(b"UVAS", off)
    uv, end = array(g, uv_at+8, b"UVBS", "<f4", 2)
    if (typ.tolist() != [[4]] or groups.tolist() != [[idx.size]] or end != len(g)
            or g[uv_at+4:uv_at+8] != struct.pack("<I",1) or not len(p)==len(n)==len(uv)==len(bones)):
        raise ValueError("unexpected input mesh")
    source = idx[:24000,0]
    originals, first, inverse = np.unique(source, return_index=True, return_inverse=True)
    if not len(originals) <= target <= len(source):
        raise ValueError("vertex count cannot be represented with this triangle set")
    repeated = np.ones(len(source), dtype=bool)
    repeated[first] = False
    split = np.flatnonzero(repeated)[:target-len(originals)]
    order = np.concatenate((originals, source[split]))
    inverse[split] = np.arange(len(originals),target)
    remap = inverse.astype("<u2")
    tex = uv[order].copy()
    # Make a split distinguishable to a full-vertex deduplicator. Only its UV
    # changes, by successive float32 ULPs. Identical P/N imply identical coverage.
    last_u = {}
    for new, old in enumerate(source[split], len(originals)):
        last_u[old] = np.nextafter(last_u.get(old, uv[old,0]), np.float32(0.5))
        tex[new,0] = last_u[old]
    if (len(np.unique(remap)) != target or not np.array_equal(p[order][remap], p[source])
            or not np.array_equal(n[order][remap], n[source])):
        raise ValueError("unreferenced vertices or changed triangle corners")
    max_uv = float(np.max(np.abs(tex[remap]-uv[source])))
    data = (pack(b"VRTX",p[order])+pack(b"NRMS",n[order])+pack(b"PTYP",typ)
            +pack(b"PCNT",np.array([len(remap)],dtype="<u4"))+pack(b"PVTX",remap)
            +pack(b"GNDX",bones[order])+g[off:uv_at+8]+pack(b"UVBS",tex))
    geo = struct.pack("<I", len(data)+4) + data
    buf = bytearray(b"MDLX")
    for tag, body in sections:
        if tag == b"GEOS":
            body = geo
        buf.extend(tag+struct.pack("<I",len(body))+body)
    return bytes(buf), dict(vertices=target, indices=len(remap), maxIndex=int(remap.max()),
                            triangles=len(remap)//3, maxUvDelta=max_uv,
                            cornersSha256=hashlib.sha256(p[order][remap].tobytes()).hexdigest())


def run(argv, log):
    available()
    with log.open("ab") as out:
        subprocess.run(argv, check=True, stdout=out, stderr=subprocess.STDOUT,
                       creationflags=subprocess.BELOW_NORMAL_PRIORITY_CLASS)


def threshold(stage, log):
    b = (DATA/"Sonne/S/s_whole.mdx").read_bytes()
    files, types, placements, counts = [], [], [], []
    for p in sorted((DATA/"Sonne/G2").glob("*.blp")):
        shutil.copyfile(p,stage/p.name)
        files.append(dict(source=p.name,archivePath="Sonne\\G2\\"+p.name))
    for k, count in enumerate(COUNTS):
        data, row = variant(b,count)
        key = f"w1v{count}"
        path = stage/(key+".mdx")
        path.write_bytes(data)
        name = "Sonne\\W1\\"+path.name
        files.append(dict(source=path.name,archivePath=name))
        types.append(dict(key=key,kind="doodad",name=f"W1 {count}",model=name,followGround=False))
        x, y = -3360+420*(k%4), 1300+460*(k//4)
        placements.append(dict(type=key,x=x,y=y,z=3100.,facing=0,scale=[1,1,1],variation=0))
        counts.append(dict(row,model=name,position=[x,y,3100],sha256=digest(path)))
    manifest = stage/"placements.json"
    manifest.write_text(json.dumps(dict(format="sonne-placements/v1",files=files,types=types,instances=placements)),encoding="utf-8")
    source = R2/"sonne_f2b.w3x"
    placed = stage/"placed.w3x"
    run([CLI,"map-edit-save",source,digest(source),"-",YDWE,SANDBOX,placed,"--placements",manifest],log)
    # Reuse the measured north-facing camera and repeat its Z correction after
    # the game has sampled the terrain. Use the same eye relative to every mesh.
    scene = (S3/"scene_sp.j").read_text(encoding="utf-8").split("function WarVKS3F3s",1)[0]
    for k in reversed(range(len(COUNTS))):
        label = str(COUNTS[k])+" vertices"
        x,y,_ = counts[k]["position"]
        following = f"    call TimerStart(GetExpiredTimer(), 6.0, false, function W1View{k+1})\n" if k+1<len(COUNTS) else ""
        scene += f"""function W1Show{k} takes nothing returns nothing
    call WarVKS3Show("{label}")
{following}endfunction
function W1Fix{k} takes nothing returns nothing
    call WarVKS3Fix(3098.42, "{label}")
    call TimerStart(GetExpiredTimer(), 1.0, false, function W1Show{k})
endfunction
function W1View{k} takes nothing returns nothing
    call WarVKS3Cam({x-78:.1f}, {y+45.6:.1f}, 1300.0, 200.0, 348.0, 90.0, 96.013, 300000.0, "{label}")
    call TimerStart(GetExpiredTimer(), 0.7, false, function W1Fix{k})
endfunction

"""
    scene += """function WarVKS3Start takes nothing returns nothing
    call FogEnable(false)
    call FogMaskEnable(false)
    call SetFloatGameState(GAME_STATE_TIME_OF_DAY, 12.0)
    call SetTimeOfDayScale(0.0)
    call Preloader("warvk:v1;camera.setLimits;r:300000;r:4")
    call W1View0()
endfunction
"""
    return placed, scene, dict(input=str(source), inputSha256=digest(source),
                               modelInputSha256=hashlib.sha256(b).hexdigest(), counts=counts)


def build(arm):
    available()
    MAPS.mkdir(exist_ok=True,parents=True)
    out = MAPS/survey_filename(arm)
    checked_loadfile(out.name,"0"*64)
    if arm=="g2-pitch-far":
        pitch_reference=MAPS/"w1-sonne-g2-pitch.w3x"
        if digest(pitch_reference)!="f969d29d7c40596dd7c9be94f0d2a348341405b8a4a6933fd060e252715ecd64":
            raise RuntimeError("expected the original, load-tested G2 pitch reference")
    receipt = out.with_suffix(".json")
    pending = receipt.with_suffix(".pending")
    if out.exists() and not receipt.exists() and pending.exists():
        saved = json.loads(pending.read_text(encoding="utf-8"))
        if digest(out) == saved["outputSha256"]:
            pending.replace(receipt)
    if out.exists() or receipt.exists():
        record = json.loads(receipt.read_text(encoding="utf-8"))
        if digest(out) != record["outputSha256"] or digest(Path(record["input"])) != record["inputSha256"]:
            raise RuntimeError(f"map differs from receipt: {out}")
        print("verified",out,record["outputSha256"])
        return
    with tempfile.TemporaryDirectory(prefix="w1b-",dir=OUTPUT) as tmp:
        stage = Path(tmp)
        log = MAPS/f"w1b-{arm}.log"
        options = []
        if arm == "threshold":
            source, scene, record = threshold(stage,log)
        elif arm == "threshold4-clear":
            from w1_game import THR4, THR4_SHA
            source = THR4
            if digest(source) != THR4_SHA:
                raise RuntimeError("unexpected thr4 source")
            scene = ""
            record = dict(input=str(source), inputSha256=THR4_SHA, firstCameraPitch=[335,325])
            options = ["-ClearLedge"]
        else:
            source = R2/"sonne_g2u.w3x"
            scene = (S3/"scene_g2n4.j").read_text(encoding="utf-8")
            if arm == "g2-pitch-far":
                call='    call Preloader("warvk:v1;camera.setLimits;r:300000;r:4")'
                if scene.count(call)!=1:
                    raise RuntimeError("expected exactly one camera setup in G2 pitch")
                scene=scene.replace(call,call+'\n    call Preloader("warvk:v1;doodad.setFarTypes;s:L04V,L04W,L04Y,L050")')
            record = dict(input=str(source), inputSha256=digest(source))
        (stage/"scene.j").write_text(scene,encoding="utf-8")
        run(["C:/Windows/SysWOW64/WindowsPowerShell/v1.0/powershell.exe","-NoProfile","-ExecutionPolicy","Bypass",
             "-File", ROOT/"AutoTest/w1b_map_script.ps1","-Stage",stage,"-Source",source,*options],log)
        candidate = stage/"candidate.w3x"
        record.update(outputSha256=digest(candidate), bytes=candidate.stat().st_size,
                      sceneSha256=digest(stage / ("final.j" if options else "scene.j")))
        if arm in ("threshold4-clear","g2-pitch-far"):
            # Both oracles were loaded in 1.27a. The .doo, .w3i, models and
            # every other unchanged member must still be identical on disk.
            reference=source if options else pitch_reference
            audit=verify_script_only(reference,candidate,(stage/"final.j").read_bytes())
            audit_path=MAPS/(out.stem+"-mpq.json")
            audit_path.write_text(json.dumps(audit,indent=2),encoding="utf-8")
            record.update(reference=str(reference),mpqAudit=str(audit_path),
                          loadfileArg=checked_loadfile(out.name,record["outputSha256"]))
        if options:
            original = (stage/"original.j").read_bytes()
            final = (stage/"final.j").read_bytes()
            if len(original) != len(final) or sum(a != b for a,b in zip(original,final)) != 1:
                raise RuntimeError("expected only the first camera pitch digit to change")
        pending.write_text(json.dumps(record,indent=2), encoding="utf-8")
        candidate.rename(out)
        pending.replace(receipt)
        print("built",out,record["outputSha256"])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("arms", nargs="+",choices=("threshold","g2-pitch","g2-pitch-far","threshold4-clear"))
    args = parser.parse_args()
    available()
    with lease("build"):
        for arm in args.arms:
            build(arm)
