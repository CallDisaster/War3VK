"""Inspect the input mesh, object definition and terrain under the film unit."""
import hashlib
import math
from pathlib import Path
import struct

from rt_stage_v_build import ART
from rt_stage_v_shots import MOUNTAIN, write


def slk_row(path, key):
    x = y = 1
    header = {}
    values = {}
    selected = False
    for line in path.read_text(encoding="latin-1").splitlines():
        if not line.startswith("C;"):
            continue
        value = None
        for field in line.split(";")[1:]:
            if field.startswith("X"):
                x = int(field[1:])
            elif field.startswith("Y"):
                y = int(field[1:])
            elif field.startswith("K"):
                value = field[1:].strip('"')
        if value is None:
            continue
        if y == 1:
            header[x] = value
        elif x == 1:
            selected = value == key
        elif selected:
            values[header[x]] = value
    if not values:
        raise ValueError(f"{key} missing from {path}")
    return values


def terrain_height(path):
    data = path.read_bytes()
    if data[:4] != b"W3E!":
        raise ValueError("unexpected terrain format")
    offset = 13
    for _ in range(2):
        count, = struct.unpack_from("<I", data, offset)
        offset += 4 + 4*count
    width, height, origin_x, origin_y = struct.unpack_from("<iiff", data, offset)
    offset += 16
    if len(data) != offset + 7*width*height:
        raise ValueError("unexpected terrain vertex layout")

    def at(x, y):
        gx, gy = (x-origin_x)/128, (y-origin_y)/128
        i, j = math.floor(gx), math.floor(gy)
        if not (0 <= i < width-1 and 0 <= j < height-1):
            raise ValueError("outside terrain")
        z = 0.
        for iy, wy in enumerate((1-(gy-j), gy-j)):
            for ix, wx in enumerate((1-(gx-i), gx-i)):
                idx = offset + 7*(i+ix+width*(j+iy))
                raw, = struct.unpack_from("<H", data, idx)
                layer = data[idx+6] & 15
                z += wx*wy*((raw-8192)*.25 + (layer-2)*128)
        return z
    return at


def main():
    root = ART/"map-inputs"
    mesh = root/"figure.mdx"
    digest = hashlib.sha256(mesh.read_bytes()).hexdigest()
    if digest != hashlib.sha256((MOUNTAIN/"StageD/figure/Medivh_SunGreeting.mdx").read_bytes()).hexdigest():
        raise ValueError("the map uses another MDX")
    tables = {}
    for table in sorted(root.glob("*-ui.slk")):
        record = slk_row(table, "hfoo")
        tables[table.name] = {k: record[k] for k in ("maxPitch","maxRoll","elevRad","modelScale")}
    z = terrain_height(root/"terrain.w3e")
    x, y, r = -2194, 1152, 20
    def slope(dx,dy):
        return math.degrees(math.atan((z(x+dx,y+dy)-z(x-dx,y-dy))/(2*r)))
    result = dict(importedMdxSha256=digest, unitUI=tables, mapHasUnitOverrides=(root/"overrides.w3u").exists(),
                  mapHasUnitUI=(root/"map-ui.slk").exists(), worldXY=[x,y], bilinearGroundZ=z(x,y),
                  radius=r, bilinearSlopeDegreesXY=[slope(r,0),slope(0,r)])
    write(root/"facts.json",result)
    print(result)


if __name__ == "__main__":
    main()
