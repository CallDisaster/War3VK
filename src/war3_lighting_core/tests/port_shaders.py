"""Port WarVK's sun and point shadow shaders into the lighting core, check the port, compile SPIR-V.

usage: python -I port_shaders.py write    regenerate the generated GLSL bodies
       python -I port_shaders.py check    fail if a generated body no longer matches WarVK
       python -I port_shaders.py spirv    compile the core shaders to shaders/spirv/*.spv

The bodies are cut from WarVK's shaders as they are; only the resource
expressions change (DXVK's global sampler array becomes plain combined image
samplers). The point-light body also takes main's two pixel conventions (the
pixel centre and the NDC direction of row 0) from the specialization constants
main uses. Anything else that differs fails the check, so the core keeps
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
          '// 与原文只差资源写法：DXVK 的全局采样器数组换成普通的组合图像采样器。{extra}\n\n')
POINT_NOTE = '\n// 另外，像素中心和第 0 行的 NDC 方向改取与 main 相同的特化常量（WLC_PIXEL_CENTER、WLC_ROW0_IS_NDC_TOP）。'
TAIL_NOTE = ('\n// 这是原文 main 的点光结尾（main 的最后一个花括号除外），由 wlc_receiver.frag 在 main 里包含。'
             '\n// 去掉了原生模型光和屏幕空间接触光线两段（见 port_shaders.py 的 POINT_TAIL_CUTS）。')

# DXVK resource expression -> the core's combined image sampler.
RESOURCES = [
    (r'sampler2DArray\(\s*s_shadow,\s*s_samplers\[nonuniformEXT\(p_rawShadowSampler\)\]\)', 'u_shadowRaw'),
    (r'sampler2DArrayShadow\(\s*s_shadow,\s*s_samplers\[nonuniformEXT\(p_compareShadowSampler\)\]\)', 'u_shadowCompare'),
    (r'sampler2DArray\(\s*s_casterMask,\s*s_samplers\[nonuniformEXT\(p_rawShadowSampler\)\]\)', 'u_casterMask'),
    (r'sampler2D\(\s*u_alphaTex,\s*s_samplers\[nonuniformEXT\(p_samplerIndex\)\]\)', 'u_alphaTex'),
    (r'samplerCubeArray\(\s*s_pointShadow,\s*s_samplers\[nonuniformEXT\(pointShadow\.u_samplerIndex\)\]\)',
     'u_pointShadow'),
]
LEFTOVER = re.compile(r'\bs_samplers\b|\bs_shadow\b|\bs_casterMask\b|\bs_pointShadow\b|\bs_depth\b|nonuniformEXT')

# The point-light functions fetch single depth pixels and rebuild their
# positions. The core binds the depth as a plain 2D image and gives the pixel
# conventions as specialization constants, as main does (wlc_receiver.frag).
POINT_CONVENTIONS = [
    (r'textureSize\(\s*sampler2DArray\(s_depth,\s*s_samplers\[nonuniformEXT\(p_colorSampler\)\]\), 0\)',
     'textureSize(u_depth, 0)'),
    (r'texelFetch\(\s*sampler2DArray\(s_depth,\s*s_samplers\[nonuniformEXT\(p_colorSampler\)\]\),\s*'
     r'ivec3\(samplePix, 0\), 0\)', 'texelFetch(u_depth, samplePix, 0)'),
    (r'vec2 uvVp = \(vec2\(samplePix\) - vpMin\) / vpSize;',
     'vec2 uvVp = (vec2(samplePix) + vec2(WLC_PIXEL_CENTER) - vpMin) / vpSize;'),
    (r'(vec4 clip = vec4\(uvVp\.x \* 2\.0 - 1\.0,\n\s*)1\.0 - uvVp\.y \* 2\.0,',
     r'\1WLC_ROW0_IS_NDC_TOP ? 1.0 - uvVp.y * 2.0 : uvVp.y * 2.0 - 1.0,'),
]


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


def point_conventions(text):
    for pattern, replacement in POINT_CONVENTIONS:
        text, count = re.subn(pattern, replacement, text)
        if count != 1:
            raise SystemExit(f'point convention matched {count} times, expected once: {pattern}')
    return text


def point_body():
    lines = (FX / 'war3_shadow_receiver.frag').read_text(encoding='utf-8').split('\n')
    start = next(i for i, l in enumerate(lines) if l.startswith('vec3 pointCubeNearestTexelRay('))
    while lines[start - 1].startswith('//'):
        start -= 1  # the comment above it is this function's
    end = next(i for i, l in enumerate(lines) if l.startswith('float tracePointContactRay('))
    while lines[end - 1].startswith('//') or not lines[end - 1].strip():
        end -= 1  # the contact rays (off by default in WarVK) are not ported
    body = '\n'.join(lines[start:end]).rstrip() + '\n'
    return substitute(point_conventions(body))


# Main's point-light tail, from "if (!pointLightsEnabled)" to the end of main,
# without the two parts the core does not have: the native model lights (the
# core's LightBlock u_pad fields are always 0, and WarVK takes this path only
# when they are not) and the screen-space contact rays (off by default in WarVK).
POINT_TAIL_CUTS = [
    r'  // Four actual FFP endpoints:.*?\n    accumLight \+= \(resolved - col\.rgb\) \* mul;\n  \}\n',
    r'      if \(nativeValid && i >= nativeSlot && i-nativeSlot < nativeCount\) continue;\n',
    r'          uint pointRayMaxLights = .*?pointShadowFactor = min\(pointShadowFactor, contactFactor\);\n'
    r'              \}\n          \}\n\n',
]


def point_tail():
    lines = (FX / 'war3_shadow_receiver.frag').read_text(encoding='utf-8').rstrip().split('\n')
    start = next(i for i, l in enumerate(lines) if l == '  if (!pointLightsEnabled) {')
    if lines[-1] != '}':
        raise SystemExit('war3_shadow_receiver.frag no longer ends with main')
    text = '\n'.join(lines[start:-1]) + '\n'
    for pattern in POINT_TAIL_CUTS:
        text, count = re.subn(pattern, '', text, flags=re.S)
        if count != 1:
            raise SystemExit(f'point tail cut matched {count} times, expected once: {pattern}')
    return substitute(text)


def point_caster_body():
    lines = (FX / 'war3_shadow_caster_point_frag.frag').read_text(encoding='utf-8').split('\n')
    start = next(i for i, l in enumerate(lines) if l.startswith('float hash12('))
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
    'wlc_point_receiver_body.glsl': ('war3_shadow_receiver.frag', point_body),
    'wlc_point_receiver_tail.glsl': ('war3_shadow_receiver.frag', point_tail),
    'wlc_shadow_caster_point_body.glsl': ('war3_shadow_caster_point_frag.frag', point_caster_body),
}
STAGES = {'wlc_sun_receiver.frag': 'frag', 'wlc_fullscreen.vert': 'vert',
          'wlc_shadow_caster.frag': 'frag', 'wlc_shadow_caster_mask.frag': 'frag',
          'wlc_shadow_caster_example.vert': 'vert', 'wlc_receiver.frag': 'frag',
          'wlc_shadow_caster_point.frag': 'frag'}


def expected(name):
    source, make = GENERATED[name]
    extra = POINT_NOTE if make is point_body else (TAIL_NOTE if make is point_tail else '')
    return HEADER.format(source=source, extra=extra) + make()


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
