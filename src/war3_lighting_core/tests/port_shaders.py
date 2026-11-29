"""Port WarVK's sun shadow shaders into the lighting core, check the port, compile SPIR-V.

usage: python -I port_shaders.py write    regenerate the generated GLSL bodies
       python -I port_shaders.py check    fail if a generated body no longer matches WarVK
       python -I port_shaders.py spirv    compile the core shaders to shaders/spirv/*.spv

The bodies are cut from WarVK's shaders as they are; only the resource
expressions change (DXVK's global sampler array becomes plain combined image
samplers). Anything else that differs fails the check, so the core keeps
WarVK's arithmetic line for line.
"""
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
FX = ROOT / 'subprojects/war3fx/shaders'
CORE = ROOT / 'src/war3_lighting_core/shaders'
GLSLANG = Path('E:/Dev/Vulkan SDK/Bin/glslangValidator.exe')
QUIET = subprocess.CREATE_NO_WINDOW | subprocess.BELOW_NORMAL_PRIORITY_CLASS

HEADER = ('// Copyright (C) 2026 CallDisaster\n'
          '// Audastra may use this file under LICENSE-AUDASTRA.md.\n'
          '// 由 tests/port_shaders.py 从 WarVK 的 {source} 生成，不要手改。\n'
          '// 与原文只差资源写法：DXVK 的全局采样器数组换成普通的组合图像采样器。\n\n')

# DXVK resource expression -> the core's combined image sampler.
RESOURCES = [
    (r'sampler2DArray\(\s*s_shadow,\s*s_samplers\[nonuniformEXT\(p_rawShadowSampler\)\]\)', 'u_shadowRaw'),
    (r'sampler2DArrayShadow\(\s*s_shadow,\s*s_samplers\[nonuniformEXT\(p_compareShadowSampler\)\]\)', 'u_shadowCompare'),
    (r'sampler2DArray\(\s*s_casterMask,\s*s_samplers\[nonuniformEXT\(p_rawShadowSampler\)\]\)', 'u_casterMask'),
    (r'sampler2D\(\s*u_alphaTex,\s*s_samplers\[nonuniformEXT\(p_samplerIndex\)\]\)', 'u_alphaTex'),
]
LEFTOVER = re.compile(r'\bs_samplers\b|\bs_shadow\b|\bs_casterMask\b|nonuniformEXT')


def common_part(number):
    text = (FX / 'war3_shadow_common.glsl').read_text(encoding='utf-8')
    match = re.search(r'#(?:el)?if WAR3_SHADOW_COMMON_PART == %d\n(.*?)(?=\n#elif|\n#endif)' % number, text, re.S)
    if not match:
        raise SystemExit(f'war3_shadow_common.glsl has no part {number}')
    return match.group(1)


def expand_common(text):
    pattern = re.compile(r'#define WAR3_SHADOW_COMMON_PART (\d)\n#include "war3_shadow_common.glsl"\n'
                         r'#undef WAR3_SHADOW_COMMON_PART\n')
    return pattern.sub(lambda m: common_part(int(m.group(1))) + '\n', text)


def drop_host_layer(text):
    # The x64 host's layered receiver (u_sunDir.w in -31..-16) has no use outside the host.
    return re.sub(r'#ifdef WARVK_HOST_LAYER_RECEIVER\n.*?#endif\n', '', text, flags=re.S)


def substitute(text):
    for pattern, name in RESOURCES:
        text = re.sub(pattern, name, text)
    leftover = LEFTOVER.search(text)
    if leftover:
        line = text.count('\n', 0, leftover.start()) + 1
        raise SystemExit(f'unported DXVK resource on generated line {line}: {leftover.group(0)}')
    return text


def receiver_body():
    lines = (FX / 'war3_shadow_receiver.frag').read_text(encoding='utf-8').split('\n')
    start = next(i for i, l in enumerate(lines) if l.startswith('bool validFloat('))
    end = next(i for i, l in enumerate(lines) if l.startswith('vec3 pointCubeNearestTexelRay('))
    while lines[end - 1].startswith('//') or not lines[end - 1].strip():
        end -= 1  # the comment above the first point-light function is not ours
    body = '\n'.join(lines[start:end]).rstrip() + '\n'
    return substitute(drop_host_layer(expand_common(body)))


def caster_body():
    lines = (FX / 'war3_shadow_caster_frag.frag').read_text(encoding='utf-8').split('\n')
    start = next(i for i, l in enumerate(lines) if l.startswith('bool finiteFloat('))
    return substitute('\n'.join(lines[start:]).rstrip() + '\n')


def caster_depth_bias():
    text = (FX / 'war3_shadow_caster_vert.vert').read_text(encoding='utf-8')
    match = re.search(r'void applyTerrainDepthBias\(inout vec4 clipPos\) \{\n.*?\n\}\n', text, re.S)
    if not match:
        raise SystemExit('war3_shadow_caster_vert.vert has no applyTerrainDepthBias')
    return match.group(0)


def caster_interface():
    return (FX / 'war3_shadow_caster_interface.h').read_text(encoding='utf-8')


GENERATED = {
    'wlc_csm_receiver_body.glsl': ('war3_shadow_receiver.frag', receiver_body),
    'wlc_shadow_caster_body.glsl': ('war3_shadow_caster_frag.frag', caster_body),
    'wlc_shadow_caster_bias.glsl': ('war3_shadow_caster_vert.vert', caster_depth_bias),
    'wlc_shadow_caster_interface.h': ('war3_shadow_caster_interface.h', caster_interface),
}
STAGES = {'wlc_sun_receiver.frag': 'frag', 'wlc_fullscreen.vert': 'vert',
          'wlc_shadow_caster.frag': 'frag', 'wlc_shadow_caster_mask.frag': 'frag',
          'wlc_shadow_caster_example.vert': 'vert'}


def expected(name):
    source, make = GENERATED[name]
    return HEADER.format(source=source) + make()


def write():
    CORE.mkdir(parents=True, exist_ok=True)
    for name in GENERATED:
        (CORE / name).write_text(expected(name), encoding='utf-8', newline='\n')
        print('wrote', name)
    return 0


def check():
    failed = 0
    for name in GENERATED:
        path = CORE / name
        have = path.read_text(encoding='utf-8') if path.exists() else None
        same = have == expected(name)
        print(('same ' if same else 'DIFFERENT ') + name)
        failed += not same
    return 1 if failed else 0


def spirv():
    out = CORE / 'spirv'
    out.mkdir(exist_ok=True)
    version = subprocess.run([str(GLSLANG), '--version'], capture_output=True, text=True, creationflags=QUIET)
    failed = 0
    for name, stage in STAGES.items():
        target = out / (name.replace('.', '_') + '.spv')
        result = subprocess.run([str(GLSLANG), '--quiet', '--target-env', 'vulkan1.3', '-S', stage,
                                 str(CORE / name), '-o', str(target)],
                                capture_output=True, text=True, creationflags=QUIET)
        print(('ok ' if result.returncode == 0 else 'FAILED ') + name, (result.stdout + result.stderr).strip())
        failed += result.returncode != 0
    (out / 'glslang_version.txt').write_text(version.stdout.split('\n')[0] + '\n', encoding='utf-8', newline='\n')
    return 1 if failed else 0


if __name__ == '__main__':
    action = sys.argv[1] if len(sys.argv) > 1 else 'check'
    sys.exit({'write': write, 'check': check, 'spirv': spirv}[action]())
