"""Build and run the world.lighting contract vector generator.

usage: python -I build_contract_vectors.py <out-dir>

Writes <out-dir>/world-lighting-v1.json from WarVK's own code (see
wlc_contract_vectors.cpp). Uses the x64 render host's compiler and flags, as
the equality test does, below normal priority under the shared build lease.
The generator commit recorded in the JSON is this repository's HEAD; a dirty
tree under src/war3_lighting_core or the originals is marked "-dirty".
"""
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[4]
sys.path.insert(0, str(ROOT / 'src/war3_lighting_core/tests'))
sys.path.insert(0, str(ROOT / 'AutoTest'))
from build_equality_test import FLAGS, INCLUDES, QUIET  # noqa: E402
from rt_stage_b import BUILD, LLVM, SDK  # noqa: E402
from rt_stage_e2 import lease  # noqa: E402

SOURCES = [ROOT / 'src/war3_lighting_core/tests/contract/wlc_contract_vectors.cpp',
           ROOT / 'src/war3_lighting_core/wlc_sun.cpp']
WATCHED = ['src/war3_lighting_core', 'src/d3d9/war3/effects/war3_sun_cycle.h', 'src/d3d9/d3d9_war3_settings.h',
           'src/d3d9/d3d9_war3_shadow_resources.cpp']


def commit():
    git = ['git', '-C', str(ROOT), '--no-optional-locks']
    head = subprocess.run([*git, 'rev-parse', '--short=12', 'HEAD'], capture_output=True, text=True).stdout.strip()
    dirty = subprocess.run([*git, 'status', '--porcelain', '--', *WATCHED], capture_output=True, text=True).stdout
    return head + ('-dirty' if dirty.strip() else '')


def main():
    out = Path(sys.argv[1]).resolve()
    out.mkdir(parents=True, exist_ok=True)
    exe = out / 'wlc_contract_vectors.exe'
    env = dict(os.environ, PATH=os.pathsep.join((str(LLVM), str(SDK), os.environ['PATH'])))
    command = [str(LLVM / 'x86_64-w64-mingw32-clang++.exe'), *FLAGS, *[f'-I{p}' for p in INCLUDES],
               *map(str, SOURCES), str(BUILD / 'src/util/libutil.a'), '-o', str(exe)]
    with lease('build'):
        built = subprocess.run(command, cwd=out, env=env, capture_output=True, text=True, creationflags=QUIET)
    (out / 'build.log').write_text(built.stdout + built.stderr, encoding='utf-8')
    if built.returncode != 0:
        print('build failed, see', out / 'build.log')
        print((built.stdout + built.stderr)[-4000:])
        return 1
    result = subprocess.run([str(exe), str(out / 'world-lighting-v1.json'), commit()], cwd=out, env=env,
                            capture_output=True, text=True, creationflags=QUIET, timeout=600)
    print(result.stdout.strip())
    return result.returncode


if __name__ == '__main__':
    sys.exit(main())
