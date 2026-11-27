"""Build the host and the separate sandbox-only i686 module using the shared build lease."""
import argparse
import os
from pathlib import Path
import subprocess
import sys
import rt_stage_e2 as prior

ART=prior.ART.parent/"rt_stage_v"
ROOT=ART.parents[2]
HOST=prior.HOST
FROZEN_HOST=ART/"host-r3"/HOST.name
DLL=ART/"module-r3/wvk_film.dll"

def build():
    ART.mkdir(exist_ok=True)
    env=dict(os.environ,PATH=os.pathsep.join((str(prior.LLVM),str(prior.SDK),os.environ["PATH"])))
    DLL.parent.mkdir(exist_ok=True)
    with prior.lease("build"), (ART/"build.log").open("w") as log:
        prior.available()
        subprocess.run(["ninja","-j2","-C",str(prior.BUILD)],env=env,
                       creationflags=subprocess.BELOW_NORMAL_PRIORITY_CLASS,stdout=log,stderr=subprocess.STDOUT,check=True)
        # A second Ninja invocation cross-compiles only this map module, in the owned build tree.
        folder=prior.BUILD/"film-actor-i686"
        folder.mkdir(exist_ok=True)
        inputs=[ROOT/"AutoTest/film_clock/actor_module.cpp",
                ROOT/"tools/render_host/dxvk_core/nextgen/film_actor_clock.h",
                ROOT/"src/d3d9/war3/japi/warvk_module_abi.h",ROOT/"src/d3d9/jass/war3_game_struct.h"]
        def quote(p):return p.as_posix().replace("$","$$").replace(":","$:").replace(" ","$ ")
        cc=prior.LLVM/"i686-w64-mingw32-clang++.exe"
        file=folder/"build.ninja"
        spec=(f'rule dll\n  command = "{cc}" -std=c++17 -Os -static -shared -MMD -MF actor.d '
              f'"{inputs[0]}" -lbcrypt -o "$out"\n  depfile = actor.d\n  deps = gcc\n'
              f'build wvk_film.dll: dll '+ ' '.join(map(quote,inputs))+'\n')
        peer=ROOT/"AutoTest/film_clock/peer_test.cpp"
        spec+=(f'rule peer\n  command = "{cc}" -std=c++17 -Os -static -MMD -MF peer.d "{peer}" '
               f'-lbcrypt -o "$out"\n  depfile = peer.d\n  deps = gcc\n'
               'build film-peer-test.exe: peer '+ ' '.join(map(quote,[peer,*inputs]))+'\n')
        if not file.exists() or file.read_text()!=spec:file.write_text(spec)
        prior.available()
        subprocess.run(["ninja","-j2","-C",str(folder)],stdout=log,stderr=subprocess.STDOUT,check=True,
                       creationflags=subprocess.BELOW_NORMAL_PRIORITY_CLASS,env=env)
        import shutil
        shutil.copy2(folder/"wvk_film.dll",DLL)

if __name__=="__main__":
    action=argparse.ArgumentParser(description=__doc__)
    action.add_argument("action",choices=["build","tests","freeze"])
    args=action.parse_args()
    if args.action=="build":build()
    elif args.action=="tests":
        prior.stage_e.ART=ART
        result=prior.stage_e.execute_action(args)
        if result:sys.exit(result)
        driver=HOST.parent/"warvk-nextgen-film-capture-driver.exe"
        subprocess.run([sys.executable,"-B",ROOT/"AutoTest/test_rt_stage_v_capture.py",driver,"--peer"],check=True)
    else:prior.freeze(HOST,ART/"host-r3")
