"""Rebuild only the stage A tree with the film host's cross configuration."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "build64_render_host_rt_20261123_a"
ART = ROOT / "AutoTest/artifacts/rt_stage_a"
TOOLCHAIN = Path("E:/Dev/Toolchains/warvk-rh0-llvm-mingw-20260616/portable/llvm-mingw-20260616-ucrt-x86_64/bin")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--lock", type=Path, required=True)
    args = parser.parse_args()
    lock = [sys.executable, "-I", str(args.lock.resolve())]
    paused = args.lock.resolve().with_name("PAUSE_HEAVY").exists
    if paused():
        print("PAUSE_HEAVY: build deferred")
        return 75
    result = subprocess.run([*lock, "acquire", "build", "astra-rt", "600"])
    if result.returncode:
        return result.returncode
    try:
        env = dict(os.environ)
        env["PATH"] = os.pathsep.join([str(TOOLCHAIN), "E:/Dev/Vulkan SDK/Bin", env["PATH"]])
        ART.mkdir(parents=True, exist_ok=True)
        with (ART / "build.log").open("a", encoding="utf8") as log:
            def run(cmd):
                if paused():
                    raise SystemExit("PAUSE_HEAVY: build deferred")
                print(*cmd, file=log, flush=True)
                subprocess.run(cmd, cwd=ROOT, env=env, check=True, stdout=log,
                               stderr=subprocess.STDOUT, creationflags=subprocess.BELOW_NORMAL_PRIORITY_CLASS)
            if not (BUILD / "build.ninja").exists():
                run([shutil.which("meson"), "setup", str(BUILD), "--wrap-mode=nodownload",
                     "--cross-file", "build-win64-render-host-llvm.txt", "--buildtype=release",
                     "-Dwarvk_render_host_core_dev=true", *["-Denable_" + api + "=false"
                     for api in ("dxgi", "d3d8", "d3d9", "d3d10", "d3d11")]])
            ninja = [shutil.which("ninja"), "-C", str(BUILD), "-j2"]
            run(ninja)
            run([*ninja, "-n"])
        return 0
    finally:
        subprocess.run([*lock, "release", "build", "astra-rt"], check=True)


if __name__ == "__main__":
    sys.exit(main())
