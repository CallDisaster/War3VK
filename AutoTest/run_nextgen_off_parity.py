"""Compare untouched v1.30.00 and cinematic-disabled host output from frozen x86 fixtures."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

from run_nextgen_smoke import FRONT, HOST, LOCK, ROOT
from run_x64_scene_effects_gate import ENV_ALLOW, IsolatedRenderDesktop, check_launch, STREAM_ENV, COMMAND_RING_ENV

ARTIFACTS=ROOT/"AutoTest/artifacts"
RELEASE=FRONT.with_name("host.exe")
FIXTURES={
    "effects": ARTIFACTS/"x64-f6-scene-effects-p2-20261118-r1/scene-effects32.exe",
    "shadows": ARTIFACTS/"x64-f16-shadow-20261119-i7d2/shadow32.exe",
}


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output",type=Path,required=True)
    parser.add_argument("--release-host",type=Path,default=RELEASE)
    parser.add_argument("--host",type=Path,default=HOST)
    parser.add_argument("--candidate-first",action="store_true",help="Reverse arm order for timing comparisons")
    args=parser.parse_args()
    out=args.output.resolve()
    out.mkdir(parents=True)
    result={"schema":"warvk-cinematic-default-off-parity/v1","hosts":{},"fixtures":{},"ok":False}
    lock=[sys.executable,str(LOCK)]
    subprocess.run([*lock,"acquire","game","astra-gurre-parity","600"],check=True)
    try:
        with IsolatedRenderDesktop(restricted_medium=True) as desktop:
            for scenario,fixture in FIXTURES.items():
                arms={}
                order=[("release",args.release_host),("candidate",args.host)]
                if args.candidate_first:
                    order.reverse()
                for label,host in order:
                    folder=out/f"{scenario}-{label}"
                    folder.mkdir()
                    exe=folder/"fixture.exe"
                    dll=folder/"renderer.dll"
                    for src,dst in ((fixture,exe),(FRONT,dll),(host,folder/"host.exe")):
                        shutil.copyfile(src,dst)
                        assert sha(src)==sha(dst)
                    config=folder/"pipeline.conf"
                    config.write_text("")
                    env={k:v for k,v in os.environ.items() if k.upper() in ENV_ALLOW}
                    env.update(STREAM_ENV,**COMMAND_RING_ENV)
                    env.update(DXVK_LOG_PATH=str(folder),DXVK_CONFIG_FILE=str(config),WARVK_D3D9_ANNOTATIONS="1",
                               WARVK_D3D9_HOST_EXE=str(folder/"host.exe"),WARVK_D3D9_HOST_LOG=str(folder/"host.log"))
                    launch=desktop.run([exe,"--dll",dll,"--scenario","normal"],cwd=folder,
                        stdout_path=folder/"case.stdout",stderr_path=folder/"case.stderr",timeout_s=180,env=env)
                    check_launch(launch,desktop.desktop_name,desktop.input_before)
                    rows=[json.loads(s) for s in (folder/"case.stdout").read_text().splitlines() if s.startswith("{")]
                    report=next(r for r in rows if "fixture" in r.get("schema","") and "normalTeardown" in r)
                    assert report["ok"] and report["normalTeardown"] and not report["gameTouched"]
                    frames={p.name:sha(p) for p in sorted(folder.glob("frame-*.bgra"))}
                    assert frames
                    arms[label]=frames
                    result["hosts"][label]=sha(host)
                result["fixtures"][scenario]={"binary":sha(fixture),"frames":arms,"identical":arms["release"]==arms["candidate"]}
                assert result["fixtures"][scenario]["identical"],scenario
                print(f"{scenario}: {len(arms['candidate'])} identical complete BGRA frames")
            result["desktop"]=desktop.receipt
        result["ok"]=True
    finally:
        (out/"receipt.json").write_text(json.dumps(result,indent=2),encoding="utf8")
        subprocess.run([*lock,"release","game","astra-gurre-parity"],check=True)


if __name__=="__main__":
    main()
