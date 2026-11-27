"""Build only the W1 x86 product and its selected tests, in the W1 work area."""
import os
from pathlib import Path
import subprocess
import sys

from rt_stage_e2 import available, lease

ROOT = Path(__file__).resolve().parents[1]
OUTPUT = Path("D:/Video/GurreLieder_Cinema/astra_w1")
BUILD = OUTPUT / "build32_w1_20261126"
LLVM = Path("E:/Dev/Toolchains/warvk-rh0-llvm-mingw-20260616/portable/llvm-mingw-20260616-ucrt-x86_64/bin")


def main():
    available()
    OUTPUT.mkdir(exist_ok=True)
    env = dict(os.environ, PATH=os.pathsep.join((str(LLVM), "E:/Dev/Vulkan SDK/Bin", os.environ["PATH"])))
    with lease("build"), (OUTPUT / "build.log").open("a", encoding="utf-8") as log:
        def run(args):
            available()
            subprocess.run(args, env=env, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT,
                           creationflags=subprocess.BELOW_NORMAL_PRIORITY_CLASS, check=True)
        if not (BUILD / "build.ninja").is_file():
            run(["meson", "setup", str(BUILD), "--cross-file", "build-win32-weather-llvm.txt",
                 "--buildtype=release", "--wrap-mode=nodownload",
                 "-Denable_d3d8=false", "-Denable_dxgi=false", "-Denable_d3d10=false", "-Denable_d3d11=false"])
        run(["ninja", "-C", str(BUILD), "-j2", *(sys.argv[1:] or ["src/d3d9/d3d9.dll"])])


if __name__ == "__main__":
    main()
