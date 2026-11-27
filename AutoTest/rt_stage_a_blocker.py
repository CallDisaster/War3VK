"""Independent flat-receiver control for the off-camera submission experiment."""
import argparse
from functools import lru_cache
import json
import math
from pathlib import Path
import struct

import numpy as np


def authored_card(folder, origin):
    """Classic MDX v800. One rigid, opaque, two-sided, asymmetric triangle."""
    folder.mkdir(parents=True, exist_ok=False)
    pts = [(0.,-61.,0.),(0.,73.,0.),(0.,11.,192.)]
    def pack(fmt,*values):
        return struct.pack("<"+fmt,*values)
    def name(s,n):
        return s.encode("ascii").ljust(n,b"\0")
    def chunk(tag,data):
        return tag.encode()+pack("I",len(data))+data
    def sized(data):
        return pack("I",len(data)+4)+data
    def arr(tag,n,data):
        return tag.encode()+pack("I",n)+data
    extent=pack("7f",210,0,-61,0,0,73,192)
    model=name("Stage A blocker",80)+bytes(260)+extent+pack("I",0)
    seq=name("Stand",80)+pack("IIfIfI",0,1000,0,0,0,0)+extent
    tex=pack("I",0)+name(r"Textures\White.blp",260)+pack("I",0)
    layer=sized(pack("IIIII f",0,16,0,0xffffffff,0,1))
    mat=sized(pack("II",0,0)+arr("LAYS",1,layer))
    geos=sized(arr("VRTX",3,b"".join(pack("3f",*p) for p in pts))+
               arr("NRMS",3,pack("9f",*([1,0,0]*3)))+arr("PTYP",1,pack("I",4))+
               arr("PCNT",1,pack("I",3))+arr("PVTX",3,pack("3H",0,1,2))+
               arr("GNDX",3,bytes(3))+arr("MTGC",1,pack("I",1))+arr("MATS",1,pack("I",0))+
               pack("III",0,0,0)+extent+pack("I",1)+extent+
               arr("UVAS",1,arr("UVBS",3,pack("6f",0,0,1,0,.5,1))))
    bone=sized(name("root",80)+pack("III",0,0xffffffff,256))+pack("II",0,0xffffffff)
    chunks=(("VERS",pack("I",800)),("MODL",model),("SEQS",seq),("TEXS",tex),("MTLS",mat),
            ("GEOS",geos),("BONE",bone),("PIVT",pack("3f",0,0,0)))
    (folder/"rt_blocker.mdx").write_bytes(b"MDLX"+b"".join(chunk(k,v) for k,v in chunks))
    x,y,z=origin
    cfg=dict(triangle=[[x+a,y+b,z+c] for a,b,c in pts], receiver_z=z,
             receiver_xy=[x+850,y-100,x+1550,y+100], to_sun=[-math.cos(math.radians(6)),0,math.sin(math.radians(6))])
    (folder/"blocker.json").write_text(json.dumps(cfg,indent=2))
    print(folder/"rt_blocker.mdx",folder/"blocker.json")


def clip(poly, distance):
    if not len(poly):
        return []
    out=[]
    prev=poly[-1]
    a=distance(prev)
    for curr in poly:
        b=distance(curr)
        if (a<0)!=(b<0):
            out.append(prev+(curr-prev)*(a/(a-b)))
        if b>=0:
            out.append(curr)
        prev,a=curr,b
    return out


def screen(poly,matrix,vp):
    poly=[np.r_[v,1.]@matrix for v in poly]
    for axis,sign in ((0,1),(0,-1),(1,1),(1,-1),(2,-1)):
        poly=clip(poly,lambda p:p[3]+sign*p[axis])
    poly=clip(poly,lambda p:p[2])
    x,y,w,h=vp
    return [(x+.5+(.5+.5*p[0]/p[3])*w,y+.5+(.5-.5*p[1]/p[3])*h) for p in poly if p[3]>0]


def pixels(poly):
    """Scan lines through pixel centres, half-open edges."""
    if len(poly)<3:
        return 0
    total=0
    for i in range(math.ceil(min(y for _,y in poly)-.5),math.ceil(max(y for _,y in poly)-.5)):
        y=i+.5
        xs=[a[0]+(y-a[1])*(b[0]-a[0])/(b[1]-a[1]) for a,b in zip(poly,poly[1:]+poly[:1])
            if min(a[1],b[1])<=y<max(a[1],b[1])]
        if xs:
            total+=math.ceil(max(xs)-.5)-math.ceil(min(xs)-.5)
    return total


def measure(trace,cfg):
    triangle=np.asarray(cfg["triangle"],dtype=float)
    sun=np.array(cfg["to_sun"]); sun=sun/np.linalg.norm(sun)
    if triangle.shape!=(3,3) or not np.isfinite(triangle).all() or not np.isfinite(sun).all() or sun[2]<=0:
        raise ValueError("invalid control geometry/sun")
    shadow=[p-(p[2]-cfg["receiver_z"])*sun/sun[2] for p in triangle]
    for axis,sign,edge in ((0,1,0),(0,-1,2),(1,1,1),(1,-1,3)):
        shadow=clip(shadow, lambda p: sign*(p[axis]-cfg["receiver_xy"][edge]))
    @lru_cache(maxsize=256)
    def area(view,proj,vp):
        matrix=np.array(view).reshape(4,4)@np.array(proj).reshape(4,4)
        card=screen(triangle,matrix,vp)
        return not card,pixels(card),pixels(screen(shadow,matrix,vp))
    report=dict(visible_positive=0,visible_negative=0,outside_frames=0,required_pixels=0,
                sent_pixels=0,admitted_pixels=0,unknown_pixels=0,missing_pixels=0,invalid=0)
    for row in trace:
        if "incomplete_scene" in row or not all(k in row for k in ("view","projection","viewport","witness","sun")):
            report["invalid"]+=1
            continue
        # The control requires a fixed manually authored sun (no moving celestial clock).
        direction=-np.array(row["sun"][:3])
        if not np.linalg.norm(direction) or np.dot(direction/np.linalg.norm(direction),sun)<.99999:
            report["invalid"]+=1
            continue
        outside,visible,n=area(tuple(row["view"]),tuple(row["projection"]),tuple(row["viewport"]))
        sent,accepted,unknown=row["witness"]
        if visible:
            report["visible_positive" if sent else "visible_negative"]+=1
        elif outside and n:
            report["outside_frames"]+=1
            report["required_pixels"]+=n
            report["sent_pixels"]+=n*bool(sent)
            report["admitted_pixels"]+=n*bool(accepted)
            report["unknown_pixels"]+=n*bool(not sent and unknown)
            report["missing_pixels"]+=n*bool(not sent and not unknown)
    valid=report["visible_positive"]>0 and report["outside_frames"]>0
    report["decision"]=("NO_GO" if valid and report["missing_pixels"] else
                        "CONTROL_PASS" if valid and not report["invalid"] and
                        report["sent_pixels"]==report["admitted_pixels"]==report["required_pixels"] else "UNDETERMINED")
    return report


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    sub=p.add_subparsers(dest="cmd",required=True)
    gen=sub.add_parser("prepare")
    gen.add_argument("output",type=Path)
    gen.add_argument("--origin",nargs=3,type=float,default=[0,0,0])
    run=sub.add_parser("measure")
    run.add_argument("trace",type=Path)
    run.add_argument("config",type=Path)
    args=p.parse_args()
    if args.cmd=="prepare":
        authored_card(args.output,args.origin)
    else:
        with args.trace.open(encoding="utf8") as f:
            print(json.dumps(measure(map(json.loads,f),json.loads(args.config.read_text())),indent=2))
