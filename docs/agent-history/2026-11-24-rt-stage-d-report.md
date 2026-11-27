## 给片主

四帧对照已出，左边是原接收器，右边是光追直射。[看片单](<E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_d/d4-review/owner-preview.jpg>)
2700 的太阳整轮在地平线下，太阳直射实测为零。现在地面能看见，是因为太阳的阴影不再压黑天空补光。
1900 的岸边有可见篝火，照亮附近的地面和植物。火的位置、光色、亮度和闪动都可按镜头调。
3053 前后一帧一帧测了太阳直射。太阳越过地平线时，方向没有翻转。3480 的叶影和岩壁可看原尺寸裁图。
主镜头稳定段每视图中位用时为夜景 0.162 秒、黎明 0.324 秒、日出 0.414 秒。含反射在内，最大新增峰值 879 MiB，低于 2 GiB。
实测来自 4060 Ti 上的生产宿主无游戏夹具。实机电影的开关对照留给你。默认关闭。

## Delivery and pictures

**Stage D meets both film budgets on the tested views.** All five implementation milestones are complete in the x64 host. Both the fixture and the live film enter through `D3D9Backend`, the cinema set draw and BeforeUi. I ran the no-game fixture. Live film parity, live water order on an actual Warcraft frame, and the owner's visual acceptance remain open.

The review directory contains full-size legacy and lit PNGs for 1900, 2700, 3053 and 3480, the four-pair JPEG (571,428 bytes), the cliff at native pixel scale and 27 adjacent horizon pairs. The four finished pictures use the film's own compositor with their corresponding M and B captures. The horizon pairs show the main camera before compositing. The 1900 right image includes the demonstration campfire geometry as well as its light. [Review directory](<E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_d/d4-review>) · [Cliff detail, legacy above and lit below](<E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_d/d4-review/cliff-3480.png>)

## Lighting and ownership

- **Surface and scene.** The glTF fragment variant emits the visible world position, triangle normal, shading normal, material data, sky fill, emission and ownership. One compute invocation shades each surviving set pixel. This avoids tracing hidden fragments and the synchronous D32 trip. Opaque and MASK cover this film. A future blended receiver needs per-layer shading. Tier 1 can reuse the scene, alpha traversal and light sampling once its own producer supplies receiver data.
- **Lifetime.** One `TriangleScene` owns indexed geometry, material views, BLAS and TLAS for a loaded scene. Wind updates transforms once per frame. The direct consumer shares that TLAS between the sun and all fires. The Stage C witness has its own pipeline and outputs. The reflected camera uses the authored reflection manifest, world-space lights and the same construction and shading code. Separate M and B host processes each own their device resources.
- **Mixed receivers.** The original set colour still feeds the legacy receiver and cascade maps. The host replaces the receiver result only on owned pixels. Later native draws clear that ownership using their actual coverage, including discard and depth comparison. Water, cloud composition, volume and spatial postprocessing can read neighbouring colours. The host preserves a legacy colour branch through those operations and restores protected pixels before grading. Sky LUTs, cloud integration and cascade maps are shared. This second colour branch is part of the measured cost.
- **Sun and cliff.** The operator integrates a signed circular disc, including just its visible segment at the horizon. Each sample has its own visibility, incidence and BRDF. Rays use the triangle plane. Smooth shading normals still shape the response, and the unshadowed sky still lights the cliff's back-facing facets. In the 3480 close-up the broad black patch is gone and the folds of the rock are visible. The mesh still has a faceted silhouette. I kept the geometry as authored.
- **Origins.** World position is interpolated into an FP32 target. The origin moves to the emitter side of the actual triangle plane by `max(0.002, 8 × FLT_EPSILON × max(abs(worldXYZ)))` world units. The minimum ray distance is half that offset. Two-sided leaves can start on either side. The fire segment ends before the sampled emitter. The tests below bound the evidence for grazing geometry, backlighting and a blocker beyond the light.
- **Defaults and capabilities.** Set top-level `"rayTracedDirect": true` in the generated config, or set `WARVK_RT_DIRECT=1`. An explicit environment value of `0` disables it. The device choice is latched at host creation. The stock device factory remains the default and the original fragment, vertex and shadow binaries are selected. The host constructs the scene, surface targets, consumer, secondary post state and diagnostic readbacks only on their respective enabled paths. Unsupported direct capabilities fall back to legacy lighting with a log line. The legacy receiver still reads `sun.shadowElevationDeg`.

The camera-culling switch is independent. Each partially visible batch now reuses a CPU vector and a full-capacity device buffer. Updates use inline, bounded buffer commands and both depth and colour draw from the same slice. Its first partial use allocates the buffer. This removes the per-frame visibility buffer allocation.

**Fire schema.** `fire0` through `fire3` are config or timeline groups. Position, radius and range are glTF scene-world units, colour is linear RGB, frequency is Hz, phase is cycles and flicker is fractional amplitude. Intensity zero disables the light. Absolute film time drives a fixed two-frequency flicker. The area light uses distance attenuation, a smooth range cutoff and 16 finite segments. The fixture supplies a visible emitter, logs and stones. The source placement and geometry are independent in the authored format.

```json
{
  "rayTracedDirect": true,
  "fire0": {
    "position": [-2925.50, 1706.89, 1917.55],
    "color": [1, 0.25, 0.045],
    "intensity": 180, "radius": 2.3, "range": 132,
    "flicker": 0.1, "frequencyHz": 3.2, "phase": 0.15
  }
}
```

A sparse timeline entry such as `{"t":79.5,"fire0":{"intensity":145}}` keys the same track as any other look value. The four camera inputs actually specify solar radii 0.45000°, 0.44000°, 0.44582° and 0.47342°, respectively. I used their keyed values throughout.

## Measured on the RTX 4060 Ti

M and B are separate 1902 × 963 fixture views. The first GPU pair is the exact requested frame. For 1900, 2700 and 3480 I also reversed the arm order, captured twelve frames per arm, and compared the last eight matching frames after compaction. Steady GPU and wall are medians. CPU is the difference in mean all-thread process time, including driver and PNG work, across those eight frames. Windows reports that counter in coarse ticks. The 3053 rows use the shorter crossing pair.

| Frame/view | GPU stock → lit (ms) | Steady Δ GPU (ms) | Direct dispatch (ms) | Steady Δ CPU (ms) | Steady lit wall (ms) | Additional peak (MiB) |
|---|---:|---:|---:|---:|---:|---:|
| 1900 M | 93.6 → 82.7 | -0.1 | 2.73 | +52.7 | 162 | 878.9 |
| 1900 B | 87.6 → 91.3 | +0.1 | 1.11 | +60.5 | 159 | 726.7 |
| 2700 M | 197.7 → 209.9 | -15.3 | 0.19 | +84.0 | 324 | 878.5 |
| 2700 B | 188.5 → 187.8 | -14.1 | 0.09 | -5.9 | 309 | 726.3 |
| 3053 M | 219.5 → 233.2 | +42.0 | 4.98 | — | 418 | 878.5 |
| 3053 B | 181.8 → 238.8 | +48.4 | 4.03 | — | 429 | 726.3 |
| 3480 M | 257.3 → 247.9 | +24.8 | 25.45 | +105.5 | 414 | 878.5 |
| 3480 B | 207.6 → 204.1 | +17.7 | 11.04 | +121.1 | 374 | 726.3 |

The peak column combines sampled DXVK local-heap usage with the actual live raw Vulkan allocations and subtracts the stock local-heap peak. A more conservative sum of the separate peaks tops out at 878.9 MiB. Driver-private VRAM is outside this accounting. Main day BLAS fell from 324,637,440 to 141,644,544 bytes, a 56.4% reduction. Raw scene/consumer allocations peaked at 770,396,416 bytes and settled at 287,951,520 bytes for main day. Wind remained a TLAS instance update. Cold source and destination structures coexist until the copy retires.

On the requested frames the scene update took 0.07–0.08 ms GPU and the first ownership resolve 0.06–0.21 ms. Surface writes and the protected post branch contribute to the whole-frame delta. The compaction transition reached 48.5 ms of CPU recording in the short timing pairs. An earlier reflected night run reached 263.0 ms once during that transition. Independent whole-frame pairs also contain scheduling variation. Stage A’s owner-measured live medians were 146 ms at night and 300–340 ms by day.

| Actual submitted ray queries | 1900 fire | 2700 sun/fire | 3480 sun |
|---|---:|---:|---:|
| M | 3,789,325 | 0 / 0 | 51,142,415 |
| B | 1,074,655 | 0 / 0 | 39,737,049 |

The light sampler adds no environment table. Production uses 32 sun samples and 16 per in-range fire. Against 128/64 samples, the 3480 sun RMSE fell from 0.001226 at eight samples to 0.000574 at 32. The 1900 fire RMSE fell from 0.009466 at four samples to 0.003872 at 16. Mean lit-region bias against the dense result was -0.002% for the sun and -0.108% for the fire. The corresponding dense dispatches took 98.8 and 11.0 ms. The sampling pattern is fixed in light space and introduces no frame-to-frame random seed.

The separately timed protected post and final selection took 0.20–0.29 ms GPU in the six final synchronization-validated captures. In the warmed stock/lit pairs the extra set and direct command recording was 0.14–0.66 ms on the host thread. PNG encoding rose by 7.2–25.3 ms per image. The process-CPU column also includes driver workers. Negative whole-frame deltas measure variation between launches.

At 2700 the median display luminance on owned set pixels went from 0.0 to 36.7 on the 0–255 scale. The fraction below code 10 went from 81.2% to 25.2%. At 1900, switching off just the fixture light while keeping the visible camp geometry removed more than two RGB code values on 93,903 pixels.

### Crossing at 24 fps

Each entry is the mean ungraded linear direct-sun luminance over all owned main-camera pixels, multiplied by one million for readability. The timeline crosses zero between 3052 and 3053. Camera and wind change over this range, so the per-frame mean can decline briefly even as the disc rises.

| Frame | Mean × 10⁶ | Frame | Mean × 10⁶ | Frame | Mean × 10⁶ |
|---:|---:|---:|---:|---:|---:|
| 3040 | 796.37 | 3049 | 860.05 | 3058 | 918.72 |
| 3041 | 816.37 | 3050 | 861.21 | 3059 | 925.36 |
| 3042 | 803.22 | 3051 | 859.06 | 3060 | 944.79 |
| 3043 | 809.41 | 3052 | 867.32 | 3061 | 951.92 |
| 3044 | 818.85 | 3053 | 873.04 | 3062 | 955.91 |
| 3045 | 834.08 | 3054 | 882.50 | 3063 | 961.25 |
| 3046 | 851.83 | 3055 | 890.42 | 3064 | 969.18 |
| 3047 | 851.76 | 3056 | 912.54 | 3065 | 986.97 |
| 3048 | 854.30 | 3057 | 902.40 | 3066 | 981.77 |

The full crossing covers 3005–3101. The central 48-frame peak adjacent change was 0.0000311 in linear luminance. The 3456–3503 wind and sun sequence reproduced the isolated 3480 direct mean at the same film time. Across those 48 moving views, the largest adjacent change in the cliff crop’s mean display luminance was 0.27 of a 255-level code value. [Full numerical results](<E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_d/d4-review/results.json>)

## Tests, failures and validation

- The eight accepted A–C Meson targets and the new timeline target passed. The production decoder agreed with the census on every field, including 110 source primitives, 6,255 placements and 5,693 wind placements in the day set. The timeline test covers signed sun, separate legacy elevation, all fire fields, invalid colour, sparse fourth-light interpolation and the disabled path. Running `warvk-rt-light-test.exe lost-track` substituted the third slot for the fourth and exited 1. The earlier B contract also caught a temporary rewrite of the stock startup gate.
- The Stage B device matrix returned 0, including its fourteen API comparisons. The repeated Stage C suite passed its transformed geometry, alpha, colour/depth culling and CPU reference checks. Vulkan synchronization validation loaded in 31 D runs across the controls, main views and reflected views, and in all 14 C regression runs. The final validation receipts contain zero VUID or SYNC-HAZARD diagnostics. An earlier mixed-native test exposed a read-after-write at its raw/DXVK handoff. The fixture now supplies that dependency before inserting the native draw.
- The fire control had 11,037 analytically blocked pixels with zero fire, 12,562 open pixels equal to their unblocked values and 6,335 intermediate penumbra pixels. The off-camera blocker shadowed all 61,440 floor pixels. Moving it beyond the finite emitter restored all 61,440. The fourth keyed light added independently. With sun and fire both active, 5,063 fully sun-shadowed pixels still received fire.
- From −2° through +2°, including exactly zero, the open disc's maximum absolute area error was 0.00036. The ridge's maximum relative mean-visibility error in the tested lit regions was 0.83%. A 1,920-unit-wide plane 12,000 units from the camera at 0.7° had 48,192 tested receivers and zero self-hits. All 42,432 backlit leaf pixels transmitted light without self-hits. An upper blocker extinguished the direct term on 6,889 of them.
- Eight main/reflected off images matched the accepted Stage C executable pixel for pixel. All four embedded stock glTF shader headers matched f16 byte for byte. The 3480 duplicate matched with timers disabled, and both environment overrides matched their respective arms. All 805,271 pixels passing the water chroma-key test in the four main frames matched. In the mixed native fixture, all 2,365 tested pixels matched the stock native draw. An earlier single-colour version altered matte pixels via bloom, which is why the protected branch extends through post.
- Fault injection on recorded data reproduced failures for a missing blocker, hard-edged fire, missing native coverage, wrong legacy elevation, lost fourth light, self-shadow, lost transmission, culled remote blocker, a fire ray travelling beyond its source, a wrong ridge, an unretired compaction receipt, a one-code-value pixel change, matte bleed and a horizon step. These substitutions run in memory. [Validation matrix](<E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_d/finalD-device-matrix.json>) · [Negative controls and reference values](<E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_d/d4-review/results.json>)

The final host SHA-256 is `ef1b90274be791fac75a589205a98432abd736db6c720fef32dc9e5084e8d7ba`. The last rebuild reported `ninja: no work to do`. The named build tree occupies 79.9 MiB and the D artifacts occupy 2,424.0 MiB. All game launches and live film comparisons in the commands below are for the owner.

## Reproduction, in check order

PowerShell from the repository root, with a fresh prefix each time. `M` is the main camera and `B` the reflected camera. The wrappers check `PAUSE_HEAVY` and acquire and release the appropriate lock. Validation runners return 2 when the loader cannot insert the layer in that shell. They report a validation diagnostic as a failure.

```powershell
$b = 'build64_render_host_rt_20261123_a'
$bin = "$b/tools/render_host/dxvk_core"
$hostExe = "$bin/warvk-d3d9-host-dev.exe"
$f16 = 'build64_render_host_f16_20261119_a/tools/render_host/dxvk_core/warvk-d3d9-host-dev.exe'
$lock = 'D:\tmp\AppData\Administrator\Local\Temp\claude\a66d1abe2490ff62\0261171f-6707-49c0-8309-6ba7b932d19e\scratchpad\locks\lock.py'
$d = 'AutoTest/rt_stage_d.py'
$r = 'AutoTest/rt_stage_d_review.py'
$art = 'AutoTest/artifacts/rt_stage_d'
$p = 'owner-d01'

python -B $d --lock $lock build
Get-Content "$art/build.log" -Tail 2

$tests = 'warvk-nextgen-unit-test','warvk-rt-geometry-test','warvk-rt-stage-a-analysis','warvk-rt-census-test','warvk-rt-scene-contract','warvk-rt-stage-b-contract','warvk-rt-material-test','warvk-rt-stage-c-contract','warvk-rt-light-test'
meson test -C $b --no-rebuild --print-errorlogs @tests
python -B AutoTest/rt_stage_a_assets.py --decoded "$bin/warvk-rt-asset-census.exe" --json "$art/$p-assets.json"
python -B $d --lock $lock matrix --name "$p-device"
python -B $d --lock $lock stage-c --name "$p-c" --validation
python -B $r controls $p --lock $lock
python -B $r parity $p --lock $lock

# Owner-operated game runs. The small config uses the retained film timeline.
$cfg = 'AutoTest/artifacts/rt_stage_a/cv1-short/f2700-t2-M/config_000.json'
python -B $d --lock $lock live --config $cfg --name "$p-f16" --host $f16
python -B $d --lock $lock live --config $cfg --name "$p-off" --host $hostExe
python -B AutoTest/rt_stage_a_summary.py pictures "$art/$p-f16/capture" "$art/$p-off/capture"
python -B $d --lock $lock live --config $cfg --name "$p-on" --host $hostExe --lit

# No-game lit shots, true horizon, determinism, CPU pairs and strong-sun motion.
python -B $r frames $p --lock $lock
python -B $r cpu $p --lock $lock
python -B $r steady $p --lock $lock
python -B $r rays $p --lock $lock
python -B $r report $p
Invoke-Item "$art/$p-review/owner-preview.jpg"
```

Expected outputs are Ninja's no-work line, nine passing tests, decoder agreement, the device matrix and C reference receipts, D control counts, eight equal off images and equal live off PNGs. The report command rejects mismatches before writing the review sheet. The strong-sun sequence is `$art/$p-count-3480-M/capture`, starting at 3456. The central crossing is `$art/$p-horizon/capture`, starting at 3029. To place a fire for a live test, pass an authored config with a keyed fire or add `--lit --fire` to a fresh 1900 live run of the supplied fixture placement.

## Source inventory and boundary

Whole-file line counts follow each name. A plus marks new host/core files. Paths in the first four rows are relative to `tools/render_host/dxvk_core/`. The existing A–C work was part of the starting tree.

| Area | Files touched in D | Reason |
|---|---|---|
| Host | `d3d9_backend.cpp` 3526, `d3d9_backend.h` 440, `d3d9_host_main.cpp` 1684, `meson.build` 226, `shadow_before_ui.cpp` 711 | Device choice, later native coverage, fixture entry, variants and tests. In `shadow_before_ui.cpp` the additions retain the original receiver colour and run the protected water/volume branch against the same maps. |
| Cinema | `nextgen/cinema_gpu.cpp` 108, `nextgen/cinematic_director.cpp` 146, `nextgen/cinematic_director.h` 40, `nextgen/depth_camera.h` 32, +`nextgen/direct_lighting.cpp` 152, +`nextgen/direct_lighting.h` 33, `nextgen/gltf_scene_pass.cpp` 256, `nextgen/gltf_scene_pass.h` 42, `nextgen/nextgen_config.cpp` 170, `nextgen/nextgen_config.h` 74, `nextgen/nextgen_runtime.cpp` 188, `nextgen/nextgen_runtime.h` 47, `nextgen/scene_assets.cpp` 47, `nextgen/scene_assets.h` 16, `nextgen/scene_experiment.cpp` 140, `nextgen/scene_experiment.h` 41, `nextgen/volumetric_clouds_pass.cpp` 46, `nextgen/volumetric_clouds_pass.h` 20 | Raster surface publication, reusable visibility buffers, film time, config, fire keys, protected composition and the stage C diagnostic adapter. Includes the two indentation fixes and the direct `<cstring>` and `<stdexcept>` dependencies. |
| RT host adapter | `rt/film_timers.cpp` 169, `rt/film_timers.h` 57, `rt/ray_dxvk.cpp` 146, `rt/scene_fixture.cpp` 122 | Capabilities, new pass timings and the no-game mixed receiver and process CPU measurements. |
| RT core | +`rt/core/direct_query.cpp` 78, +`rt/core/direct_query.h` 25, +`rt/core/indexed_geometry.h` 22, `rt/core/indexed_scene.cpp` 165, `rt/core/indexed_scene.h` 36, `rt/core/query_resources.cpp` 117, `rt/core/ray_device.h` 32, `rt/core/structure.h` 47, +`rt/core/triangle_scene.cpp` 157, +`rt/core/triangle_scene.h` 48 | Indexed geometry contract, scene ownership, compacted allocations, command retirement, GPU depth input and separate full-screen consumer. |
| New files in `subprojects/war3fx/shaders/` | `warvk_rt_direct.comp` 150, `warvk_rt_restore.frag` 15, `warvk_rt_surface.frag` 115 | Surface MRTs, direct compute, and owned/protected composition variants. |
| New files in `AutoTest/` | `rt_stage_d.py` 235, `rt_stage_d_fire.py` 70, `rt_stage_d_review.py` 433, `test_rt_stage_d_lights.cpp` 29 | Leased runner, generated visible fire, independent image/numeric review and timeline unit test. |
| Report | `docs/agent-history/2026-11-24-rt-stage-d-report.md` 168 | Measured handoff. |

**Files touched under `src/` in D: zero.** The sole `shadow_before_ui.*` edit is the host implementation. The x86 front, wire, existing shader sources, film source and player installation received no edits.

The core include chain is `direct_query.h → triangle_scene.h → indexed_geometry.h → ray_device.h → vulkan_loader.h`. The second branch is `triangle_scene.h → structure.h → query_resources.h → query.h`. The diagnostic consumer includes `indexed_scene.h → indexed_geometry.h`. Core headers have no game or D3D types. A producer on another API or in another process must supply indexed object-space triangles, UV/opacity, a material table, and posed affine instances. Alpha images must reside on the consuming Vulkan device and stay alive through GPU retirement. A foreign image handle alone cannot satisfy that contract.

## Implications for Stage E

At 2700 the dry ground is legible, but an overhang and an exposed patch can still receive the same sky fill. Near the fire there is no diffuse red return from the rocks into neighbouring shadow. These are the two most useful E comparisons. I would first measure sky visibility on fixed exposed and sheltered patches, keep sky diffuse and direct sunlight separately inspectable, then measure one diffuse bounce at 1900 with the fire position fixed. Preserve D's single-frame, history-free result as the comparison for any later accumulation. The film can keep the existing cascade maps for volume.

The owner's remaining decisions are the fire's final placement, visible emitter and intensity curve, and whether the 2700 ground and 3480 cliff read correctly at projection size. The budget measurements cover one fire at night and the keyed sun by day on this card.
