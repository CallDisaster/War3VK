"""Make an independent copy of figtest2 with the film actor helper and module."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import struct
from rt_stage_v_build import ART, DLL, ROOT

SOURCE=Path("D:/Video/GurreLieder_Cinema/claude/unitmap")
SUPPORT=ROOT/"AutoTest/film_clock"
SCRATCH=Path("D:/tmp/AppData/Administrator/Local/Temp/claude/a66d1abe2490ff62/7f8b45fd-f5f4-4c42-ab52-fb3f2e6fe281/scratchpad/film/unitmap")
YDWE=Path("E:/Work/War3/YDWE1.32.13 - MemoryHack")
PS=Path("C:/Windows/SysWOW64/WindowsPowerShell/v1.0/powershell.exe")

def once(text,old,new):
    if text.count(old)!=1:raise ValueError(f"expected one occurrence of {old!r}")
    return text.replace(old,new)

def upright_footman():
    # TFT unit object data v2. Override only the two real fields on the original hfoo.
    fields = b"".join(struct.pack("<4sifi", field, 1, 0., 0) for field in (b"umxp", b"umxr"))
    return struct.pack("<ii4sii", 2, 1, b"hfoo", 0, 2) + fields + struct.pack("<i", 0)

def make(name,shift,missing,upright):
    if not name.isascii() or not name.replace("-","").isalnum():raise ValueError("map name")
    dest=ART/"maps"/name
    dest.mkdir(parents=True,exist_ok=False)
    script=(SOURCE/"figtest2.j").read_text(encoding="utf-8-sig")
    script=once(script,"endglobals","    unit filmActor = null\n    integer filmActorSequence = -1\n    boolean filmActorRegistered = false\nendglobals")
    signature="function WarVKFigureScene takes nothing returns nothing"
    script=once(script,signature,(SUPPORT/"actor.j").read_text(encoding="utf-8")+"\n"+signature)
    anchor="    call SetUnitAnimationByIndex(u, 23)"
    if not missing:script=once(script,anchor,anchor+"\n    call FilmActorRegister(u)")
    if shift:
        script=once(script,"local real x = -2194.0","local real x = -2189.0")
        script=once(script,"local real y = 1152.0","local real y = 1174.0")
    source=dest/"war3map.j";source.write_bytes(script.encode("utf-8"))
    checker=YDWE/"compiler/pjass/pjass-latest.exe"
    checked=subprocess.run([checker,YDWE/"compiler/jass/24/common.j",YDWE/"compiler/jass/24/blizzard.j",source],capture_output=True)
    (dest/"pjass.log").write_bytes(checked.stdout+checked.stderr);checked.check_returncode()
    guard="if (-not $out.StartsWith('D:"+chr(92)+"Video"+chr(92)+"GurreLieder_Cinema"+chr(92)+"claude"+chr(92)+"',"
    tool=once((SCRATCH/"mpq_patch.ps1").read_text(encoding="utf-8-sig"),guard,
              "if (-not $out.StartsWith('"+str(dest.resolve())+chr(92)+"',")
    copy=dest/"patch-map.ps1";copy.write_text(tool,encoding="utf-8-sig")
    out=dest/(name+".w3x")
    src=SOURCE/"figtest2.w3x"
    def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
    def patch(input_map,output_map,extra,entry):
        subprocess.run([PS,"-NoProfile","-ExecutionPolicy","Bypass","-File",copy,"-InputMap",input_map,
                        "-OutputMap",output_map,"-Script",source,"-AddFile",extra,"-AddName",entry],check=True)
    input_map=src
    if upright:
        # This exact archive has no war3map.w3u. Do not replace another map's object table.
        if sha(src)!="ce7a26701e3afd19e9b78f4f4126f2bc4d7ce138dcc2e0b08e532f3a39a71776":
            raise ValueError("inspect the new source map's unit data first")
        objects=dest/"war3map.w3u"
        objects.write_bytes(upright_footman())
        input_map=dest/"upright-base.w3x"
        patch(src,input_map,objects,"war3map.w3u")
    patch(input_map,out,DLL,"warvk_modules"+chr(92)+"wvk_film.dll")
    (dest/"map.json").write_text(json.dumps(dict(protocol=3,source=sha(src),map=sha(out),module=sha(DLL),script=sha(source),
        registered=not missing,upright=upright,placement=[-2189,1174] if shift else [-2194,1152]),indent=2))
    return out

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("name");p.add_argument("--compensated",action="store_true");p.add_argument("--missing",action="store_true")
    p.add_argument("--upright",action="store_true",help="set stock hfoo maxPitch and maxRoll to zero")
    a=p.parse_args();print(make(a.name,a.compensated,a.missing,a.upright))
