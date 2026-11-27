"""Build the two participants under the shared lease; keep the SKY2 package together."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess

from rt_stage_b import BUILD, LLVM, ROOT, SDK
from rt_stage_e2 import available, lease
from w1_build import BUILD as BUILD32

OUT = Path("D:/Video/GurreLieder_Cinema/astra_sky/sky2")
BASE = Path("D:/Video/GurreLieder_Cinema/astra_w1/packages/17219d188ee54a8e")
HOST = "tools/render_host/dxvk_core/warvk-d3d9-host-dev.exe"
DLL = "src/d3d9/d3d9.dll"

def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

def build(tree, target, log):
    env = dict(os.environ, PATH=os.pathsep.join((str(LLVM),str(SDK),os.environ["PATH"])))
    with lease("build"), (OUT/log).open("a", encoding="utf-8") as stream:
        available()
        targets=[target] if isinstance(target,str) else target
        subprocess.run(["ninja","-C",str(tree),"-j2",*targets],cwd=ROOT,env=env,stdout=stream,
                       stderr=subprocess.STDOUT,creationflags=subprocess.BELOW_NORMAL_PRIORITY_CLASS,check=True)

def regress():
    tests=json.loads((BUILD/"meson-info/intro-tests.json").read_text(encoding="utf-8"))
    tests=[t for t in tests if t["name"].startswith(("warvk-nextgen-","warvk-rt-","warvk-game-sky-"))]
    targets=[Path(t["cmd"][0]).relative_to(BUILD).as_posix() for t in tests if Path(t["cmd"][0]).is_relative_to(BUILD)]
    build(BUILD,targets,"build64.log")
    env=dict(os.environ,PATH=os.pathsep.join((str(LLVM),str(SDK),os.environ["PATH"])),PYTHONDONTWRITEBYTECODE="1")
    with (OUT/"meson-tests.log").open("w",encoding="utf-8") as log:
        subprocess.run(["meson","test","--no-rebuild","-C",str(BUILD),"-j","2",*(t["name"] for t in tests)],
                       cwd=ROOT,env=env,stdout=log,stderr=subprocess.STDOUT,
                       creationflags=subprocess.BELOW_NORMAL_PRIORITY_CLASS,check=True)

def package():
    dest=OUT/"package"
    shutil.copytree(BASE,dest,dirs_exist_ok=True)
    shutil.copy2(BUILD32/DLL,dest/"d3d9.dll")
    shutil.copy2(BUILD/HOST,dest/"WarVK/x64/warvk-d3d9-host.exe")
    ini=dest/"WarVK/settings.ini"
    settings=ini.read_text(encoding="utf-8-sig")
    ini.write_text(settings.rstrip()+"\nphysicalSky.enabled=0\nphysicalSky.clouds=0\n",encoding="utf-8-sig")
    sums=dest/"WarVK/x64/SHA256SUMS.txt"
    sums.write_text("".join(f"{digest(p)}  {p.name}\n" for p in sorted(sums.parent.iterdir())
                            if p.is_file() and p!=sums),encoding="ascii")
    manifest={str(p.relative_to(dest)):digest(p) for p in sorted(dest.rglob("*")) if p.is_file()}
    assert manifest[r"WarVK\x64\warvk-d3d9-front.dll"]==digest(BASE/"WarVK/x64/warvk-d3d9-front.dll")
    (OUT/"package-sha256.json").write_text(json.dumps(manifest,indent=2)+"\n",encoding="utf-8")

if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("step",choices=["x86","x64","test","regress","package"])
    args=parser.parse_args()
    OUT.mkdir(parents=True,exist_ok=True)
    if args.step=="package":
        package()
    elif args.step=="regress":
        regress()
    elif args.step=="test":
        target="tools/render_host/dxvk_core/warvk-game-sky-contract.exe"
        build(BUILD,target,"build64.log")
        subprocess.run([BUILD/target],check=True)
    elif args.step=="x86":
        build(BUILD32,DLL,"build32.log")
    else:
        build(BUILD,HOST,"build64.log")
