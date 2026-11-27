"""Compare classic MPQ tables and named sectors in the W1 map fixtures, read-only."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import zlib

MASK = 0xffffffff


def survey_filename(arm):
    return {"threshold4-clear": "w1tc.w3x", "g2-pitch-far": "w1pf.w3x"}.get(arm, f"w1-sonne-{arm}.w3x")


def checked_loadfile(filename, digest):
    # Same relative location as autotest_sessions.deploy_content_addressed_map.
    # W1 fixture basenames are ASCII. The native 0x36-byte field includes NUL.
    path = f"Maps\\AutoTest\\{digest[:16]}\\{filename}"
    if len(path.encode("ascii")) >= 0x36:
        raise ValueError(f"1.27a map path exceeds 53 bytes: {path}")
    return path


def make_table():
    result = [0]*1280
    seed = 0x100001
    for i in range(256):
        for bank in range(5):
            seed = (seed*125+3) % 0x2aaaab
            high = (seed & 0xffff) << 16
            seed = (seed*125+3) % 0x2aaaab
            result[bank*256+i] = high | (seed & 0xffff)
    return result


CRYPT = make_table()


def mpq_hash(name, bank):
    a, b = 0x7fed7fed, 0xeeeeeeee
    for c in name.upper().encode("ascii"):
        a = CRYPT[bank*256+c] ^ ((a+b) & MASK)
        b = (c+a+33*b+3) & MASK
    return a


def decrypt(data, key):
    out = bytearray(data)
    seed = 0xeeeeeeee
    for i in range(0,len(out)-3,4):
        seed = (seed + CRYPT[0x400+(key & 255)]) & MASK
        word = struct.unpack_from("<I",out,i)[0] ^ ((key+seed) & MASK)
        struct.pack_into("<I",out,i,word)
        key = (((~key << 21)+0x11111111) | (key >> 11)) & MASK
        seed = (word+33*seed+3) & MASK
    return bytes(out)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def inspect(path):
    named = ("war3map.j","scripts\\war3map.j","war3map.w3i","(attributes)","(listfile)")
    with path.open("rb") as f:
        prefix=f.read(8192)
        start=next(i for i in range(0,len(prefix)-32,512) if prefix[i:i+4]==b"MPQ\x1a")
        hdr,size,version,shift,ht,bt,nh,nb=struct.unpack_from("<IIHHIIII",prefix,start+4)
        if hdr!=32 or version!=0 or size+start!=path.stat().st_size:
            raise ValueError(f"unexpected classic MPQ header in {path}")
        def read(offset,length):
            if offset<0 or offset+length>size:
                raise ValueError("MPQ range outside archive")
            f.seek(start+offset)
            return f.read(length)
        hashes=decrypt(read(ht,16*nh),mpq_hash("(hash table)",3))
        blocks=decrypt(read(bt,16*nb),mpq_hash("(block table)",3))
        slots=list(struct.iter_unpack("<IIHBBI",hashes))
        entries=list(struct.iter_unpack("<IIII",blocks))
        result=dict(filename=path.name,header=[start,hdr,size,version,shift,ht,bt,nh,nb],
                    prefixSha256=sha(prefix[:start]),hashTableSha256=sha(hashes),blockTableSha256=sha(blocks),
                    named={},blocks=entries)
        for name in named:
            a,b=mpq_hash(name,1),mpq_hash(name,2)
            for step in range(nh):
                slot=(mpq_hash(name,0)+step)%nh
                x,y,locale,platform,reserved,index=slots[slot]
                if index==MASK: break
                if (x,y)!=(a,b) or index>=nb: continue
                offset,packed,length,flags=entries[index]
                data=read(offset,packed)
                key=mpq_hash(name.rsplit("\\",1)[-1],3)
                if flags & 0x20000:
                    key=((key+offset)^length)&MASK
                encrypted=bool(flags&0x10000)
                info=dict(slot=slot,block=index,locale=locale,platform=platform,reserved=reserved,offset=offset,
                          packed=packed,length=length,flags=hex(flags),key=hex(key) if encrypted else None)
                sector_size=512<<shift
                single=bool(flags&0x1000000)
                if (flags&0x300) and not single:
                    n=(length+sector_size-1)//sector_size
                    table=data[:4*(n+1)]
                    if encrypted: table=decrypt(table,(key-1)&MASK)
                    offsets=struct.unpack(f"<{n+1}I",table)
                    if offsets[0]<len(table) or offsets[-1]>packed or sorted(offsets)!=list(offsets):
                        raise ValueError(f"invalid sector table for {name}")
                    info["sectors"]=offsets
                elif single:
                    offsets=(0,packed)
                else:
                    offsets=(*range(0,packed,sector_size),packed)
                parts=[]
                methods=[]
                for i,(lo,hi) in enumerate(zip(offsets,offsets[1:])):
                    part=data[lo:hi]
                    if encrypted: part=decrypt(part,key if single else (key+i)&MASK)
                    expected=length if single else min(sector_size,length-i*sector_size)
                    method=0 if len(part)==expected else part[0]
                    methods.append(method)
                    if method==2: part=zlib.decompress(part[1:])
                    elif method!=0: raise ValueError(f"unsupported compression {method} for {name}")
                    if len(part)!=expected: raise ValueError(f"short sector in {name}")
                    parts.append(part)
                info.update(methods=methods,contentSha256=sha(b"".join(parts)))
                result["named"][name]=info
                break
    return result


def compare(old,new):
    a,b=inspect(old),inspect(new)
    blocks_a,blocks_b=a.pop("blocks"),b.pop("blocks")
    changed=[i for i,(x,y) in enumerate(zip(blocks_a,blocks_b)) if x!=y]
    def stored(path, report, entries):
        ignored = {report["named"][name]["block"] for name in ("war3map.j", "(listfile)")}
        digests = {}
        with path.open("rb") as stream:
            for i,(pos,length,_,flags) in enumerate(entries):
                if i not in ignored and flags & 0x80000000:
                    stream.seek(report["header"][0]+pos)
                    digests[i] = sha(stream.read(length))
        return digests
    left = stored(old,a,blocks_a)
    right = stored(new,b,blocks_b)
    return dict(reference=a,candidate=b,changedBlockEntries=changed,otherStoredCount=len(left),
                otherStoredDifferences=sorted(i for i in left.keys() | right.keys() if left.get(i)!=right.get(i)))


def verify_script_only(reference, candidate, expected_script):
    audit = compare(reference,candidate)
    a,b = audit["reference"],audit["candidate"]
    if (a["header"][:2]!=b["header"][:2] or a["header"][3:5]!=b["header"][3:5] or
        a["header"][7:]!=b["header"][7:] or a["prefixSha256"]!=b["prefixSha256"] or
        a["hashTableSha256"]!=b["hashTableSha256"] or a["named"].keys()!=b["named"].keys() or
        audit["otherStoredDifferences"]):
        raise ValueError("non-script MPQ content or directory changed")
    allowed = {a["named"][name]["block"] for name in ("war3map.j","(listfile)")}
    if set(audit["changedBlockEntries"])-allowed:
        raise ValueError("unexpected block table change")
    for name,old in a["named"].items():
        new=b["named"][name]
        fields=("slot","block","locale","platform","reserved","flags","key")
        if name!="war3map.j":
            fields+=("contentSha256",)
        if any(old[key]!=new[key] for key in fields):
            raise ValueError(f"member identity or encoding changed: {name}")
    if b["named"]["war3map.j"]["contentSha256"]!=sha(expected_script):
        raise ValueError("archived script differs from compiled script")
    return audit


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference",type=Path)
    parser.add_argument("candidate",type=Path)
    args=parser.parse_args()
    print(json.dumps(compare(args.reference,args.candidate),indent=2))
