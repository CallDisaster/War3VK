"""Build and run the lighting core's equality test against WarVK's originals.

usage: python -I build_equality_test.py <out-dir>

Uses the x64 render host's compiler and flags (AutoTest/rt_stage_b.py), below
normal priority under the shared build lease, and the host build's
src/util/libutil.a for the originals' logging and matrix inverse. Runs the test
once per environment the original CSM reads at startup.
"""
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'AutoTest'))
from rt_stage_b import BUILD, LLVM, SDK  # noqa: E402
from rt_stage_e2 import lease  # noqa: E402

FLAGS = ['-std=c++17', '-O3', '-msse', '-msse2', '-msse3', '-mfpmath=sse', '-Wno-macro-redefined', '-DNOMINMAX',
         '-D_WIN32_WINNT=0xa00', '-DDXVK_WSI_WIN32', '-pthread', '-Wall', '-Wextra',
         '-Wno-missing-field-initializers', '-Wno-unused-parameter', '-Wno-unused-const-variable',
         '-Wno-missing-braces', '-Wno-cast-function-type', '-Wno-unused-private-field']
INCLUDES = [ROOT / 'src/d3d9', ROOT / 'src/d3d9/war3', ROOT / 'include', ROOT / 'include/vulkan/include',
            ROOT / 'include/spirv/include', BUILD, ROOT, Path('E:/Dev/Vulkan SDK/Include')]
SOURCES = [ROOT / 'src/war3_lighting_core/tests/wlc_equality_test.cpp',
           ROOT / 'src/war3_lighting_core/wlc_csm.cpp',
           ROOT / 'src/war3_lighting_core/wlc_sun.cpp',
           ROOT / 'src/war3_lighting_core/wlc_receiver.cpp',
           ROOT / 'src/war3_lighting_core/wlc_caster.cpp',
           ROOT / 'src/war3_lighting_core/wlc_point.cpp',
           ROOT / 'src/d3d9/d3d9_war3_csm.cpp',
           ROOT / 'src/d3d9/war3/render/war3_point_shadow_cpu_plan.cpp']
ENVIRONMENTS = [{}, {'WARVK_CSM_OBLIQUE': '0'}, {'WARVK_CSM_OBLIQUE_MIN_DEG': '14'},
                {'WARVK_CSM_OBLIQUE_DIST': '1200', 'WARVK_CSM_OBLIQUE_MIN_DEG': '45'}]
QUIET = subprocess.CREATE_NO_WINDOW | subprocess.BELOW_NORMAL_PRIORITY_CLASS


def main():
    out = Path(sys.argv[1]).resolve()
    out.mkdir(parents=True, exist_ok=True)
    exe = out / 'wlc_equality_test.exe'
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
    failed = 0
    for extra in ENVIRONMENTS:
        run_env = dict(env)
        for key in ('WARVK_CSM_OBLIQUE', 'WARVK_CSM_OBLIQUE_DIST', 'WARVK_CSM_OBLIQUE_MIN_DEG'):
            run_env.pop(key, None)
        run_env.update(extra)
        result = subprocess.run([str(exe)], cwd=out, env=run_env, capture_output=True, text=True,
                                creationflags=QUIET, timeout=600)
        print(result.stdout.strip())
        failed += result.returncode != 0
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
