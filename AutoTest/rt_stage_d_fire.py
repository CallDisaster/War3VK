"""Build a small visible campfire for the no-game lighting fixture, in film world units."""
import json
import math
import struct
from pathlib import Path

# Shore ground at pixel (1370,720) in the 1900 main camera.
SITE = [-2925.50, 1706.89, 1908.05]


def add_fire(cfg, folder):
    original = Path(cfg["scene"])
    manifest = json.loads(original.read_text(encoding="utf8"))
    for asset in manifest["assets"]:
        asset["path"] = str((original.parent / asset["path"]).resolve())
    # Dark fire ring, charred logs, embers, then three tapered luminous flame meshes.
    mats = [
        ([.12, .10, .08], [0, 0, 0]), ([.065, .028, .018], [0, 0, 0]),
        ([.45, .08, .025], [1, .15, .015]), ([.95, .38, .04], [1, .45, .025]),
        ([1, .75, .20], [1, .85, .24]),
    ]
    groups = [[] for _ in mats]

    def rings(mat, levels, sides):
        # Successive elliptical sections. Consecutive triangles have outward winding.
        for (cx,cy,z,rx,ry),(cx1,cy1,z1,rx1,ry1) in zip(levels,levels[1:]):
            for i in range(sides):
                a=2*math.pi*i/sides;b=2*math.pi*(i+1)/sides
                def point(x,y,z,w,h,angle):
                    return x+w*math.cos(angle),y+h*math.sin(angle),z
                p=point(cx,cy,z,rx,ry,a);q=point(cx,cy,z,rx,ry,b)
                r=point(cx1,cy1,z1,rx1,ry1,a);s=point(cx1,cy1,z1,rx1,ry1,b)
                groups[mat].extend((p,q,r,r,q,s))
    for i in range(11):
        x,y=5.2*math.cos(i*2*math.pi/11),5.2*math.sin(i*2*math.pi/11)
        rings(0,[(x,y,-1.4,.7,.8),(x,y,.5,1.65,1.55),(x+.2,y,1.6,.8,.6),(x+.2,y,1.8,.06,.06)],7)
    for i in range(3):
        a=i*math.pi/3
        # Cylinder of wood across the ember bed.
        def end(sign,angle):
            u=sign*4.7;v=.83*math.cos(angle)
            return u*math.cos(a)-v*math.sin(a),u*math.sin(a)+v*math.cos(a),.8+.83*math.sin(angle)
        for k in range(8):
            b=k*math.pi/4;c=(k+1)*math.pi/4
            groups[1].extend((end(-1,b),end(1,b),end(-1,c),end(-1,c),end(1,b),end(1,c)))
    for i in range(9):
        a=2.4*i;x=2.7*math.cos(a);y=2.7*math.sin(a);height=4.2+(i%3)*1.95
        rings(2,[(x,y,.25,1.4,1.1),(x,y,1.8,1.1,.95),(x+.7,y,2.9,.1,.1)],7)
        rings(3,[(x,y,1,1.2,1.1),(x+.25,y,3.1,.8,.65),(x-.35,y+.2,height*.75,.5,.4),(x+.8,y,height,.02,.02)],7)
        rings(4,[(x+.5,y,1.2,.73,.72),(x+.4,y,2.6,.63,.55),(x+.8,y,4.3,.03,.03)],6)
    raw=bytearray();views=[];accessors=[];prims=[]
    for i,verts in enumerate(groups):
        offset=len(raw)
        for xyz in verts:raw.extend(struct.pack("<3f",*xyz))
        views.append(dict(buffer=0,byteOffset=offset,byteLength=len(raw)-offset))
        accessors.append(dict(bufferView=i,componentType=5126,count=len(verts),type="VEC3",
                              min=list(map(min,zip(*verts))),max=list(map(max,zip(*verts)))))
        prims.append(dict(attributes={"POSITION":i},material=i,mode=4))
    model=dict(asset={"version":"2.0"},buffers=[dict(uri="campfire.bin",byteLength=len(raw))],bufferViews=views,
               accessors=accessors,materials=[dict(doubleSided=True,emissiveFactor=e,
               pbrMetallicRoughness=dict(baseColorFactor=c+[1],metallicFactor=0,roughnessFactor=.92)) for c,e in mats],
               meshes=[dict(primitives=prims)],nodes=[dict(mesh=0)],scenes=[dict(nodes=[0])],scene=0)
    (folder/"campfire.bin").write_bytes(raw)
    model_path=folder/"campfire.gltf";model_path.write_text(json.dumps(model))
    manifest["assets"].append(dict(id="stage-d-fire",path=str(model_path),upAxis="Z"))
    manifest["instances"].append(dict(asset="stage-d-fire",pos=SITE))
    path=folder/"campfire-scene.json";path.write_text(json.dumps(manifest))
    cfg["scene"]=str(path)
    cfg["fire0"]=dict(position=[*SITE[:2],SITE[2]+9.5],color=[1,.25,.045],
                      intensity=180,radius=2.3,range=132,flicker=.1,frequencyHz=3.2,phase=.15)
