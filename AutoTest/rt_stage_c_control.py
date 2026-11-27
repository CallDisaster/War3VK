"""A positive alpha-hole control through the same glTF/WIC fixture as the film."""
import json
import struct
from PIL import Image


def make_control(folder):
    rgba = Image.new("RGBA", (8, 8))
    rgba.putdata([(32, 190, 70, 255 if (x//2 + y//2) % 2 else 0)
                  for y in range(8) for x in range(8)])
    rgba.save(folder / "leaves.png")
    data = bytearray()
    views, accessors, primitives = [], [], []

    def stream(rows, width):
        start = len(data)
        for row in rows:
            data.extend(struct.pack("<" + "f"*width, *row))
        views.append(dict(buffer=0, byteOffset=start, byteLength=len(data)-start))
        accessors.append(dict(bufferView=len(views)-1, count=len(rows), componentType=5126,
                              type={2:"VEC2", 3:"VEC3"}[width]))
        return len(accessors)-1

    for material, (radius, height) in enumerate(((8, 0), (3, 2))):
        corners = [(-1,-1), (1,-1), (1,1), (-1,1)]
        xy = [corners[i] for i in (0, 1, 2, 2, 3, 0)]
        pos = stream([(x*radius,y*radius,height) for x,y in xy],3)
        uv = stream([((x+1)/2,(y+1)/2) for x,y in xy],2)
        primitives.append(dict(attributes=dict(POSITION=pos, TEXCOORD_0=uv),material=material))
    (folder/"mesh.bin").write_bytes(data)
    gltf = dict(asset=dict(version="2.0"), buffers=[dict(uri="mesh.bin",byteLength=len(data))],
                bufferViews=views, accessors=accessors, images=[dict(uri="leaves.png")],
                textures=[dict(source=0)], materials=[dict(doubleSided=True),
                dict(doubleSided=True, alphaMode="MASK", alphaCutoff=.5,
                     pbrMetallicRoughness=dict(baseColorTexture=dict(index=0)))],
                meshes=[dict(primitives=primitives)],nodes=[dict(mesh=0)],scenes=[dict(nodes=[0])],scene=0)
    (folder/"control.gltf").write_text(json.dumps(gltf))
    scene=folder/"scene.json"
    scene.write_text(json.dumps(dict(assets=[dict(id="test",path="control.gltf",upAxis="Z")],
                                     instances=[dict(asset="test")])))
    return dict(enabled=True,scene=str(scene),shaderHotReload=False, camera=dict(enabled=True,
                eye=[0,-12,10],target=[0,0,0],up=[0,0,1],nearZ=.1,farZ=100,fovDeg=50),
                sun=dict(elevationDeg=52,azimuthDeg=0,intensity=8),
                capture=dict(enabled=True,fps=24,outputDir="capture",warmupFrames=0,maxFrames=3))
