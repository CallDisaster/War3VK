"""Package W1 or run one existing Sonne arm / Echo copy on the restricted test desktop."""
import argparse
from collections import Counter
from ctypes import c_float
import json
import os
from pathlib import Path
import re
import secrets
import shutil
import struct
import subprocess
import sys

from rt_stage_e2 import available, lease
from w1_build import ROOT, BUILD, OUTPUT
from w1_maps import MAPS, digest
from w1f_archive import survey_filename, checked_loadfile

GC = ROOT / "AutoTest/artifacts/x64-tear-20261118/pkgs/gC"
SCRATCH = Path("D:/tmp/AppData/Administrator/Local/Temp/claude/a66d1abe2490ff62/"
               "0261171f-6707-49c0-8309-6ba7b932d19e/scratchpad/storm_exp")
SANDBOX = Path("E:/Work/War3_AutoTestSandbox")
THRESHOLD = Path("D:/Video/GurreLieder_Cinema/claude/sonne_maps/s3/maps_archive/sonne_thr3.w3x")
THRESHOLD_SHA = "7195c9debccaafcce5d8edd610e2875a05ec659f8f66ec0237e59c4a2f15c12c"
THR4 = THRESHOLD.with_name("sonne_thr4.w3x")
THR4_SHA = "65f54230e92536760012999a6a1e818342d84d8f9adf58b65b0e32f90b4bd31d"
THRESHOLD_ARMS = ("threshold", "threshold4", "threshold4-clear")
MAP_FOLDER = ROOT / "AutoTest/artifacts/v122_visual_api_20260914/warvk-sonne-20261126"
SONNE = {
    "sthr4": ("sonne_thr4.w3x", THR4_SHA),
    "sthr5": ("sonne_thr5.w3x", "f52db7923ccc8c3ab89588ea759c3fa228acfcf251d9ae653f316e737c598d72"),
    "sg3n4": ("sonne_g3n4.w3x", "4293f89e70682e3a03aa83bbd80f55fd32b39cdc0d320602e4bda7db4d21ad98"),
    "sg4n4": ("sonne_g4n4.w3x", "a1bf2bc2dc4b2a7cdd3097ce1a516dd61b3c568c99f755de54278062be29ed14"),
}
PITCH_ARMS = ("g2-pitch","g2-pitch-far")
REVIEWED_PITCH = {
    "g2-pitch": ("sonne_g2n4b.w3x", "9634815378a8f754584debf56d696e08f69ef09455df3d456416125c47ca6ee8"),
    "g2-pitch-far": ("sonne_g2n4far.w3x", "6e99fbd1d8b34bad548e62c10dc9ad501dc0a779a405c5122cd551f2d003b191"),
}
SURVEYS = ("stock", "4", "10", "25", "highz", "line", "line-wide", *PITCH_ARMS, *THRESHOLD_ARMS, *SONNE)
RECORD_STRIDE = 0x188
TYPE_OFFSET = 4


def launch_plan(arm, token, reviewed_pitch=False):
    if not re.fullmatch(r"[0-9a-f]{12}", token):
        raise ValueError("invalid W1 run identifier")
    tag = "-w1-" + token
    key = "w1" + arm
    name = f"va-auto-{key}-laa-r1{tag}"
    source = MAPS / ("w1-echo.w3x" if arm == "echo" else survey_filename(arm))
    if reviewed_pitch:
        source = MAP_FOLDER / REVIEWED_PITCH[arm][0]
    if arm in SONNE:
        filename,_ = SONNE[arm]
        source = MAP_FOLDER / filename
        if not source.exists():
            source = THR4.parent / filename
    if arm == "threshold":
        source = THRESHOLD
    elif arm == "threshold4":
        source = THR4
    return dict(arm=arm, key=key, map=str(source), run=name,
                serverReceipt=str(OUTPUT / "runs" / ("desktop"+tag) / "receipt.json"),
                runnerReceipt=str(OUTPUT / "runs" / name / "receipt.json"),
                argv=["run_va", "--arm", "auto", "--map", key, "--exe", "laa", "--round", "1", "--tag="+tag])


def prepared_meshes(reader, node, formats):
    """Read the inputs of 1375C0 -> 13A710 -> 138EE0, without calling the game."""
    count = reader.u32(node+0x0c)
    parts, infos = reader.u32(node+0x10), reader.u32(node+0x30)
    if count is None or count > 64 or not parts or not infos:
        return None
    rows = []
    for i in range(count):
        part = reader.u32(parts+4*i)
        mesh = reader.u32(part+12) if part else None
        if not mesh:
            return None
        index = reader.u32(mesh+0x108)
        info = reader.u32(infos+4*index) if index is not None and index < 256 else None
        if not info:
            return None
        layers, states = reader.u32(info+12), reader.u32(info+16)
        if layers is None or layers > 32 or not states:
            return None
        layout = []
        for j in range(layers):
            fmt = reader.u32(states+36*j)
            if fmt is None or fmt >= len(formats):
                return None
            fvf, stride = formats[fmt]
            layout.append(dict(format=fmt, fvf=hex(fvf), stride=stride,
                               blendMode=reader.u32(states+36*j+0x18)))
        primitive_count = reader.u32(mesh+0xc8)
        primitive_ptr = reader.u32(mesh+0xcc)
        slices = None
        if primitive_ptr and primitive_count and primitive_count <= 256:
            raw = reader.read(primitive_ptr,8*primitive_count)
            if raw is not None:
                slices = [dict(topology=t,indices=n) for t,n in struct.iter_unpack("<II",raw)]
        binding = reader.u32(mesh+0x11c)
        bindings, num_bindings = reader.u32(node+0x20), reader.u32(node+0x1c)
        alpha = (reader.read(bindings+16*binding+3,1) if bindings and binding is not None
                 and num_bindings is not None and binding < num_bindings else None)
        rows.append(dict(part=i, partAddress=hex(part), mesh=hex(mesh), materialSlot=index,
                         binding=binding, bindingAlpha=alpha[0] if alpha else None,
                         positionStream=reader.u32(mesh+0x10), vertices=reader.u32(mesh+12),
                         indices=reader.u32(mesh+0xdc), matrixGroups=reader.u32(mesh+0xf0),
                         primitives=slices, meshFlag=reader.u32(mesh+0x104),
                         layers=layout, skipped=reader.u32(part+16)))
    return rows


def queued_parts(reader, game, rows):
    # The opaque queue built at 137680..137719 stores the actual renderable
    # part pointer and layer. A sampled entry proves queueing only.
    count = reader.u32(game+0xbc6bac)
    ptr = reader.u32(game+0xbc6bb0)
    if not rows or count is None or count > 32768 or (count and not ptr):
        return
    entries = reader.read(ptr,20*count) if count else b""
    if entries is None or count != reader.u32(game+0xbc6bac) or ptr != reader.u32(game+0xbc6bb0):
        return
    by_part = {int(row["partAddress"],16):row for row in rows}
    for row in rows:
        row["opaqueQueueLayers"] = []
    for part, _, layer, _, _ in struct.iter_unpack("<5I",entries):
        if part in by_part:
            by_part[part]["opaqueQueueLayers"].append(layer)


def match_vertex_upload(reader, game, rows):
    # 0EEAB5..0EEAC9 publishes the current prepared streams even on a Lock
    # failure. Only attribute the sample when both position and count match.
    last = reader.read(game+0xbc5ea0,8)
    if not last or not rows:
        return
    vertices, stream = struct.unpack("<II",last)
    if not stream:
        return
    for row in rows:
        if row["vertices"] == vertices and row["positionStream"] == stream:
            row["observedDynamicUpload"] = True


def doodad_candidates(reader, game, arm=None):
    """Snapshot the named map assets at the native submit-list boundary."""
    if not game:
        return {"ready": False}
    owner = reader.u32(game + 0xbee15c)
    if not owner or reader.u32(owner) != game + 0xa59c7c:
        return {"ready": False}
    def headers():
        return tuple(reader.u32(owner + offset) for offset in (0x10, 0x14, 0x40, 0x44, 0x9c, 0xa4))
    before = headers()
    count, models, active, indices, suppressed, generation = before
    if None in before or not models or not 0 < count <= 8192 or not 0 <= active <= count:
        return {"ready": False}
    records = reader.read(models, count * RECORD_STRIDE)
    members = reader.read(indices, 4 * active) if active else b""
    after_records = headers()
    if records is None or after_records[:2] != before[:2] or after_records[-1] != generation:
        return {"ready": False, "changing": True}
    selected = None
    multiplicity = Counter()
    if members is not None and after_records[2:4] == before[2:4]:
        multiplicity.update(struct.unpack(f"<{active}I", members))
        entries = set(multiplicity)
        if all(i < count for i in entries):
            selected = entries
    model_names = {"L04V":"far_01", "L04W":"far_02", "L04Y":"far_04", "L050":"far_06"}
    geometry_types = {"L059":"statue_0000", "L0WT":"g2_ledge"} if arm in PITCH_ARMS else {}
    if arm in THRESHOLD_ARMS:
        geometry_types = dict(zip("L0T9 L0TA L0TB L0TC L0TD L0TE L0TF L0TG L0TH L0TI".split(),
                                  ("v16000","v16383","v16384","v16385","v16862","v20000",
                                   "v21845","v21846","v23000","v24000")))
        geometry_types["L01E"] = "near_099_100"
        model_names = {}
    model_names.update(geometry_types)
    formats = []
    if geometry_types:
        fvfs, strides = reader.read(game+0xb66ca0,24), reader.read(game+0xb665cc,24)
        if fvfs and strides:
            formats = list(zip(struct.unpack("<6I",fvfs),struct.unpack("<6I",strides)))
    # 756943 -> 04D490 reads the first four .doo bytes with a plain DWORD
    # load/store. Build copies that key to entry+4. Preserve file byte order.
    ids = {tag.encode("ascii"): tag for tag in model_names}
    counts = Counter()
    first = []
    matched = {}
    for i in range(count):
        offset = i * RECORD_STRIDE
        type_id = bytes(records[offset+TYPE_OFFSET:offset+TYPE_OFFSET+4])
        label = type_id.decode("ascii") if all(32 <= x < 127 for x in type_id) else "hex:"+type_id.hex()
        counts[label] += 1
        if i < 16:
            first.append(dict(index=i, address=hex(models+offset+TYPE_OFFSET), bytes=type_id.hex(),
                              fileOrder=label, reversedBytes=type_id[::-1].hex(),
                              littleEndian=f"0x{int.from_bytes(type_id,'little'):08x}",
                              bigEndian=f"0x{int.from_bytes(type_id,'big'):08x}",
                              creation=struct.unpack_from("<I",records,offset+0x158)[0]))
        if type_id in ids:
            flags, = struct.unpack_from("<I", records, offset + 0x84)
            model, = struct.unpack_from("<I", records, offset + 0x58)
            matched[i] = dict(index=i, type=ids[type_id], model=model_names[ids[type_id]],
                              creation=struct.unpack_from("<I",records,offset+0x158)[0],
                              position=struct.unpack_from("<3f", records, offset+12),
                              localMax=struct.unpack_from("<3f", records, offset+0x68),
                              localMin=struct.unpack_from("<3f", records, offset+0x74),
                              inList=(i in selected) if selected is not None else None,
                              listedCount=multiplicity[i] if selected is not None else None,
                              primaryModel=bool(model), group=(flags >> 10) & 1,
                              scanTouched=bool(flags & 0x100), scanAccepted=bool(flags & 1))
            if arm in PITCH_ARMS and matched[i]["model"].startswith("far_"):
                scale=struct.unpack_from("<3f",records,offset+0x1c)
                factor=struct.unpack_from("<f",records,offset+0x60)[0]
                matched[i]["worldBounds"]=doodad_bounds(matched[i],scale,factor)
            if ids[type_id] in geometry_types:
                matched[i]["preparedMeshes"] = prepared_meshes(reader,model,formats) if model and formats else None
                if type_id in (b"L059", b"L01E"):
                    queued_parts(reader,game,matched[i]["preparedMeshes"])
                    match_vertex_upload(reader,game,matched[i]["preparedMeshes"])
                if type_id == b"L059":
                    # 75AC75..75AC90 submits active attached model nodes too.
                    n, children = struct.unpack_from("<II", records, offset+0x160)
                    attached = reader.read(children,n*0x5c) if 0 < n <= 64 and children else None
                    matched[i]["attachedModels"] = [] if not n or attached is not None else None
                    if attached is not None:
                        for j in range(n):
                            live, child = struct.unpack_from("<II",attached,j*0x5c)
                            if live and child:
                                matched[i]["attachedModels"].append(dict(slot=j,node=hex(child),
                                        preparedMeshes=prepared_meshes(reader,child,formats)))
    region, visible_cells, grid_status = survey_grid(reader, owner, count, matched)
    if region is not None:
        for item in matched.values():
            if "worldBounds" in item:
                item["ownBoundsGate"]=box_gate(*item["worldBounds"],region)
    final = headers()
    if final[:2] != before[:2] or final[-1] != generation:
        return {"ready":False, "changing":True}
    return dict(ready=True, generation=generation, models=count, listed=active,
                loadSuppressed=bool(suppressed), region=region, gridStatus=grid_status,
                layout=dict(owner=hex(owner), countOffset=0x10, recordsOffset=0x14,
                            records=hex(models), stride=RECORD_STRIDE, typeOffset=TYPE_OFFSET),
                typeCounts=dict(sorted(counts.items())), firstTypes=first,
                visibleTerrainCellsInScan=visible_cells, matches=list(matched.values()))


def survey_grid(reader, owner, count, matched):
    grid = reader.read(owner+0x54, 0x20)
    terrain = reader.u32(owner+0x94)
    if not terrain or not grid:
        return None, None, "no terrain/grid"
    cells, _, nx, ny, ymin, xmin, ymax, xmax = struct.unpack("<8I", grid)
    serial = reader.u32(terrain+0x940)
    descriptor = reader.read(terrain+0x838, 0x100)
    if serial is None or descriptor is None or serial != reader.u32(terrain+0x940):
        return None, None, "unreadable region"
    region = dict(serial=serial, bounds=struct.unpack_from("<6f", descriptor),
                  planes=list(struct.iter_unpack("<4f", descriptor[0x58:0xb8])),
                  scan=[xmin,ymin,xmax,ymax], grid=[nx,ny])
    sectors = reader.u32(terrain+0x104)
    width, height = reader.u32(terrain+0xb4), reader.u32(terrain+0xb8)
    if not all((cells, sectors, width, height)):
        return region, None, "no cell arrays"
    # 75DEAC and 75DECD independently compute the row strides.
    sx, sy = (width+3)//4, (height+3)//4
    region["sectorGrid"] = [sx,sy]
    if not (xmin <= xmax < min(nx,sx) and ymin <= ymax < min(ny,sy)
            and max(nx*ny,sx*sy) <= 16384):
        return region, None, "empty or invalid scan bounds"
    directory = reader.read(cells, nx*ny*16)
    sectors_data = reader.read(sectors, sx*sy*0x94)
    if directory is None or sectors_data is None:
        return region, None, "unreadable cell arrays"
    evidence = {i:dict(scannedCells=0,scannedTerrainVisibleCells=0,sectorGates={}) for i in matched}
    visible_cells = 0
    for y in range(ymin,ymax+1):
        for x in range(xmin,xmax+1):
            off = (y*sx+x)*0x94
            visible = sectors_data[off+0x4e] & 1
            visible_cells += visible
            n, ptr = struct.unpack_from("<II",directory,(y*nx+x)*16+4)
            if not n:
                continue
            members = reader.read(ptr,4*n) if ptr and n <= count else None
            if members is None:
                return region, None, "unreadable cell members"
            for i, in struct.iter_unpack("<I",members):
                if i in evidence:
                    e = evidence[i]
                    e["scannedCells"] += 1
                    e["scannedTerrainVisibleCells"] += visible
                    gate = sector_gate(struct.unpack_from("<4f",sectors_data,off+0x38),region)
                    key = f"{gate}:bit{visible}"
                    e["sectorGates"][key] = e["sectorGates"].get(key,0)+1
    if serial != reader.u32(terrain+0x940) or grid != reader.read(owner+0x54,0x20):
        return region, None, "region changed during cell scan"
    for i, value in evidence.items():
        matched[i].update(value)
    return region, visible_cells, "ok"


def doodad_bounds(item,scale,factor):
    # Slot 82 at 753A00 uses 7535A0's three scales then widens the
    # shorter horizontal axis. Reproduce it from the sampled native record.
    f=lambda v:c_float(v).value
    lo,hi=item["localMin"],item["localMax"]
    gain=[f(v*factor) for v in scale]
    dx,dy=f(hi[0]-lo[0]),f(hi[1]-lo[1])
    epsilon=f(0.1)  # 1.27a .rdata at 6F96FC34
    if dx>dy>epsilon:
        gain[1]=f(gain[1]*f(dx/dy))
    elif dy>dx>epsilon:
        gain[0]=f(gain[0]*f(dy/dx))
    return [[f(f(p*g)+pos) for p,g,pos in zip(end,gain,item["position"])] for end in (lo,hi)]


def sector_gate(sector, region):
    # 726430 builds this padded terrain box.
    x, y, zmin, zmax = sector
    return box_gate((x-128.,y-128.,zmin),(x+640.,y+640.,zmax),region)


def box_gate(lower,upper,region):
    # 6EFEF0 rejects non-overlap in XY; 6EFF30 selects a corner per plane.
    bounds = region["bounds"]
    if any(upper[i] <= bounds[i] or bounds[i+3] <= lower[i] for i in (0,1)):
        return "xy"
    for i, (a,b,c,d) in enumerate(region["planes"]):
        x,y,z = (c_float(v*(hi if v < 0 else lo)).value for v,lo,hi in zip((a,b,c),lower,upper))
        dot = c_float(c_float(c_float(y+x).value+z).value+d).value
        # 6EFF92 tests the sign bit, including the sign of zero.
        if not struct.pack("<f",dot)[3] & 0x80:
            return f"plane{i}"
    return "pass"


def read_placed_types(source, sha):
    """Independently enumerate war3map.doo, bound to the exact opened map."""
    cli = Path("D:/Apps/Audastra-Pre/bin/war3-map-cli.exe")
    counts, first = Counter(), []
    start = 0
    while True:
        page = json.loads(subprocess.check_output([cli, "map-data-query", source, sha,
                                                   "doodads", str(start), "128"]))
        rows = page["rows"]
        for row in rows:
            if row["form"] == "normal-doodad":
                code = bytes.fromhex(row["rawcode_hex"]).decode("ascii")
                counts[code] += 1
                if len(first) < 16:
                    first.append([code, row["creation_number"]])
        start += len(rows)
        if start == int(page["member"]["record_count"]):
            return dict(mapSha256=sha, typeCounts=dict(sorted(counts.items())), first=first)
        if not rows:
            raise RuntimeError("short war3map.doo read")


def check_census(samples, archive, arm, wide=None):
    expected = Counter(archive["typeCounts"])
    ready = [s["doodads"] for s in samples if s.get("doodads", {}).get("ready")]
    best = min(ready, key=lambda s: sum((expected-Counter(s["typeCounts"])).values())
               + sum((Counter(s["typeCounts"])-expected).values()), default={})
    actual = Counter(best.get("typeCounts", {}))
    targets = ({"L04V", "L04W", "L04Y", "L050", "L059", "L0WT"} if arm in PITCH_ARMS
               else set("L01E L0T9 L0TA L0TB L0TC L0TD L0TE L0TF L0TG L0TH L0TI".split()))
    witnessed = {m["type"] for s in ready for m in s["matches"]}
    prepared = {m["type"] for s in ready for m in s["matches"] if m.get("preparedMeshes")}
    required_meshes = {"L059"} if arm in PITCH_ARMS else targets
    observed = {tuple(s.get("allocationSites",[])) for s in samples if s.get("doodads",{}).get("ready")}
    want = 98304 if wide == "on" else 49152
    mode_matches = wide is None or observed == {(want,want)}
    # Both static test maps have a known population. A wrong count for an
    # unrelated type must surface even if every target was found.
    complete = (mode_matches and actual == expected and all(expected[t] > 0 for t in targets)
                and targets <= witnessed and required_meshes <= prepared
                and any(s.get("gridStatus") == "ok" and s["region"] for s in ready))
    first = [[r["fileOrder"],r["creation"]] for r in best.get("firstTypes",[])]
    statue = {}
    for s in ready:
        for m in s["matches"]:
            if m["type"] != "L059":
                continue
            for mesh in m.get("preparedMeshes") or []:
                if "mesh" not in mesh:
                    continue
                key = (m["creation"],mesh["part"],mesh["mesh"])
                if key not in statue:
                    statue[key] = dict(creation=m["creation"],prepared=mesh, listedSamples=0,
                                       queuedSamples=0, dynamicUploadSamples=0)
                row = statue[key]
                row["listedSamples"] += int(m["inList"] is True)
                row["queuedSamples"] += bool(mesh.get("opaqueQueueLayers"))
                row["dynamicUploadSamples"] += bool(mesh.get("observedDynamicUpload"))
    return dict(complete=complete, readySamples=len(ready), archiveInstances=sum(expected.values()),
                runtimeInstances=sum(actual.values()), first16InArchiveOrder=first==archive.get("first"),
                statueParts=list(statue.values()), missing=dict(expected-actual),
                extra=dict(actual-expected), missingTargets=sorted(targets-witnessed),
                missingPrepared=sorted(required_meshes-prepared), allocationModeMatches=mode_matches)


def package():
    available()
    dll = BUILD / "src/d3d9/d3d9.dll"
    identity = digest(dll)
    target = OUTPUT / "packages" / identity[:16]
    if not target.exists():
        shutil.copytree(GC / "WarVK", target / "WarVK")
        shutil.copyfile(dll, target / "d3d9.dll")
    for base in (GC / "WarVK",):
        for src in base.rglob("*"):
            if src.is_file() and digest(src) != digest(target / "WarVK" / src.relative_to(base)):
                raise RuntimeError(f"frozen package dependency differs: {src.name}")
    if digest(target / "d3d9.dll") != identity:
        raise RuntimeError("W1 package identity differs")
    return target


def desktop_probe(path):
    from isolated_render_desktop import IsolatedRenderDesktop, validate_probe_receipt
    from run_x64_game_proxy_probe import PROBES
    with IsolatedRenderDesktop(name_prefix="WarVK_W1", restricted_medium=True) as desktop:
        out, child = path / "probe.stdout", path / "probe.child"
        run = desktop.run([PROBES / "desktop-probe-32.exe", "--expect-desktop", desktop.desktop_name,
                           "--expect-station", "WinSta0", "--input-desktop", desktop.input_before,
                           "--child", PROBES / "desktop-probe-64.exe", "--child-log", child],
                          cwd=path, stdout_path=out, stderr_path=path / "probe.stderr", timeout_s=30)
        records = [json.loads(line) for p in (out, child) for line in p.read_text("utf-8").splitlines()
                   if line.startswith("{")]
        validate_probe_receipt(records[0], desktop=desktop.desktop_name, input_desktop=desktop.input_before,
                               station="WinSta0", bits=32, child=records[1], launch=run)


def first_camera_evidence(folder, camera_log):
    messages = [json.loads(line) for line in camera_log.read_bytes().splitlines()]
    camera = next((m for m in messages if m.get("requestedFrameEvidence")), None)
    pid = next((m["gamePid"] for m in messages if m["type"]=="welcome"), None)
    matched = []
    if camera and pid:
        for filename in folder.rglob("evidence.json"):
            package = json.loads(filename.read_bytes())
            if package["gamePid"] != pid:
                continue
            for frame in package["frames"]:
                r = frame["records"]
                if not frame["worldFrame"] or not r["camera"]:
                    continue
                if not all(len(r[k]) == len(camera[k]) == 16 and all(abs(a-b)<.05 for a,b in zip(r[k],camera[k]))
                           for k in ("view","projection")):
                    continue
                s = frame["shadow"]
                matched.append(dict(file=str(filename), hostFrame=frame["hostFrame"], complete=s["completeMap"],
                                    rejected=s["replayRejected"], reason=s["replayLastReason"]))
    if not matched:
        raise RuntimeError(f"no frame evidence matches the requested camera and game PID: {folder}")
    return matched


def run_arm(plan, dry_run, record):
    # A run and its dry-run select exactly the same immutable package.
    wide = plan.get("largeGeosets")
    identity_file = "w1e-verified.json" if plan.get("w1e") or plan["arm"]=="g2-pitch-far" else ("w1c-verified.json" if wide else "w1-verified.json")
    if plan.get("w1f"):
        identity_file = "w1f-verified.json"
    identity = json.loads((OUTPUT / identity_file).read_text(encoding="utf-8"))
    own_package = OUTPUT / "packages" / identity["candidate"][:16].lower()
    binaries = {"candidate": own_package / "d3d9.dll",
                "front": own_package / "WarVK/x64/warvk-d3d9-front.dll",
                "host": own_package / "WarVK/x64/warvk-d3d9-host.exe"}
    for key, path in binaries.items():
        if digest(path).lower() != identity[key].lower():
            raise RuntimeError(f"W1 package identity differs: {path}")
    source = Path(plan["map"]).resolve(strict=True)
    arm = plan["arm"]
    map_sha = digest(source)
    record["loadfileArg"] = checked_loadfile(source.name,map_sha)
    if plan.get("w1f") and arm in PITCH_ARMS and map_sha!=REVIEWED_PITCH[arm][1]:
        raise RuntimeError(f"reviewed pitch map identity differs: {source}")
    if arm in SONNE and map_sha!=SONNE[arm][1]:
        raise RuntimeError(f"unexpected Sonne map identity: {source}")
    if arm in THRESHOLD_ARMS:
        expected = THRESHOLD_SHA if arm == "threshold" else THR4_SHA
        if arm == "threshold4-clear":
            control = json.loads(source.with_suffix(".json").read_text(encoding="utf-8"))
            if control["inputSha256"] != THR4_SHA:
                raise RuntimeError("first-camera control uses another base map")
            expected = control["outputSha256"]
        if map_sha != expected:
            raise RuntimeError(f"reviewed map identity differs: {source}")
    for key in list(os.environ):
        if key.startswith("VA_"):
            del os.environ[key]
    env = ["WARVK_D3D9_CASTER_AUDIT=0"]
    if arm in PITCH_ARMS and plan.get("w1e"):
        env.append("WARVK_W1_FRAME_CPU=1")
    if plan.get("shadowEvidence"):
        env += ["WARVK_D3D9_EVIDENCE_TEST=1", "WARVK_D3D9_EVIDENCE=1"]
    env.append("WARVK_LARGE_GEOSETS=" + ("1" if wide == "on" else "0"))
    if os.environ.get("WARVK_LIVELINK") == "1":
        env += [f"{k}={os.environ[k]}" for k in ("WARVK_LIVELINK","WARVK_LIVELINK_PEER","WARVK_LIVELINK_PIPE")]
    os.environ.update(VA_OUT=str(OUTPUT / "runs"), VA_AUTO=str(own_package), VA_MANAGED="",
                      VA_CAP_DIR=str(OUTPUT / "captures"), VA_EXTRA_ENV=";".join(env),
                      VA_ACTS=";".join(f"{i}:cap=t{i:03d}" for i in range(8 if arm in THRESHOLD_ARMS else 16, 110, 2)))
    sys.path.insert(0, str(SCRATCH))
    import run_va
    run_va.FRONT, run_va.HOST = binaries["front"], binaries["host"]
    if arm in ("line", "line-wide", "highz", *PITCH_ARMS, *THRESHOLD_ARMS):
        if digest(SANDBOX/"Game.dll").lower() != identity["sandboxGame"].lower():
            raise RuntimeError("unexpected Game.dll for the W1 map observer")
        class SonneReader(run_va.Reader):
            def space(self):
                result = super().space()
                game = self.modules().get("game.dll")
                result["doodads"] = doodad_candidates(self, game[0] if game else None, plan["arm"])
                if wide and game:
                    # Two PUSH imm32 instructions at the lazy allocation sites.
                    result["allocationSites"] = [self.u32(game[0]+rva) for rva in (0xeeb4e,0xeed46)]
                return result
        run_va.Reader = SonneReader
    # This runner is private to this child. Its public map names may change.
    run_va.MAPS[plan["key"]] = (source, 115, [])
    sys.argv = plan["argv"]
    pool = (SANDBOX / "_AutoTestInstances").resolve(strict=True)
    instance = (pool / plan["run"]).resolve()
    if instance.parent != pool or instance.exists():
        raise RuntimeError("expected a fresh instance directly inside the pool")
    out = Path(plan["runnerReceipt"]).parent
    if out.exists() or run_va.OUT_ROOT / plan["run"] != out:
        raise RuntimeError(f"unexpected runner output: {out}")
    record.update(package=str(own_package), mapBytes=source.stat().st_size, instance=str(instance))
    if arm in (*PITCH_ARMS, *THRESHOLD_ARMS):
        record["archiveCensus"] = read_placed_types(source, map_sha)
    if dry_run:
        return
    record["phase"] = "runner"
    save_receipt(record)
    try:
        available()
        run_va.main()
        receipt = json.loads((out / "receipt.json").read_text(encoding="utf-8"))
        if "archiveCensus" in record:
            record["censusCheck"] = check_census(receipt["observer"]["samples"],record["archiveCensus"],plan["arm"],wide)
            if not record["censusCheck"]["complete"]:
                raise RuntimeError(f"incomplete geoset/sector observation; see server and runner receipts: {out}")
        if (receipt["errors"] or receipt["observer"]["errors"] or receipt["summary"].get("inGameAt") is None
                or receipt.get("fallback") or receipt["exitCode"] != 0 or receipt["timedOut"] or receipt["forced"]):
            raise RuntimeError(f"run incomplete: {out}")
    finally:
        if instance.exists():
            logs = instance / "probe-01/root/WarVK/logs"
            if logs.is_dir():
                shutil.copytree(logs, out / "warvk-logs")
            if plan.get("shadowEvidence"):
                evidence = instance / "probe-01/root/WarVK/Evidence"
                if evidence.is_dir():
                    shutil.copytree(evidence, out / "frame-evidence")
            if instance.resolve().parent != pool:
                raise RuntimeError("instance moved")
            shutil.rmtree(instance)
    if plan.get("w1e"):
        from w1e_review import summarize
        record["measurements"] = summarize(out, receipt, arm in PITCH_ARMS)
    if plan.get("shadowEvidence"):
        record["firstCameraEvidence"] = first_camera_evidence(out/"frame-evidence",
                                                             Path(plan["serverReceipt"]).with_name("camera.jsonl"))


def save_receipt(record):
    path = Path(record["serverReceipt"])
    draft = path.with_suffix(".tmp")
    draft.write_text(json.dumps(record, indent=2), encoding="utf-8")
    draft.replace(path)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("arm", choices=("package", "package-w1c", "package-w1e", "package-w1f", "preflight", "echo", *SURVEYS))
    parser.add_argument("--large-geosets", choices=("on","off"))
    parser.add_argument("--w1e", action="store_true")
    parser.add_argument("--w1f", action="store_true", help="use the W1f candidate and reviewed pitch maps")
    parser.add_argument("--shadow-evidence", action="store_true")
    parser.add_argument("--run-id", default=None)
    parser.add_argument("--dry-run", action="store_true")
    args = parser.parse_args()
    if args.arm.startswith("package"):
        if args.dry_run:
            parser.error("--dry-run needs a run arm")
        target = package()
        if args.arm != "package":
            previous = json.loads((OUTPUT/"w1-verified.json").read_text(encoding="utf-8"))
            identity = dict(candidate=digest(target/"d3d9.dll"), front=digest(target/"WarVK/x64/warvk-d3d9-front.dll"),
                            host=digest(target/"WarVK/x64/warvk-d3d9-host.exe"), sandboxGame=digest(SANDBOX/"Game.dll"))
            if any(identity[k].lower()!=previous[k].lower() for k in ("front","host","sandboxGame")):
                raise RuntimeError("W1c dependency identity differs")
            manifest = OUTPUT/(args.arm.removeprefix("package-")+"-verified.json")
            tmp = manifest.with_suffix(".tmp")
            tmp.write_text(json.dumps(identity,indent=2),encoding="utf-8")
            tmp.replace(manifest)
        print(target)
        return
    plan = launch_plan(args.arm, args.run_id or secrets.token_hex(6), args.w1f and args.arm in PITCH_ARMS)
    plan["largeGeosets"] = args.large_geosets
    plan["shadowEvidence"] = args.shadow_evidence
    plan["w1f"] = args.w1f
    plan["w1e"] = args.w1e or args.w1f or args.arm=="g2-pitch-far" or args.arm in SONNE
    probes = Path(plan["serverReceipt"]).parent
    probes.mkdir(parents=True)
    record = dict(plan, dryRun=args.dry_run, status="pending", phase="plan")
    save_receipt(record)
    print("W1 server receipt:", plan["serverReceipt"], flush=True)
    try:
        if args.dry_run:
            if args.arm != "preflight":
                run_arm(plan, True, record)
        else:
            available()
            with lease("game"):
                available()
                record["phase"] = "preflight"
                save_receipt(record)
                desktop_probe(probes)
                record["preflightPassed"] = True
                if args.arm != "preflight":
                    record["phase"] = "prepare"
                    run_arm(plan, False, record)
        record.update(status="ok", phase="dry-run" if args.dry_run else "complete")
    except (Exception, SystemExit) as exc:
        record.update(status="failed", reason=f"{type(exc).__name__}: {exc}")
        raise
    finally:
        save_receipt(record)


if __name__ == "__main__":
    main()
