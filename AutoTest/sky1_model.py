"""Generate and strictly read back the specific MDX800 profile shipped by SKY1."""
import struct
from pathlib import Path

import numpy as np
from PIL import Image
from sky1_bake import OUT, STATES, atlas_angles


def pack(fmt, *values):
    return struct.pack("<"+fmt, *values)


def chunk(tag, data):
    return tag + pack("I",len(data)) + data


def record(data):
    return pack("I",4+len(data)) + data


def array(tag, data, dtype):
    return tag + pack("I",len(data)) + np.asarray(data,dtype=dtype).tobytes()


def extent(points):
    return pack("7f", np.max(np.linalg.norm(points,axis=1)), *points.min(axis=0), *points.max(axis=0))


def geometry():
    slices, bands = 96, 72
    uv = np.array([(i/slices,j/bands) for j in range(bands+1) for i in range(slices+1)])
    az, el = atlas_angles(uv[:,0],uv[:,1])
    unit = np.array([np.cos(el)*np.cos(az),np.cos(el)*np.sin(az),np.sin(el)]).T
    tris = []
    for j in range(bands):
        for i in range(slices):
            a = j*(slices+1)+i
            b = a+slices+1
            if j:
                tris.append((a,a+1,b))
            if j+1 < bands:
                tris.append((b,a+1,b+1))
    # Remove unreferenced seam endpoints at the two poles.
    used, inverse = np.unique(tris, return_inverse=True)
    return (1950*unit[used]).astype("<f4"), -unit[used], uv[used], inverse.reshape(-1)


def encode(name):
    pos, normal, uv, indices = geometry()
    ext = extent(pos)
    path = ("Sonne\\Sky\\"+name+".tga").encode("ascii")
    layer = record(pack("IIIiIf",0,0xf1,0,-1,0,1.))
    mat = record(pack("iI",0,0) + b"LAYS"+pack("I",1)+layer)
    geo = record(array(b"VRTX",pos,"<f4") + array(b"NRMS",normal,"<f4")
                 + array(b"PTYP",[4],"<u4") + array(b"PCNT",[len(indices)],"<u4")
                 + array(b"PVTX",indices,"<u2") + array(b"GNDX",np.zeros(len(pos)),"u1")
                 + array(b"MTGC",[1],"<u4") + array(b"MATS",[0],"<u4")
                 + pack("III",0,0,0)+ext+pack("I",1)+ext
                 + b"UVAS"+pack("I",1)+array(b"UVBS",uv,"<f4"))
    return (b"MDLX" + chunk(b"VERS",pack("I",800))
            + chunk(b"MODL",pack("80s260s",name.encode(),b"")+ext+pack("I",0))
            + chunk(b"SEQS",pack("80sIIfIfI",b"Stand",0,60000,0.,0,0.,0)+ext)
            + chunk(b"MTLS",mat) + chunk(b"TEXS",pack("I260sI",0,path,1))
            + chunk(b"GEOS",geo)
            + chunk(b"BONE",record(pack("80sIiI",b"Sky",0,-1,0x100))+pack("Ii",0,-1))
            + chunk(b"PIVT",pack("3f",0,0,0)))


def require(condition, message):
    if not condition:
        raise ValueError(message)


class Reader:
    def __init__(self,data):
        self.data, self.i = data, 0

    def take(self,n):
        require(0 <= n <= len(self.data)-self.i,"invalid byte count")
        start=self.i
        self.i+=n
        return self.data[start:self.i]

    def fields(self,fmt):
        fmt="<"+fmt
        return struct.unpack(fmt,self.take(struct.calcsize(fmt)))

    def tag(self,tag):
        require(self.take(4)==tag,f"expected {tag!r}")

    def array(self,tag,dtype,components=1):
        self.tag(tag)
        n,=self.fields("I")
        return np.frombuffer(self.take(n*components*np.dtype(dtype).itemsize),dtype=dtype).reshape(n,components)

    def end(self):
        require(self.i==len(self.data),"trailing or unparsed bytes")


def decode(data,name,assets):
    source=Reader(data)
    source.tag(b"MDLX")
    blocks={}
    for tag in (b"VERS",b"MODL",b"SEQS",b"MTLS",b"TEXS",b"GEOS",b"BONE",b"PIVT"):
        source.tag(tag)
        blocks[tag]=Reader(source.take(source.fields("I")[0]))
    source.end()
    require(blocks[b"VERS"].fields("I")== (800,),"version")
    model=blocks[b"MODL"]
    field,path=model.fields("80s260s")
    require(field.rstrip(b"\0")==name.encode() and not any(path),"model identity")
    ext=model.take(28)
    require(model.fields("I")== (0,),"blend time")
    seq=blocks[b"SEQS"]
    s,start,end,move,flags,rarity,sync=seq.fields("80sIIfIfI")
    require((s.rstrip(b"\0"),start,end,move,flags,rarity,sync)==(b"Stand",0,60000,0,0,0,0)
            and seq.take(28)==ext,"sequence")
    mat=blocks[b"MTLS"]
    require(mat.fields("IiI")== (48,0,0),"material size and flags")
    mat.tag(b"LAYS")
    require(mat.fields("IIIIiiIf")== (1,28,0,0xf1,0,-1,0,1.),"static opaque unshaded layer")
    rep,path,wrap=blocks[b"TEXS"].fields("I260sI")
    path=path.rstrip(b"\0").decode("ascii")
    require((rep,wrap)==(0,1) and path=="Sonne\\Sky\\"+name+".tga" and len(path)<53,"texture binding")
    image=Image.open(assets/Path(path))
    require((image.format,image.mode,image.size)==("TGA","RGB",(1024,512)),"TGA profile")
    image.load()
    g=blocks[b"GEOS"]
    require(g.fields("I")[0]==len(g.data),"single geoset inclusive size")
    pos=g.array(b"VRTX","<f4",3)
    normals=g.array(b"NRMS","<f4",3)
    prim=g.array(b"PTYP","<u4").ravel()
    counts=g.array(b"PCNT","<u4").ravel()
    indices=g.array(b"PVTX","<u2").reshape(-1,3)
    groups=g.array(b"GNDX","u1")
    sizes=g.array(b"MTGC","<u4").ravel()
    bones=g.array(b"MATS","<u4").ravel()
    require(list(prim)==[4] and list(counts)==[indices.size] and indices.max()<len(pos)
            and len(pos)<=16000 and indices.size<=48000,"primitive counts or index range")
    require(list(sizes)==[1] and list(bones)==[0] and groups.shape==(len(pos),1)
            and not groups.any(),"invalid bone assignment")
    require(g.fields("III")== (0,0,0) and g.take(28)==ext and g.fields("I")== (1,)
            and g.take(28)==ext and extent(pos)==ext,"geoset material or bounds")
    g.tag(b"UVAS")
    require(g.fields("I")== (1,),"UV set count")
    uv=g.array(b"UVBS","<f4",2)
    require(len(pos)==len(normals)==len(uv) and np.isfinite(pos).all()
            and np.allclose(normals,-pos/1950,atol=1e-6) and ((uv>=0)&(uv<=1)).all(),"vertex attributes")
    tri=pos[indices]
    cross=np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0])
    require(np.all((cross*tri[:,0]).sum(axis=1)<0),"degenerate or outward-facing triangle")
    bone=blocks[b"BONE"]
    size,bone_name,idx,parent,flags,geoset,anim=bone.fields("I80sIiIIi")
    require((size,bone_name.rstrip(b"\0"),idx,parent,flags,geoset,anim)==(96,b"Sky",0,-1,256,0,-1)
            and blocks[b"PIVT"].fields("3f")== (0,0,0),"skeleton")
    for block in blocks.values():
        block.end()
    return pos,indices,uv,np.asarray(image)


if __name__=="__main__":
    for name,_ in STATES.values():
        dest=OUT/"Sonne/Sky"/(name+".mdx")
        dest.write_bytes(encode(name))
        p,ids,_,_=decode(dest.read_bytes(),name,OUT)
        print(dest.name,len(p),ids.size)
