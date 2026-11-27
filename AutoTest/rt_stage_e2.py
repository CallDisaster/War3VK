"""No-game renderer checks for Stage E2. All outputs stay in this stage."""
import argparse
import contextlib
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import time

import rt_stage_e as stage_e
from rt_stage_e import make_shot, compare_png, write, read, rows
from rt_stage_d2 import fixture
from rt_stage_b import BUILD, LLVM, SDK
from rt_stage_c import HOST

ART = stage_e.ART.parent / "rt_stage_e2"
ACCEPTED = stage_e.ART / "host" / HOST.name
LOCK = Path(r"D:/tmp/AppData/Administrator/Local/Temp/claude/a66d1abe2490ff62/0261171f-6707-49c0-8309-6ba7b932d19e/scratchpad/locks/lock.py")


def available():
    if LOCK.with_name("PAUSE_HEAVY").exists():
        raise RuntimeError("PAUSE_HEAVY is set")


@contextlib.contextmanager
def local_stream(kind, deadline=None):
    # The cooperative lock uses one queue ticket per owner. Only one local
    # requester may enter its queue at a time, including between film chunks.
    import ctypes
    from ctypes import wintypes
    k=ctypes.WinDLL("kernel32",use_last_error=True)
    k.CreateMutexW.argtypes=[ctypes.c_void_p,wintypes.BOOL,wintypes.LPCWSTR]
    k.CreateMutexW.restype=wintypes.HANDLE
    k.WaitForSingleObject.argtypes=[wintypes.HANDLE,wintypes.DWORD]
    k.ReleaseMutex.argtypes=k.CloseHandle.argtypes=[wintypes.HANDLE]
    guard=k.CreateMutexW(None,False,"Local"+chr(92)+"WarVK-stage-E2-"+kind)
    if not guard:raise ctypes.WinError(ctypes.get_last_error())
    try:
        timeout=0xffffffff if deadline is None else max(0,int((deadline-time.monotonic())*1000))
        result=k.WaitForSingleObject(guard,timeout)
        if result==258:raise TimeoutError("stage experiment time budget reached")
        if result not in (0,0x80):raise ctypes.WinError(ctypes.get_last_error())
        try:yield
        finally:k.ReleaseMutex(guard)
    finally:k.CloseHandle(guard)


@contextlib.contextmanager
def lease(kind, deadline=None):
    with local_stream(kind,deadline), cooperative_lease(kind,deadline):
        yield


@contextlib.contextmanager
def cooperative_lease(kind,deadline=None):
    command = [sys.executable, "-I", str(LOCK)]
    while True:
        available()
        remaining=600 if deadline is None else min(600,int(deadline-time.monotonic()))
        if remaining<=0:raise TimeoutError("stage experiment time budget reached")
        status = subprocess.run([*command, "acquire", kind, "astra-rt", str(remaining)]).returncode
        if status != 3:
            if status: raise RuntimeError("lock acquisition failed")
            break
    try:
        available()
        yield
    finally:
        subprocess.run([*command, "release", kind, "astra-rt"], check=True)


def build():
    env = dict(os.environ, PATH=os.pathsep.join((str(LLVM), str(SDK), os.environ["PATH"])))
    with lease("build"), (ART/"build.log").open("w") as log:
        subprocess.run(["ninja","-C",str(BUILD),"-j2"], env=env, check=True,
                       creationflags=subprocess.BELOW_NORMAL_PRIORITY_CLASS,stdout=log,stderr=subprocess.STDOUT)


def freeze(host, dest):
    dest.mkdir(exist_ok=False)
    copy=dest/host.name
    shutil.copy2(host,copy)
    digest=hashlib.sha256(copy.read_bytes()).hexdigest()
    if digest!=hashlib.sha256(host.read_bytes()).hexdigest():raise ValueError("checksum mismatch")
    (dest/"READY.txt").write_text(digest+"  "+host.name+chr(10))
    print(digest,flush=True)


def gels():
    build()
    stage_e.ART=ART
    if stage_e.execute_action(argparse.Namespace(action="tests")):raise RuntimeError("Meson tests failed")
    gel_parity("gel-parity",HOST)
    freeze(HOST,ART/"host-gels")


def gel_parity(name,host):
    from rt_stage_d import checked_name
    out=ART/checked_name(name)
    if out.exists():raise FileExistsError(out)
    cfg=make_shot(out/"config",3480,1,"A",[],False,8)
    for key,exe in (("accepted",ACCEPTED),("candidate",host)):
        dest=out/key
        dest.mkdir()
        fixture(LOCK,dest,cfg,host=exe,lease=lambda _:lease("game"))
    diff=compare_png(*[out/k/"capture/frame_000001.png" for k in ("accepted","candidate")])
    write(out/"parity.json",diff)
    if diff["different"]:raise RuntimeError(f"default gels changed pixels: {diff}")
    print(diff,flush=True)


def main():
    ART.mkdir(exist_ok=True)
    action=sys.argv[1]
    if action=="gels":gels()
    elif action=="gel-check":
        folder=ART/"host-gels";frozen=folder/HOST.name
        if hashlib.sha256(frozen.read_bytes()).hexdigest()!=(folder/"READY.txt").read_text().split()[0]:
            raise RuntimeError("frozen grading executable hash mismatch")
        gel_parity(sys.argv[2],frozen)
    elif action=="build":build()
    elif action=="tests":
        stage_e.ART=ART
        sys.exit(stage_e.execute_action(argparse.Namespace(action="tests")))
    else:raise ValueError(action)

if __name__=="__main__":main()
