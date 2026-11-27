"""Run Claude's unchanged run_s3.py --single on one reviewed map, under the game lease."""
import argparse
from contextlib import contextmanager
import json
import os
import secrets
import subprocess
import sys

from rt_stage_e2 import available, lease
from w1_game import MAP_FOLDER, OUTPUT, SANDBOX, SONNE, THR4, digest
from w1_maps import S3


@contextmanager
def registered_path(path, archive):
    if path.exists():
        yield
        return
    # run_va owns a fixed pathname for each key. Share the verified archive
    # across volumes without copying a map onto E: or replacing an existing map.
    if path.drive.casefold()==archive.drive.casefold():
        path.hardlink_to(archive)
    else:
        path.symlink_to(archive)
    own_link = path.lstat()
    try:
        yield
    finally:
        if path.exists() and os.path.samestat(path.lstat(), own_link) and path.samefile(archive):
            path.unlink()


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("map",choices=SONNE)
    parser.add_argument("--dry-run",action="store_true")
    args=parser.parse_args()
    identity=json.loads((OUTPUT/"w1e-verified.json").read_bytes())
    package=OUTPUT/"packages"/identity["candidate"][:16]
    for path,key in ((package/"d3d9.dll","candidate"), (package/"WarVK/x64/warvk-d3d9-front.dll","front"),
                     (package/"WarVK/x64/warvk-d3d9-host.exe","host"), (SANDBOX/"Game.dll","sandboxGame")):
        if digest(path)!=identity[key]:
            raise RuntimeError(f"W1e identity differs: {path}")
    name,sha=SONNE[args.map]
    path=MAP_FOLDER/name
    archive=(THR4.parent/name).resolve()
    source=path if path.exists() else archive
    if digest(source)!=sha:
        raise RuntimeError(f"unexpected map at {source}")
    script=(S3/"run_s3.py").resolve(strict=True)
    cmd=[sys.executable,"-B",str(script),str(package),args.map,"w1e"+secrets.token_hex(5),
         "--single","--seconds","100","--managed=","--extra-env","WARVK_LARGE_GEOSETS=0"]
    print(f"map={source} sha256={sha}",flush=True)
    print(subprocess.list2cmdline(cmd),flush=True)
    if args.dry_run:
        return
    available()
    with lease("game"):
        available()
        with registered_path(path,archive):
            if digest(path)!=sha:
                raise RuntimeError(f"registered map changed: {path}")
            env={k:v for k,v in os.environ.items() if not k.startswith("VA_")}
            subprocess.run(cmd,check=True,env=env)


if __name__=="__main__":
    main()
