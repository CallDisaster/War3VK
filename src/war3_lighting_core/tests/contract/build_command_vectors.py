"""Build and run the world.lighting command vector generator (batch 2).

usage: python -I build_command_vectors.py <out-dir>

Compiles WarVK's command processor in its normal build with the x86 compiler
and flags of the game-side build, runs every sequence of the corpus in a
process of its own (public ids are never reused within a process) and
writes <out-dir>/world-lighting-commands-v1.json.
"""
import json
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[4]
sys.path.insert(0, str(ROOT / 'src/war3_lighting_core/tests/contract'))
sys.path.insert(0, str(ROOT / 'AutoTest'))
from build_contract_vectors import commit  # noqa: E402
from rt_stage_b import LLVM, SDK  # noqa: E402
from rt_stage_e2 import lease  # noqa: E402

# The game-side (x86) build's flags (build32 build.ninja, war3_japi_v1.cpp);
# linked statically so the x86 run does not pick up the x64 runtime DLLs.
FLAGS = ['-std=c++17', '-O3', '-msse', '-msse2', '-msse3', '-mfpmath=sse', '-Wno-macro-redefined', '-DNOMINMAX',
         '-D_WIN32_WINNT=0xa00', '-D_FILE_OFFSET_BITS=64', '-D_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_FAST',
         '-DDXVK_WSI_WIN32', '-pthread', '-w', '-static']
X86_BUILD = ROOT / 'build32_device_owner_f16_20261119_a'
INCLUDES = [ROOT / 'src/d3d9', ROOT / 'src/d3d9/war3', ROOT / 'include', ROOT / 'include/vulkan/include',
            ROOT / 'include/spirv/include', X86_BUILD, ROOT, Path('E:/Dev/Vulkan SDK/Include')]
SOURCES = [ROOT / 'src/war3_lighting_core/tests/contract/warvk_command_vectors.cpp',
           ROOT / 'src/d3d9/war3/japi/war3_japi_v1.cpp',
           ROOT / 'src/d3d9/war3/japi/war3_module_loader.cpp',
           ROOT / 'src/d3d9/war3/render/war3_weather_runtime.cpp']
QUIET = subprocess.CREATE_NO_WINDOW | subprocess.BELOW_NORMAL_PRIORITY_CLASS


def main():
    out = Path(sys.argv[1]).resolve()
    out.mkdir(parents=True, exist_ok=True)
    exe = out / 'warvk_command_vectors.exe'
    env = dict(os.environ, PATH=os.pathsep.join((str(LLVM), str(SDK), os.environ['PATH'])))
    # Outside functions the lighting commands never reach stay unresolved
    # (see the generator's header comment).
    command = [str(LLVM / 'i686-w64-mingw32-clang++.exe'), *FLAGS, *[f'-I{p}' for p in INCLUDES],
               *map(str, SOURCES), str(X86_BUILD / 'src/util/libutil.a'), '-Wl,-Xlink=-force:unresolved',
               '-o', str(exe)]
    with lease('build'):
        built = subprocess.run(command, cwd=out, env=env, capture_output=True, text=True, creationflags=QUIET)
    (out / 'build.log').write_text(built.stdout + built.stderr, encoding='utf-8')
    if built.returncode != 0:
        print('build failed, see', out / 'build.log')
        print((built.stdout + built.stderr)[-4000:])
        return 1

    def run(arg):
        r = subprocess.run([str(exe), arg], cwd=out, env=env, capture_output=True, text=True,
                           creationflags=QUIET, timeout=60)
        if r.returncode != 0:
            raise SystemExit(f'sequence {arg} failed with {r.returncode:#x}: {r.stderr[-400:]}')
        return r.stdout

    count = int(run('--count'))
    doc = {
        'schema': 'warvk-world-lighting-contract/1',
        'batch': 2,
        'generator': {'repository': 'WarVK (War3MapReforge Core/Base/Graphics/dxvk)',
                      'file': 'src/war3_lighting_core/tests/contract/warvk_command_vectors.cpp',
                      'commit': commit(), 'build': 'x86, game-side flags'},
        'initialState': json.loads(run('--initial')),
        'sequences': [json.loads(run(str(i))) for i in range(count)],
    }
    path = out / 'world-lighting-commands-v1.json'
    path.write_text(json.dumps(doc, ensure_ascii=True, separators=(',', ':')) + '\n', encoding='utf-8')
    steps = sum(len(s['steps']) for s in doc['sequences'])
    print(f'command vectors: {count} sequences, {steps} commands -> {path}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
