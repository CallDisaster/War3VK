# This executable uses the same dxvk_lib as the shipping renderer, but does not
# link D3D9, Game.dll hooks, JASS, ImGui, or StormBreaker. The root build owns the
# opt-in option and includes this subdirectory only after src/ has been defined.
if not get_option('warvk_render_host_core_dev')
  error('DXVK core host is an explicit development-only target')
endif
if platform != 'windows' or cpu_family != 'x86_64'
  error('DXVK core host requires a Windows x86_64 build')
endif
if get_option('enable_d3d9')
  error('DXVK core host must use enable_d3d9=false; x86 game hooks are not portable')
endif

render_host_core = executable('warvk-dxvk-core-host',
  files('main.cpp'),
  dependencies: [dxvk_dep, vkcommon_dep, dxbc_spirv_dep, lib_gdi32, dependency('threads')],
  install: false,
)

render_host_deadline_test = executable('warvk-condition-deadline-test',
  files('../../../AutoTest/test_condition_variable_deadline.cpp'),
  dependencies: [dependency('threads')], install: false)
test('warvk-condition-deadline', render_host_deadline_test, timeout: 30)

# Same production libraries; real x86 commands arrive on a distinct lab channel.
# Not linked into shipping DLLs, and not the product's asynchronous owner yet.
render_host_buffers = executable('warvk-dxvk-buffer-host',
  files('buffer_host_main.cpp', 'buffer_backend.cpp', '../buffer_commands.cpp',
        '../protocol.cpp', '../win32_transport.cpp', '../win32_security.cpp'),
  dependencies: [dxvk_dep, vkcommon_dep, dxbc_spirv_dep, lib_gdi32,
                 cpp.find_library('bcrypt'), cpp.find_library('advapi32'), dependency('threads')],
  link_args: ['-municode'],
  install: false,
)

# Genuine D3D9 programmable-subset consumer. DXSO and its extracted SPIR-V
# helpers are the same objects linked into shipping D3D9, not copied shaders.
# CPU-only test of the exact canonical owner used by both shipping D3D9 and
# the x64 host. The orchestration runner launches it on its non-input Desktop.
render_host_shader_cache_test = executable('warvk-dxso-shader-cache-test',
  files('../../../AutoTest/test_dxso_shader_module_cache.cpp',
        '../../../src/d3d9/d3d9_options.cpp'),
  dependencies: [dxso_dep, dxvk_dep, vkcommon_dep, dxbc_spirv_dep, lib_gdi32, dependency('threads')],
  install: false,
)

# Original fixed-function source, original generated uber variants. This
# executable only compiles captured keys; adding it does NOT claim that the
# programmable-subset remote host can already execute fixed-function draws.
ff_key_stock_headers = glsl_generator.process(files(
  '../../../src/d3d9/shaders/d3d9_fixed_function_vert.vert',
  '../../../src/d3d9/shaders/d3d9_fixed_function_frag.frag'))
ff_key_skin_args = [
  '--quiet', '--target-env', 'vulkan1.3',
  '--vn', 'd3d9_war3_gpu_skin_fixed_function_vert',
  '--depfile', '@DEPFILE@', '-DD3D9_WAR3_GPU_SKIN=1',
  '@INPUT@', '-o', '@OUTPUT@',
]
if get_option('debug')
  ff_key_skin_args += ['-gVS']
endif
ff_key_skin_header = custom_target('host-d3d9-war3-gpu-skin-ff-vs',
  input: '../../../src/d3d9/shaders/d3d9_fixed_function_vert.vert',
  output: 'd3d9_war3_gpu_skin_fixed_function_vert.h',
  depfile: 'd3d9_war3_gpu_skin_fixed_function_vert.h.d',
  command: [glsl_compiler] + ff_key_skin_args)
render_host_ff_key_compile = executable('warvk-ff-key-compile',
  files('ff_key_compile_main.cpp', '../../../src/d3d9/d3d9_fixed_function.cpp',
        '../../../src/d3d9/d3d9_options.cpp'),
  ff_key_stock_headers, ff_key_skin_header,
  dependencies: [dxso_dep, dxvk_dep, vkcommon_dep, dxbc_spirv_dep,
                 lib_gdi32, dependency('threads')],
  link_args: ['-municode'],
  install: false)

# Effect executors: the sources the x86 in-process passes wrap, with their
# shaders. Nothing else of src/d3d9/war3 is built here.
host_effect_glsl = generator(glsl_compiler,
  output: ['@BASENAME@.h'], depfile: '@BASENAME@.h.d',
  arguments: glsl_args + ['-DWARVK_HOST_LAYER_RECEIVER=1'])
render_host_executor_headers = host_effect_glsl.process(war3fx_executor_shaders)
ff_shader_dir = meson.project_source_root() / 'src/d3d9/shaders'
water_glsl = generator(glsl_compiler,
  output: ['@BASENAME@.h'], depfile: '@BASENAME@.h.d',
  arguments: glsl_args + ['-I' + ff_shader_dir])
water_templates = war3fx.get_variable('war3fx_water_in_place')
water_stages = []
foreach stage : [['vert', 'war3_water_in_place_vert'], ['frag', 'war3_water_in_place']]
  # The original stage supplies position, lighting, texture stages, fog and alpha test.
  # Keep a single definition of that contract for both pipelines.
  ff_stage = import('fs').read(ff_shader_dir / ('d3d9_fixed_function_' + stage[0] + '.' + stage[0]))
  water_stages += [configure_file(input: water_templates[water_stages.length()],
    output: stage[1] + '.' + stage[0],
    configuration: {'FIXED_FUNCTION': ff_stage.replace('void main()', 'void gameFixedFunction()')})]
endforeach
# Map-authored surface materials on the game's draws: the original stages
# again, the fragment's texture stages reading an unlit diffuse.
material_templates = war3fx.get_variable('war3fx_surface_material')
material_stages = []
foreach stage : [['vert', 'war3_surface_material_vert'], ['frag', 'war3_surface_material']]
  ff_stage = import('fs').read(ff_shader_dir / ('d3d9_fixed_function_' + stage[0] + '.' + stage[0]))
  ff_stage = ff_stage.replace('void main()', 'void gameFixedFunction()')
  if stage[0] == 'frag'
    ff_stage = ff_stage.replace('layout(location = 9) in vec4 in_Color0;',
                                'layout(location = 9) in vec4 stock_Color0;\nvec4 in_Color0;')
    if not ff_stage.contains('in vec4 stock_Color0;')
      error('the fixed-function fragment stage no longer declares in_Color0 at location 9')
    endif
  endif
  material_stages += [configure_file(input: material_templates[material_stages.length()],
    output: stage[1] + '.' + stage[0], configuration: {'FIXED_FUNCTION': ff_stage})]
endforeach
# The same fragment stage with layered detail (a mask over up to four detail
# sets), a shader of its own so the single-detail one keeps its registers.
material_splat_header = custom_target('host-surface-material-splat',
  input: material_stages[1], output: 'war3_surface_material_splat.h', depfile: 'war3_surface_material_splat.h.d',
  command: [glsl_compiler, '--quiet', '--target-env', 'vulkan1.3', '--vn', 'war3_surface_material_splat',
    '--depfile', '@DEPFILE@', '-DWARVK_MATERIAL_SPLAT=1', '-I' + ff_shader_dir, '@INPUT@', '-o', '@OUTPUT@'])
cinema_shader_dir = meson.project_source_root() / 'subprojects/war3fx/shaders'
water_cinema_header = custom_target('host-cinematic-water',
  input: water_stages[1], output: 'war3_cinematic_water.h', depfile: 'war3_cinematic_water.h.d',
  command: [glsl_compiler, '--quiet', '--target-env', 'vulkan1.3', '--vn', 'war3_cinematic_water',
    '--depfile', '@DEPFILE@', '-DWARVK_CINEMATIC_SKY=1', '-I' + ff_shader_dir, '-I' + cinema_shader_dir, '@INPUT@', '-o', '@OUTPUT@'])
cinema_headers = []
foreach shader : war3fx.get_variable('war3fx_nextgen_shaders')
  filename = import('fs').name(shader)
  parts = filename.split('.')
  symbol = parts[0]
  if symbol.startswith('war3_gltf_')
    symbol += '_' + parts[1]
  endif
  cinema_headers += [custom_target(symbol, input: shader, output: symbol + '.h', depfile: symbol + '.h.d',
    command: [glsl_compiler, '--quiet', '--target-env', 'vulkan1.3', '--vn', symbol, '--depfile', '@DEPFILE@',
      '-I' + cinema_shader_dir, '@INPUT@', '-o', '@OUTPUT@'])]
endforeach
cinema_cpu = files('nextgen/nextgen_json.cpp','nextgen/nextgen_config.cpp','nextgen/wic_image_io.cpp',
  'nextgen/gltf_loader.cpp','nextgen/procedural_scene.cpp','nextgen/cinematic_director.cpp')
cinema_args = ['-DWARVK_SHADER_SOURCE_DIR="' + cinema_shader_dir + '"']
ray_shader = custom_target('warvk-rt-query-spv',
  output: 'warvk_rt_query.h', depfile: 'warvk_rt_query.h.d',
  command: [glsl_compiler, '--quiet', '--target-env', 'vulkan1.3', '--vn', 'warvk_rt_query',
    '--depfile', '@DEPFILE@', cinema_shader_dir / 'warvk_rt_query.comp', '-o', '@OUTPUT@'])
environment_src = custom_target('warvk-environment-source',
  depfile: 'warvk_environment.d',
  output: 'warvk_environment.comp', command: [find_program('python', native: true), '-B',
    files('nextgen/generate_environment_shader.py'), cinema_shader_dir / 'war3_volumetric_clouds.comp',
    cinema_shader_dir / 'war3_sky_common.glsl', '@OUTPUT@', '@DEPFILE@'])
direct_headers = [custom_target('warvk-environment-spv', input: environment_src, output: 'warvk_environment.h',
  depfile: 'warvk_environment.h.d', command: [glsl_compiler,'--quiet','--target-env','vulkan1.3',
    '--vn','warvk_environment','--depfile','@DEPFILE@','-I' + cinema_shader_dir,'@INPUT@','-o','@OUTPUT@'])]
foreach part : ['dome.comp','composite.frag','exposure.comp','resolve.comp','ambient.comp','starlight.comp']
  sym = 'warvk_catalog_' + part.split('.')[0]
  direct_headers += [custom_target(sym,output: sym + '.h',depfile: sym + '.d',
    command: [glsl_compiler,'--quiet','--target-env','vulkan1.3','--vn',sym,'--depfile','@DEPFILE@',
      '-I' + cinema_shader_dir,cinema_shader_dir / ('warvk_catalog_' + part),'-o','@OUTPUT@'])]
endforeach
foreach part : ['multiple','view','aerial','glare']
  sym = 'warvk_catalog_' + part
  night_src = custom_target(sym + '-source', output: sym + '.comp', depfile: sym + '-source.d',
    command: [find_program('python', native: true), '-B', files('nextgen/generate_spectral_variant.py'),
      'night_' + part, cinema_shader_dir / ('warvk_spectral_' + part + '.comp'), '@OUTPUT@', '@DEPFILE@'])
  direct_headers += [custom_target(sym, input: night_src, output: sym + '.h', depfile: sym + '.d',
    command: [glsl_compiler,'--quiet','--target-env','vulkan1.3','--vn',sym,'--depfile','@DEPFILE@',
      '-I' + cinema_shader_dir,'@INPUT@','-o','@OUTPUT@'])]
endforeach
foreach part : ['columns.comp','multiple.comp','solar.comp','view.comp','resolve.comp','aerial.comp','meter.comp','ambient.comp','exposure.comp','composite.frag','import.frag','linear.frag','bloom.frag','glare.comp','mist.comp','mist_resolve.frag','sea.comp','sea_environment.comp','billows.comp','sea_irradiance.comp']
  sym = 'warvk_spectral_' + part.split('.')[0]
  direct_headers += [custom_target(sym, output: sym + '.h', depfile: sym + '.h.d',
    command: [glsl_compiler,'--quiet','--target-env','vulkan1.3','--vn',sym,'--depfile','@DEPFILE@',
      '-I' + cinema_shader_dir,cinema_shader_dir / ('warvk_spectral_' + part),'-o','@OUTPUT@'])]
endforeach
foreach variant : ['cloud','environment','water','raster','surface','grade','catalog_grade','catalog_raster','catalog_surface']
  catalog_variant = variant.startswith('catalog_')
  water_variant = variant == 'water'
  symbol = catalog_variant ? 'warvk_' + variant : 'warvk_spectral_' + variant
  ext = variant in ['water','surface','raster','grade'] or catalog_variant ? 'frag' : 'comp'
  input_src = water_variant ? water_stages[1] : cinema_shader_dir / 'war3_volumetric_clouds.comp'
  if variant in ['surface','raster','catalog_raster','catalog_surface']
    input_src = cinema_shader_dir / (variant in ['surface','catalog_surface'] ? 'warvk_rt_surface.frag' : 'war3_gltf_pbr.frag')
  endif
  if variant in ['grade','catalog_grade']
    input_src = cinema_shader_dir / 'war3_cinematic_grade.frag'
  endif
  spectral_source = custom_target(symbol + '-source',output: symbol + '.' + ext,depfile: symbol + '-source.d',
    command: [find_program('python',native:true),'-B',files('nextgen/generate_spectral_variant.py'),variant,input_src,'@OUTPUT@','@DEPFILE@'])
  flags = water_variant ? ['-DWARVK_CINEMATIC_SKY=1','-I' + ff_shader_dir] : []
  if variant in ['surface','catalog_surface']
    flags += ['-DTRANSPORT_SURFACE=1']
  endif
  direct_headers += [custom_target(symbol, input: spectral_source,output: symbol + '.h',depfile: symbol + '.h.d',
    command: [glsl_compiler,'--quiet','--target-env','vulkan1.3','--vn',symbol,'--depfile','@DEPFILE@',
      '-I' + cinema_shader_dir] + flags + ['@INPUT@','-o','@OUTPUT@'])]
endforeach
spectral_disc_source = custom_target('spectral-disc-source', output: 'warvk_spectral_disc.comp', depfile: 'spectral-disc-source.d',
  command: [find_program('python', native: true), '-B', files('nextgen/generate_spectral_variant.py'),
    'disc', cinema_shader_dir / 'warvk_rt_direct.comp', '@OUTPUT@', '@DEPFILE@'])
aerial_src = custom_target('warvk-aerial-source', depfile: 'warvk_aerial.d', output: 'warvk_aerial.frag',
  command: [find_program('python', native: true), '-B',files('nextgen/generate_environment_shader.py'),
    'aerial',cinema_shader_dir / 'war3_sky_composite.frag','@OUTPUT@','@DEPFILE@'])
direct_headers += [custom_target('warvk-aerial-spv',input: aerial_src,output: 'warvk_aerial.h',
  depfile: 'warvk_aerial.h.d',command: [glsl_compiler,'--quiet','--target-env','vulkan1.3','--vn','warvk_aerial',
  '--depfile','@DEPFILE@','-I' + cinema_shader_dir,'@INPUT@','-o','@OUTPUT@'])]
foreach stage : [['trace_depth','comp','trace_depth'],['compact','frag','compact'],['reconstruct','comp','reconstruct'],['reconstruct_terms','comp','reconstruct'],['importance','comp','importance'],['fill','comp','fill'],['d2_specular','comp','fill'],['surface','frag','surface'],['transport_surface','frag','surface'],['surface_witness','frag','surface'],['restore','frag','restore'],['linear_restore','frag','restore'],['protect','frag','restore'],['direct','comp','direct'],['coverage','comp','direct'],['audit','comp','direct'],['terms','comp','direct']]
  sym = 'warvk_rt_' + stage[0]
  flags = stage[0] == 'audit' ? ['-DDIRECT_AUDIT=1'] : []
  if stage[0] == 'terms' or stage[0] == 'reconstruct_terms'
    flags += ['-DTRANSPORT_TERMS=1']
  endif
  if stage[0] == 'coverage'
    flags += ['-DCOVERAGE_TILE=1']
  endif
  if stage[0] == 'd2_specular'
    flags += ['-DD2_SPECULAR=1']
  endif
  if stage[0] == 'transport_surface'
    flags += ['-DTRANSPORT_SURFACE=1']
  endif
  if stage[0] == 'surface_witness'
    flags += ['-DFILL_WITNESS=1']
  endif
  if stage[0] == 'linear_restore'
    flags += ['-DLINEAR_LIGHT=1']
  endif
  if stage[0] == 'protect'
    flags += ['-DPRESERVE_LEGACY=1']
  endif
  if stage[2] == 'direct'
    spectral_sym = 'warvk_spectral_' + stage[0]
    direct_headers += [custom_target(spectral_sym, input: spectral_disc_source, output: spectral_sym + '.h', depfile: spectral_sym + '.d',
      command: [glsl_compiler,'--quiet','--target-env','vulkan1.3','--vn',spectral_sym,'--depfile','@DEPFILE@',
        '-I' + cinema_shader_dir] + flags + ['@INPUT@','-o','@OUTPUT@'])]
  endif
  direct_headers += [custom_target(sym,
    output: sym + '.h', depfile: sym + '.h.d', command: [glsl_compiler,'--quiet','--target-env','vulkan1.3',
    '--vn',sym,'--depfile','@DEPFILE@','-I' + cinema_shader_dir] + flags + [cinema_shader_dir / ('warvk_rt_' + stage[2] + '.' + stage[1]),'-o','@OUTPUT@'])]
endforeach
sun_shader = custom_target('warvk-rt-sun-spv', output: 'warvk_rt_sun.h', depfile: 'warvk_rt_sun.h.d',
  command: [glsl_compiler, '--quiet', '--target-env', 'vulkan1.3', '--vn', 'warvk_rt_sun',
    '--depfile', '@DEPFILE@', cinema_shader_dir / 'warvk_rt_sun.comp', '-o', '@OUTPUT@'])
host_link_deps = [dxso_dep, dxvk_dep, vkcommon_dep, dxbc_spirv_dep, lib_gdi32,
  cpp.find_library('bcrypt'), cpp.find_library('advapi32'), cpp.find_library('psapi'),
  cpp.find_library('user32'), cpp.find_library('ole32'), cpp.find_library('windowscodecs'), dependency('threads')]
render_host_d3d9 = executable('warvk-d3d9-host-dev',
  sun_shader, direct_headers, files('rt/core/direct_query.cpp','nextgen/direct_lighting.cpp', 'rt/core/triangle_scene.cpp','rt/core/indexed_scene.cpp','nextgen/scene_experiment.cpp','nextgen/scene_reference.cpp'),
  ray_shader, files('rt/ray_dxvk.cpp', 'rt/core/scene.cpp', 'rt/core/query_resources.cpp', 'rt/core/query.cpp', 'rt_device_test.cpp'),
  cinema_cpu, water_cinema_header, cinema_headers,
  files('nextgen/nextgen_runtime.cpp','nextgen/game_sky.cpp','nextgen/sky_atmosphere_pass.cpp','nextgen/catalog_sky.cpp','nextgen/shader_hot_reload.cpp','nextgen/cinema_gpu.cpp'),
  files('nextgen/volumetric_clouds_pass.cpp','nextgen/cloud_trace.cpp'),
  files('nextgen/gltf_scene_pass.cpp','nextgen/scene_assets.cpp'),
  files('rt/film_timers.cpp','rt/geometry_observer.cpp','rt/world_locations.cpp','rt/blocker_witness.cpp','rt/scene_fixture.cpp','rt/game_sky_fixture.cpp'),
  ff_key_stock_headers, ff_key_skin_header, render_host_executor_headers, water_glsl.process(water_stages),
  water_glsl.process(material_stages), material_splat_header,
  files('../../../src/d3d9/war3/effects/war3_snow_executor.cpp',
        '../../../src/d3d9/war3/effects/war3_ssao_executor.cpp',
        '../../../src/d3d9/war3/effects/war3_aa_executor.cpp',
        '../../../src/d3d9/war3/effects/war3_bloom_executor.cpp',
        '../../../src/d3d9/war3/render/war3_tracked_vk_pipeline.cpp'),
  # Phase 4c: the shadow pass itself, the same sources as the x86 device, with
  # the CPU helpers it owns. What it reads from the x86 data layer and reports
  # to diagnostics is provided by shadow_host_services.cpp.
  files('../../../src/d3d9/d3d9_war3_shadow.cpp',
        '../../../src/d3d9/d3d9_war3_shadow_resources.cpp',
        '../../../src/d3d9/d3d9_war3_shadow_outline.cpp',
        '../../../src/d3d9/d3d9_war3_csm.cpp',
        '../../../src/d3d9/war3/render/war3_gpu_workload_governor.cpp',
        '../../../src/d3d9/war3/render/war3_hybrid_ray_tracing.cpp',
        '../../../src/d3d9/war3/render/war3_point_shadow_cpu_plan.cpp',
        '../../../src/d3d9/war3/render/war3_shadow_replay_validation.cpp',
        '../../../src/d3d9/war3/state/war3_fog_volume.cpp',
        'shadow_host_services.cpp', 'shadow_before_ui.cpp', 'evidence_recorder.cpp'),
  # Phase 4d: the volumetric light pass, as is, with the CPU helper it owns. It
  # reads the shadow pass above and nothing else of the device.
  files('../../../src/d3d9/d3d9_war3_volumetric_light.cpp',
        '../../../src/d3d9/war3/render/war3_volumetric_shader_work_admission.cpp'),
  # The water surface pass: it reads the shadow pass's water images.
  files('../../../src/d3d9/d3d9_war3_water.cpp', 'water_in_place.cpp', 'water_mirror.cpp'),
  # What the picture hides, for the game's visible lists.
  files('occlusion_depth.cpp'),
  # The map's surface materials (src/d3d9/war3/effects/war3_surface_materials.h).
  files('surface_materials.cpp'),
  files('../../../src/d3d9/d3d9_fixed_function.cpp','d3d9_host_main.cpp', 'd3d9_backend.cpp', 'd3d9_factory.cpp', 'host_surface_target.cpp', '../protocol.cpp',
        '../win32_transport.cpp', '../win32_security.cpp', '../process_memory_probe.cpp',
        '../../../src/d3d9/d3d9_options.cpp', '../../../src/d3d9/d3d9_adapter.cpp',
        '../../../src/d3d9/d3d9_format.cpp', '../../../src/d3d9/d3d9_monitor.cpp',
        '../../../src/d3d9/d3d9_names.cpp'),
  dependencies: host_link_deps,
  # The shadow pass includes war3 headers the way the x86 DLL builds them.
  include_directories: [include_directories('../../../src/d3d9', '../../../src/d3d9/war3')],
  cpp_args: cinema_args,
  link_args: ['-municode'],
  install: false,
)

# Both names exercise the same production device factory and command stream.
ray_device_test = executable('warvk-rt-device-test',
  objects: render_host_d3d9.extract_all_objects(recursive: true),
  dependencies: host_link_deps,
  link_args: ['-municode'], install: false)

nextgen_unit = executable('warvk-nextgen-unit-test', cinema_cpu, files('../../../AutoTest/test_nextgen_unit.cpp'),
  cpp_args: cinema_args, dependencies: [dxvk_dep, cpp.find_library('ole32'), cpp.find_library('windowscodecs')],
  install: false)
test('warvk-nextgen-unit-test', nextgen_unit, timeout: 30)

rt_census = executable('warvk-rt-asset-census', cinema_cpu,
  files('nextgen/scene_assets.cpp','rt/asset_census.cpp'),
  dependencies: [dxvk_dep, cpp.find_library('ole32'), cpp.find_library('windowscodecs')],
  cpp_args: cinema_args, link_args: ['-municode'], install: false)

rt_geometry_test = executable('warvk-rt-geometry-test',
  files('rt/geometry_observer.cpp','rt/world_locations.cpp','rt/blocker_witness.cpp','nextgen/nextgen_json.cpp','nextgen/wic_image_io.cpp',
        '../../../AutoTest/test_rt_stage_a_geometry.cpp'),
  dependencies: [dxvk_dep,cpp.find_library('ole32'),cpp.find_library('windowscodecs')], install: false)
test('warvk-rt-geometry-test', rt_geometry_test)
rt_material_test = executable('warvk-rt-material-test',
  files('rt/geometry_observer.cpp','rt/world_locations.cpp','rt/blocker_witness.cpp','nextgen/nextgen_json.cpp',
        '../../../AutoTest/test_rt_stage_c_material.cpp'),
  dependencies: [dxvk_dep], install: false)
test('warvk-rt-material-test', rt_material_test)
test('warvk-rt-stage-c-contract', find_program('python', native: true),
  args: ['-B', meson.project_source_root() / 'AutoTest/test_rt_stage_c.py', meson.project_build_root()])
ray_scene_test = executable('warvk-rt-scene-contract', files('rt/core/scene.cpp',
  '../../../AutoTest/test_rt_stage_b_scene.cpp'), install: false)
test('warvk-rt-scene-contract', ray_scene_test)
rt_test_python = find_program('python', native: true)
test('warvk-rt-stage-b-contract', rt_test_python,
  args: ['-B', meson.project_source_root() / 'AutoTest/test_rt_stage_b.py', meson.project_build_root()])
test('warvk-rt-stage-a-analysis', rt_test_python,
  args: ['-B', meson.project_source_root() / 'AutoTest/test_rt_stage_a.py'])
test('warvk-rt-census-test', rt_test_python,
  args: ['-B', meson.project_source_root() / 'AutoTest/test_rt_stage_a.py', '--census', rt_census])


direct_light_test = executable('warvk-rt-light-test',cinema_cpu,files('../../../AutoTest/test_rt_stage_d_lights.cpp'),
  cpp_args: cinema_args, dependencies: [dxvk_dep, cpp.find_library('ole32'), cpp.find_library('windowscodecs')],
  install: false)
test('warvk-rt-light-test', direct_light_test)

transport_look_test = executable('warvk-rt-transport-look',cinema_cpu,files('../../../AutoTest/test_rt_stage_e_transport.cpp'),
  cpp_args: cinema_args,dependencies: [dxvk_dep,cpp.find_library('ole32'),cpp.find_library('windowscodecs')],install: false)
test('warvk-rt-transport-look',transport_look_test)
test('warvk-rt-reconstruction-metrics',rt_test_python,
  args: ['-B', meson.project_source_root() / 'AutoTest/test_rt_stage_e2_analysis.py'])

spectral_look_test = executable('warvk-nextgen-spectral-look',cinema_cpu,files('../../../AutoTest/test_rt_stage_s.cpp'),
  cpp_args: cinema_args, dependencies: [dxvk_dep, cpp.find_library('ole32'), cpp.find_library('windowscodecs')],
  install: false)
test('warvk-nextgen-spectral-look',spectral_look_test)

stage_t_test = executable('warvk-nextgen-exposure-mist',cinema_cpu,files('../../../AutoTest/test_rt_stage_t.cpp'),
  cpp_args: cinema_args, dependencies: [dxvk_dep, cpp.find_library('ole32'), cpp.find_library('windowscodecs')],
  install: false)
test('warvk-nextgen-exposure-mist',stage_t_test)

stage_u_test = executable('warvk-nextgen-cloud-sea',cinema_cpu,files('../../../AutoTest/test_rt_stage_u.cpp'),
  cpp_args: cinema_args, dependencies: [dxvk_dep, cpp.find_library('ole32'), cpp.find_library('windowscodecs')],
  install: false)
test('warvk-nextgen-cloud-sea',stage_u_test)

stage_v_test = executable('warvk-nextgen-film-actor',files('../../../AutoTest/test_rt_stage_v.cpp'),install: false)
test('warvk-nextgen-film-actor',stage_v_test)
stage_v_capture = executable('warvk-nextgen-film-capture-driver',cinema_cpu,
  files('../../../AutoTest/test_rt_stage_v_capture.cpp'),cpp_args: cinema_args,
  dependencies: [dxvk_dep,cpp.find_library('ole32'),cpp.find_library('windowscodecs')],install: false)
test('warvk-nextgen-film-commit',rt_test_python,
  args: ['-B',meson.project_source_root() / 'AutoTest/test_rt_stage_v_capture.py',stage_v_capture])

stage_x_camera = executable('warvk-nextgen-geographic-camera',cinema_cpu,
  files('../../../AutoTest/test_rt_stage_x_camera.cpp'),cpp_args: cinema_args,
  dependencies: [dxvk_dep,cpp.find_library('ole32'),cpp.find_library('windowscodecs')],install: false)
test('warvk-nextgen-geographic-camera',stage_x_camera)
stage_x2_meter = executable('warvk-nextgen-night-meter', files('../../../AutoTest/test_rt_stage_x2_meter.cpp'), install: false)
test('warvk-nextgen-night-meter',stage_x2_meter)
sky2_contract = executable('warvk-game-sky-contract', files('../../../AutoTest/sky2_contract.cpp'), install: false)
test('warvk-game-sky-contract',sky2_contract)
surface_materials_test = executable('warvk-game-surface-materials', files('../../../AutoTest/test_surface_materials.cpp'), install: false)
test('warvk-game-surface-materials',surface_materials_test)
texture_veil_test = executable('texture_veil_test','texture_veil_test.cpp',include_directories:dxvk_include_path,install:false)
test('warvk-texture-veil',texture_veil_test)
stage_x2_dust = executable('warvk-nextgen-zodiacal-column',files('../../../AutoTest/test_rt_stage_x2_dust.cpp'),install: false)
test('warvk-nextgen-zodiacal-column',stage_x2_dust)
test('warvk-nextgen-catalog-cells',rt_test_python,
  args: ['-B',meson.project_source_root() / 'AutoTest/test_rt_stage_x_data.py'])
