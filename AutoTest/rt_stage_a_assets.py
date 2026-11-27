"""Independent accessor/selected-node census for the external-image film glTF set."""
import argparse
from collections import Counter
import json
from pathlib import Path
import subprocess
import sys

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
SCENES = Path("E:/Work/War3MapDev/GurreLieder_Showcase/film/scenes")


def declared(manifest):
    scene = json.loads(manifest.read_text("utf8"))
    poses = Counter(i["asset"] for i in scene["instances"])
    counts = Counter(assets=len(scene["assets"]), blend_triangles=0)
    for asset in scene["assets"]:
        path = manifest.parent / asset["path"]
        model = json.loads(path.read_text("utf8"))
        meshes, cutouts = [], set()
        for mesh in model["meshes"]:
            prims = []
            for p in mesh["primitives"]:
                if p.get("mode", 4) != 4:
                    raise ValueError("expected triangle list")
                nv = model["accessors"][p["attributes"]["POSITION"]]["count"]
                ni = model["accessors"][p["indices"]]["count"] if "indices" in p else nv
                if ni % 3:
                    raise ValueError("partial triangle")
                mat = model["materials"][p["material"]] if "material" in p else {}
                alpha = mat.get("alphaMode", "OPAQUE")
                base = mat.get("pbrMetallicRoughness", {}).get("baseColorTexture")
                if base and alpha != "OPAQUE":
                    cutouts.add(model["textures"][base["index"]]["source"])
                counts.update(source_primitives=1, source_vertices=nv, source_triangles=ni//3,
                              mesh_bytes=nv*64+ni*4)
                prims.append((nv, ni//3, alpha))
            meshes.append(prims)
        nodes = model.get("nodes", [])
        def drawable(node):
            data = nodes[node]
            if "mesh" in data:
                yield from meshes[data["mesh"]]
            for child in data.get("children", []):
                yield from drawable(child)
        if "scenes" in model:
            roots = model["scenes"][model.get("scene", 0)].get("nodes", [])
        else:
            children = {i for n in nodes for i in n.get("children", [])}
            roots = [n for n in range(len(nodes)) if n not in children]
        placed = (part for n in roots for part in drawable(n)) if nodes else (p for mesh in meshes for p in mesh)
        n = poses[asset["id"]]
        # The production vector() retains the default fourth component for an RGB tint.
        windy = sum(bool((i.get("tint") or [])[3] if len(i.get("tint", []))==4
                         else asset.get("windSway", 0)) for i in scene["instances"] if i["asset"]==asset["id"])
        for nv, nt, alpha in placed:
            counts.update(placements=n, placed_vertices=n*nv, placed_triangles=n*nt, wind_placements=windy)
            counts[alpha.lower()+"_triangles"] += n*nt
            if alpha == "MASK":
                counts["mask_placements"] += n
            if alpha != "BLEND" and asset.get("castShadow", True):
                counts.update(legacy_placements=n, legacy_triangles=n*nt)
        for idx, img in enumerate(model.get("images", [])):
            with Image.open(path.parent/img["uri"]) as image:
                w,h = image.size
            counts.update(image_entries=1, texture_base_bytes=4*w*h)
            levels = max(w,h).bit_length() if idx not in cutouts and max(w,h)>=8 else 1
            counts["texture_mipped_bytes"] += sum(4*max(1,w>>i)*max(1,h>>i) for i in range(levels))
    return dict(counts)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("manifests", nargs="*", type=Path, default=[SCENES/f"summit_v2{v}.json" for v in ("","_night","_reflect")])
    parser.add_argument("--json", type=Path, required=True)
    parser.add_argument("--decoded", type=Path, help="also compare every value to the built production-loader census")
    args = parser.parse_args()
    rows = [declared(path) for path in args.manifests]
    result = {"source":"selected glTF accessor counts and image headers",
              "manifests":[str(p) for p in args.manifests], "scenes":rows}
    if args.decoded:
        native = subprocess.run([args.decoded.resolve(), *args.manifests], capture_output=True, check=True)
        decoded = json.loads(native.stdout)["scenes"]
        if len(decoded) != len(rows):
            raise ValueError("decoded scene count differs")
        for i,(want,got) in enumerate(zip(rows,decoded)):
            if got.pop("argument")!=i+1 or want!=got:
                raise ValueError(f"{args.manifests[i]} declared/decoded differences: " +
                                 str({k:(want.get(k),got.get(k)) for k in want.keys()|got.keys() if want.get(k)!=got.get(k)}))
        result["decoded_agrees"] = True
    args.json.write_text(json.dumps(result,indent=2)+"\n", encoding="utf8")
    print("metric".ljust(21), *(p.stem.rjust(19) for p in args.manifests))
    for k in sorted(set().union(*rows)):
        print(k.ljust(21), *(f"{s.get(k,0):19,}" for s in rows))
    if args.decoded:
        print("Production decoder agrees on every field.")

if __name__ == "__main__":
    main()
