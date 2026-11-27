"""Decode Stage A world draws and join an editor's placed objects in Warcraft world units."""
import argparse
from collections import Counter, defaultdict
import json
import math
from pathlib import Path
import struct

FRAME = struct.Struct("<3QI")  # map, device, world sequence, draw count
RUN = struct.Struct("<I")
DRAW = struct.Struct("<10I9f")
KINDS = ("unit","building","doodad","destructible","other","terrain")
MATERIAL = ("opaque_state","alpha_test","blend")
UNKNOWN = 0xffffffff


def exact(stream, n):
    data = stream.read(n)
    if len(data) != n:
        raise ValueError("truncated location frame")
    return data


def frames(stream):
    if exact(stream,8) != b"WVKLOC01":
        raise ValueError("location schema mismatch")
    previous = b""
    while header := stream.read(FRAME.size):
        if len(header) != FRAME.size:
            raise ValueError("truncated location header")
        map_id, device, frame, count = FRAME.unpack(header)
        data = bytearray()
        while len(data) < count*DRAW.size:
            token, = RUN.unpack(exact(stream,4))
            size = (token & 0x7fffffff)*DRAW.size
            if not size or size > count*DRAW.size-len(data):
                raise ValueError("bad location span")
            if token>>31:
                start=len(data)
                if start+size>len(previous):
                    raise ValueError("location copy exceeds previous frame")
                data.extend(previous[start:start+size])
            else:
                data.extend(exact(stream,size))
        yield (map_id,device,frame), data
        previous=data


def decode(row):
    flags, rawcode, handle, part, triangles, material, kind, outcome, source, age, *p = row
    return dict(origin=p[:3] if flags&5 else None, bounds=p[3:] if flags&10 else None,
                origin_source="fixed_world" if flags&1 else "caster_world" if flags&4 else None,
                bounds_source="vertex_fetch" if flags&2 else "annotation_sphere" if flags&8 else None,
                bounds_provenance=source, bounds_age=None if age==UNKNOWN else age,
                unlocated_reason=None if flags&15 else "screen_space" if flags&32 else
                    "programmable_world_unavailable" if flags&16 else "world_unavailable",
                rawcode=rawcode, object_handle=handle, part=part, triangles=triangles,
                kind=None if kind==UNKNOWN else KINDS[kind], material=MATERIAL[material],
                admission=None if outcome==UNKNOWN else ("accepted","dynamic","layout","range","water")[outcome])


def read_placed(path, tolerance):
    refs=json.loads(path.read_text("utf-8-sig"))
    if isinstance(refs,dict):
        refs=refs["placements"]
    objects={}
    grid=defaultdict(list)
    for item in refs:
        key=str(item["id"])
        pos=item["position"]
        if key in objects or len(pos)!=3 or not all(math.isfinite(x) for x in pos) or not item["model"]:
            raise ValueError("invalid/duplicate placed object")
        ref=dict(item, position=tuple(pos))
        raw=ref.get("rawcode")
        if isinstance(raw,str):
            if len(raw.encode("ascii"))!=4:
                raise ValueError("rawcode must be four ASCII characters or uint32")
            ref["rawcode"]=int.from_bytes(raw.encode("ascii"),"big")
        objects[key]=ref
        grid[math.floor(pos[0]/128),math.floor(pos[1]/128)].append(key)

    def match(draw):
        # Identity/world-baked matrices have an origin at zero even for geometry
        # thousands of units away. Use the actual drawn bounds in that case.
        if draw["kind"]=="terrain": return []
        xyz=draw["origin"]
        anchored=xyz is not None and any(abs(v)>1e-6 for v in xyz)
        box=draw["bounds"] if draw["bounds_source"]=="vertex_fetch" else None
        if anchored:
            lo=[x-tolerance for x in xyz]; hi=[x+tolerance for x in xyz]
        elif box:
            lo=[v-tolerance for v in box[:3]]; hi=[v+tolerance for v in box[3:]]
        else: return []
        cell=[math.floor(v/128) for v in (lo[0],lo[1],hi[0],hi[1])]
        if (cell[2]-cell[0]+1)*(cell[3]-cell[1]+1)>len(grid)+32:
            candidates=objects
        else:
            candidates=(k for i in range(cell[0],cell[2]+1) for j in range(cell[1],cell[3]+1)
                        for k in grid.get((i,j),()))
        return [k for k in candidates if (not draw["rawcode"] or not objects[k].get("rawcode")
                or objects[k]["rawcode"]==draw["rawcode"]) and
                all(lo[i]<=v<=hi[i] for i,v in enumerate(objects[k]["position"]))]
    return objects,match


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("trace",type=Path,help="geometry.jsonl, with its sibling geometry.locations.bin")
    ap.add_argument("--placed",type=Path)
    ap.add_argument("--tolerance",type=float,default=4,help="XYZ matching tolerance in Warcraft world units")
    ap.add_argument("--rows",type=Path,help="export each draw as JSONL")
    ap.add_argument("--json",type=Path,required=True)
    ap.add_argument("--first",type=int,default=1,help="first recorded world sequence (inclusive)")
    ap.add_argument("--frames",type=int,help="maximum consecutive complete frame records")
    args=ap.parse_args()
    if not math.isfinite(args.tolerance) or args.tolerance<0 or (args.frames is not None and args.frames<1):
        ap.error("invalid reference tolerance/frame count")
    objects,match=read_placed(args.placed,args.tolerance) if args.placed else ({},None)
    counts=Counter()
    seen,accepted=Counter(),Counter()
    outside,seen_outside=Counter(),Counter()
    if objects:
        import numpy as np
        ids=list(objects)
        points=np.array([(*objects[k]["position"],1.0) for k in ids])
    from contextlib import ExitStack
    with ExitStack() as stack:
        detail=stack.enter_context(args.rows.open("x",encoding="utf8")) if args.rows else None
        binary=stack.enter_context(args.trace.with_suffix(".locations.bin").open("rb"))
        trace=stack.enter_context(args.trace.open(encoding="utf-8-sig"))
        summaries=(r for r in map(json.loads,trace) if "frame" in r)
        for key,data in frames(binary):
            row=next(summaries,None)
            size=(row.get("location_draws") if row and "incomplete_scene" in row else
                  sum(x[0] for x in row["materials"]) if row else None)
            if not row or key!=(row["map"],row["device"],row["frame"]) or len(data)//DRAW.size!=size:
                raise ValueError(f"location ordinal count or frame identity differs at {key}")
            if key[2]<args.first: continue
            counts["frames"]+=1
            if "incomplete_scene" in row: counts["incomplete_scenes"]+=1
            frame_seen,frame_accepted=set(),set()
            for i,record in enumerate(DRAW.iter_unpack(data)):
                draw=decode(record)
                counts["draws"]+=1
                counts[draw["bounds_source"] or draw["origin_source"] or draw["unlocated_reason"]]+=1
                candidates=match(draw) if match else []
                if len(candidates)==1:
                    frame_seen.update(candidates)
                    if draw["admission"]=="accepted": frame_accepted.update(candidates)
                elif len(candidates)>1: counts["ambiguous_draws"]+=1
                if detail:
                    detail.write(json.dumps(dict(map=key[0],device=key[1],frame=key[2],game_frame=row.get("game_frame"),
                                                ordinal=i,candidates=candidates,**draw),separators=(",",":"))+"\n")
            seen.update(frame_seen); accepted.update(frame_accepted)
            if objects and "view" in row and "projection" in row:
                clip=points@np.array(row["view"]).reshape(4,4)@np.array(row["projection"]).reshape(4,4)
                x,y,z,w=clip.T
                invisible=(w<=0)|(x < -w)|(x>w)|(y < -w)|(y>w)|(z<0)|(z>w)
                outside_ids={ids[i] for i in np.flatnonzero(invisible)}
                outside.update(outside_ids); seen_outside.update(outside_ids & frame_seen)
                counts["frames_with_camera"]+=1
            if args.frames and counts["frames"]>=args.frames: break
        else:
            if next(summaries,None) is not None: raise ValueError("locations end before summary")
    if not counts["frames"]: raise ValueError("no frames in selected window")
    report=dict(units="Warcraft world XYZ, Z up",counts=dict(counts),tolerance=args.tolerance,
                placed=[dict(id=k,model=r["model"],position=r["position"],candidate_frames=seen[k],
                             admitted_candidate_frames=accepted[k],origin_outside_frames=outside[k],
                             outside_candidate_frames=seen_outside[k]) for k,r in objects.items()])
    args.json.write_text(json.dumps(report,indent=2),encoding="utf8")
    print(json.dumps(counts), f"{len(seen)}/{len(objects)} placed objects have a unique spatial candidate")

if __name__=="__main__":
    main()
