**C 阶段通过。建议进入 D。** RTX 4060 Ti 上，日景 110 个 BLAS 服务 6,255 个实例；含深度读回的新增显式峰值为 **0.606 GiB**，低于 2 GiB 调查线。
2700、3480 帧分别从 103 万、170 万个可见像素向真实太阳发射一条射线。三次独立运行的 MASK 遍历中位数为 **2.62、3.39 ms**。
风是实例仿射变换。暖帧只更新 TLAS，约 0.07 ms，无需重建网格。含诊断输出的暖帧低于 2 秒；首次加载整景为 7.0–8.5 秒。
现有布景的 MASK 基色及顶点透明度无法低于阈值。图中叶形来自三角形轮廓；另用真实 RGBA 对照验证了透明孔洞。
相机剔除显著降低了相机绘制耗时。日、夜、反射的颜色与深度逐像素一致，3480 的太阳可见图也一致。
同步验证、CPU 对照和回归测试均已运行。电影着色仍走原路径。本轮实机电影与 f16 的比对，以及修正后的三图游戏采集，留给所有者运行。

## 1. Verdict and images

**The real set fits, and one full-resolution direct-sun query fits the film budget.** The slowest exact-centre view in the four no-layer timing runs took 0.859 s, including both traversal modes, the CPU reference and diagnostic output. Building and loading a fresh process for every view would exceed 2 s. Keeping the set resident across a chunk is part of the feasibility verdict. Finite-disc sampling, fire, receiver composition and diffuse transport have separate budgets still to establish.

| Film frame | Final raster | Raw sun visibility |
|---|---|---|
| 2700, 112.5 s | [Raster PNG](../../AutoTest/artifacts/rt_stage_c/timed-day2700/capture/frame_000002.png) | [Visibility PNG](../../AutoTest/artifacts/rt_stage_c/timed-day2700/capture/scene_2_sun.png) |
| 3480, 145 s | [Raster PNG](../../AutoTest/artifacts/rt_stage_c/timed-day3480/capture/frame_000002.png) | [Visibility PNG](../../AutoTest/artifacts/rt_stage_c/timed-day3480/capture/scene_2_sun.png) |

White means the ray escaped, black means geometry blocked it, and blue means the raster depth was clear. I inspected both pairs. At 2700 the signed sun is **−1.088°**. Only 5,485 surface pixels see it directly. At 3480 it is **+1.050°**, and the stems and gaps between leaves are visible in the binary image. The raster includes the film matte and grading. The visibility image covers the whole depth target before water and grading. At 1900 I traced the configured sun at **−4.310°**. These images apply geometric occlusion only. [Side-by-side preview](../../AutoTest/artifacts/rt_stage_c/owner-preview.jpg)

## 2. Measurements on the RTX 4060 Ti

Each real fixture loaded the film wrapper’s scene and timeline and rendered the preceding, exact and following frame at 1902×963, LH, 24 fps. The day and night main views use the film’s `_mask` manifests. The reflected view uses the B camera and `summit_v2_reflect.json`. Timing runs had validation disabled. Separate runs loaded synchronization validation. The combined receipts include per-frame CPU and GPU timings, resource accounting and individual reference samples. [Timings and checks](../../AutoTest/artifacts/rt_stage_c/timed-results.json) · [Validated runs](../../AutoTest/artifacts/rt_stage_c/sync-results.json)

### Fit and build

| Quantity | Day / night main | Reflected |
|---|---:|---:|
| Source BLAS / TLAS instances | 110 / 6,255 | 98 / 5,879 |
| Source / placed triangles | 4,628,043 / 32,471,208 | 3,548,234 / 22,871,238 |
| BLAS / TLAS allocated bytes | 324,139,008 / 2,171,392 | 248,554,752 / 2,041,600 |
| Shared build / update scratch required, bytes | 14,276,352 / 200,320 | 14,276,352 / 188,288 |
| Compact vertex / index allocations, bytes | 87,997,184 / 55,536,640 | 74,135,040 / 42,578,944 |
| Cold geometry staging, bytes | 143,533,632 | 116,713,792 |
| RT allocated peak / steady, bytes | 643,525,472 / 485,715,360 | 514,135,264 / 383,144,992 |
| Peak / steady including producer D32 readback, GiB | **0.606 / 0.459** | **0.486 / 0.364** |
| Sampled increase in local committed heap during cold recording, bytes | 517,795,840 | 414,793,728 |

The peak includes staging, both scratch allocations, AS storage, material and instance buffers, query depth, results and witnesses. The producer’s D32 readback adds 7,326,504 bytes. Build scratch is reused serially across BLAS. Cold scratch and staging retire after GPU completion. The existing film textures are shared through pinned views. Driver heap readings were sampled before recording, after recording and after retirement. They do not measure a continuous driver high-water mark. The decoded census reproduced the assessment on every field. [Asset census](../../AutoTest/artifacts/rt_stage_c/assets.json)

| View | Cold BLAS / TLAS GPU ms | Changed transforms at centre | TLAS update GPU ms | Warm CPU record / RT wall ms | Whole fixture cold / following warm view, s |
|---|---:|---:|---:|---:|---:|
| Day 2700 | 38.66 / 0.215 | 5,669 | 0.070 | 29.54 / 70.40 | 8.072 / 0.479 |
| Day 3480 | 39.03 / 0.233 | 5,678 | 0.070 | 31.52 / 72.25 | 8.469 / 0.533 |
| Night 1900 | 39.54 / 0.234 | 5,675 | 0.071 | 31.58 / 72.05 | 8.511 / 0.326 |
| Reflected 3480 | 38.06 / 0.205 | 5,632 | 0.065 | 30.87 / 84.05 | 7.014 / 0.496 |

The existing pose code applies one time-dependent shear to the instance matrix. The census counts **5,693 configured wind placements** in each main view and 5,647 in the reflection. The table counts matrices whose stored floats actually changed since the preceding frame. All placements go into each TLAS update. Warm BLAS work is zero. CPU record time includes filling the instance table and copying the full diagnostic depth buffer. RT wall time includes submission, waiting for retirement and reading results. GPU timestamps for traversal exclude those operations.

### Traversal from visible raster pixels

Opaque-only enables the OPAQUE instance mask. Cutout enables both OPAQUE and MASK, looks up indexed UVs and vertex alpha at barycentrics, samples the base map and applies the authored cutoff. Candidate counts are shader-visible triangle candidates per launched ray. Hardware-committed opaque hits do not increment that count.

| View | Rays | Blocked opaque / cutout | GPU ms opaque / cutout | ms per million opaque / cutout | Candidates p50 / p95 / p99 / max |
|---|---:|---:|---:|---:|---:|
| Day 2700 | 1,027,394 | 1,015,021 / 1,021,909 | 2.75 / **2.62** | 2.67 / 2.55 | 0 / 0 / 1 / 1 |
| Day 3480 | 1,704,443 | 450,248 / 514,690 | 2.69 / **3.39** | 1.58 / 1.99 | 0 / 1 / 1 / 1 |
| Night 1900 | 1,024,817 | 1,009,849 / 1,015,517 | 2.56 / 2.17 | 2.50 / 2.12 | 0 / 0 / 0 / 1 |
| Reflected 3480 | 1,244,706 | 707,020 / 721,243 | 3.08 / 4.13 | 2.47 / 3.32 | 0 / 0 / 1 / 1 |

Day timings are medians of three independent process launches at each exact camera. Cutout ranged from 2.20–3.14 ms at 2700 and 3.19–3.58 ms at 3480. Night and reflection are single exact-camera samples. The two modes can terminate at different geometry. Their timing difference includes the change in traversal distance. [Day repeat measurements](../../AutoTest/artifacts/rt_stage_c/repeated-camera-times.json)

**The assessment overestimated the alpha-rejection workload of the authored assets.** All 5,137 main-view MASK placements and all 5,091 reflected MASK placements have a decoded texture, vertex and factor alpha lower bound at or above their cutoff. Their MASK classification and triangle counts are real. The supplied base-color maps cannot perforate those triangles. The separate RGBA control sent 34,497 rays through the production path, found 1,760 cutout blockers, witnessed eight candidate rejections in the CPU subset and agreed with raster coverage. Dense stacks of perforated cards would need a new timing run.

### Camera culling

Arrows show off → on. These are exact-centre Stage A pass samples. The receipt includes sky, clouds, receiver, grade, readback and PNG timings.

| View | Camera placements | Camera triangles after culling | Colour GPU ms | MASK depth GPU ms | Cascade maps GPU ms | Whole frame GPU ms | Set recording CPU ms |
|---|---:|---:|---:|---:|---:|---:|---:|
| Day 2700 | 6,255 → 1,466 | 8,000,836 | 46.63 → 15.18 | 33.34 → 6.02 | 124.97 → 129.91 | 214.03 → 159.67 | 0.64 → 1.38 |
| Day 3480 | 6,255 → 2,944 | 15,426,775 | 46.02 → 23.32 | 34.76 → 15.16 | 130.83 → 128.56 | 215.92 → 171.47 | 0.71 → 1.56 |
| Night 1900 | 6,255 → 1,348 | 7,016,570 | 55.86 → 16.22 | 42.10 → 7.07 | 3.04 → 3.32 | 109.41 → 34.43 | 0.94 → 1.42 |
| Reflected 3480 | 5,879 → 2,730 | 10,529,113 | 42.77 → 20.51 | 36.88 → 15.84 | 122.50 → 121.26 | 211.42 → 166.28 | 0.45 → 1.21 |

The decoded bounds reproduce both day placement counts predicted in the assessment. All twelve raster PNGs and all twelve corresponding D32 buffers matched with culling off and on. Enabling queries also preserved all twelve pairs. With culling and rays enabled together at 3480, all three visibility images matched and the TLAS retained 6,255 instances. Legacy accepted counts remained 248 day, 32 night and 247 reflected.

## 3. Correctness, off path and repairs

The independent CPU reference intersects planes of the **forward** raster projection in double precision, inverts each affine instance, intersects indexed triangles and filters alpha. It compares primary depth and coverage to the raster, checks the GPU launch origin, then traces both secondary modes along the GPU ray. Each real camera contributed 56 samples, including targeted candidate hits. Across the four cameras there were **zero depth/coverage, opaque, cutout or UV mismatches**. Maximum depth error was 0.00001210 against a 0.000020 gate. Maximum origin discrepancy was 0.00235 world units against 0.01. The RGBA control’s largest CPU/GPU sampled alpha difference was 0.00181. These are subset checks. The culling and visibility-image comparisons cover every pixel.

I ran fourteen fixture cases with the Khronos synchronization layer loaded, including the culled TLAS and RGBA control. All finished with zero VUIDs and zero SYNC-HAZARDs. I also ran the Stage B matrix on the final executable. The descriptor-buffer and descriptor-set validation cases, all eleven forced fallbacks and fourteen API-dump comparisons passed. During development the layer caught a real `SYNC-HAZARD-READ-AFTER-WRITE` in the capture copy and `VUID-vkGetQueryPoolResults-None-09401` after a raw dispatch bypassed DXVK command tracking. An early read also failed the module’s retirement check. Explicit copy synchronization, tracked dispatch and waiting for command-list retirement closed those failures. The initial inverse projection produced three primary errors and a wrong sun decision at 2700, and two primary errors at 3480. [Final device matrix](../../AutoTest/artifacts/rt_stage_c/release-device-matrix.json)

**Off path.** The ordinary host creates the original device with `WARVK_RT_DEVICE` unset or zero. Only the fixture command constructs a scene experiment. The production pre-water hook copies depth only when that object exists. Primitive export, posed instance export and texture pins require a tracing experiment. Decoded bounds and the visible-instance vector require `cameraCull`, read once from `WARVK_RT_CAMERA_CULL=1`. Default rendering uses its original instance buffer. The off-path source test checks all six entry guards. The API audit checks stock creation and allocation calls. With every experiment off, I also compared the frozen accepted Stage A fixture against the final executable at 3480 and its adjacent frames. All three PNGs matched. **I ran no Warcraft process. Live f16 parity for this binary and the new live observer counts remain owner checks.**

**Game materials.** The old observer used the host’s replay alpha state and gave blending priority in a three-way classification. A draw with alpha test and blend enabled disappeared from the alpha bucket. The front already records alpha test at the original draw in `ShadowCasterAlpha` and blend in the caster flags. The observer now joins those authoritative bits at the annotation’s draw ordinal, preserves replay state for unannotated draws, and reports opaque, alpha-only, blend-only and both, plus the count of source disagreements. The diagnosed loss is in the evidence source and classification. I found no evidence of a late state change. The owner’s saved front logs counted 4,489,783 alpha annotations on Echo Isles, 3,211,270 on Lost Temple and 428,901 on 生与死. Their bounded detailed samples contain 12, 6 and 8 draws respectively with *both* bits set. Those logs cannot establish the population of alpha-only trees.

**Window, cleanup and layer availability.** The geometry summary selects the recorded world extent for its window and reports the sizes actually counted. I reran all three saved traces. Each yielded 1,000 frames at **2401×1351** in the files on this checkout. The separate 1902×963 regression passes too. The Stage A film/game wrappers and the new Stage C film command remove only `probe/frames` after parsing the probe receipt. `--keep-frames` retains it. The replacement matrix continues after unavailable layers and writes each outcome. Exit 0 means all checks passed, 2 means functional checks completed with missing validation evidence, and 1 means a failure. The original Stage B AutoTest file is outside this turn’s edit list. Use `rt_stage_c.py matrix` for the corrected behavior.

**Tests.** The eight Meson targets passed. The new native material test feeds four identical opaque replay states, attaches four different front states in reverse ordinal order, and checks both the counters and binary spatial rows. Dropping the alpha annotation made it fail with `caster material reconciliation`. The Python target exercises missing layers, the cleanup boundary, both client extents, independent reference thresholds, compiled core dependencies, the six off guards and that native failure. Restoring the hard-coded window produced `no measured world frames`. Swallowing a missing layer produced exit 0 where 2 was required. A no-op cleanup, bypassed reference check, injected D3D9 dependency and wrongly successful native fault case each failed its corresponding test. Removing each entry guard failed the source check. The real scene suite additionally checks sky against D32, the lit/blocked counts against the PNG, one BLAS per source, staging retirement, zero warm BLAS work and equality across culling modes. [CPU results](../../AutoTest/artifacts/rt_stage_c/cpu-tests.txt) · [Negative tests](../../AutoTest/artifacts/rt_stage_c/contract-negative.json)

## 4. Files and boundary

Line counts below are whole-file counts in the delivered tree. The host prefix is `tools/render_host/dxvk_core/`. **Stage C touched zero files under `src/` and zero `shadow_before_ui.*` files.** There are no wire or existing shader edits.

| Host files | Purpose |
|---|---|
| `d3d9_backend.cpp` 3,469, `d3d9_backend.h` 439, `d3d9_host_main.cpp` 1,684, `rt/scene_fixture.cpp` 89 | Start and settle the experiment on the production device, pass the existing caster annotation, expose fixture commands. |
| `meson.build` 210 | Compile the new shader, core, producer and tests. |
| `nextgen/gltf_scene_pass.cpp` 218, `.h` 39, `nextgen/nextgen_runtime.cpp` 180 | Publish decoded meshes and the real posed list, compact camera draws, capture pre-water depth. |
| `nextgen/cinema_gpu.cpp` 107, `.h` 37 | Pin borrowed views when requested and synchronize the diagnostic copy. |
| New `nextgen/scene_experiment.cpp` 138, `.h` 34, `nextgen/depth_camera.h` 30 | Adapt film data, reconstruct depth, collect measurements and export visibility. |
| New `nextgen/scene_reference.cpp` 150, `.h` 6 | CPU intersections, bilinear alpha, forward-projection and raster comparisons. |
| New `rt/core/indexed_scene.cpp` 254, `.h` 50, `rt/core/structure.h` 43 | Indexed BLAS/TLAS, update, material descriptors, traversal and shared AS sizing. |
| `rt/core/query.cpp` 232, `.h` 50, `rt/core/query_resources.cpp` 116, `.h` 87, `rt/core/ray_device.h` 30 | Reuse the Stage B AS owner, support 2D dispatch and account for scene resources and limits. |
| `rt/ray_dxvk.cpp` 141, `.h` 20 | Check descriptor/range capability and keep dispatch on the tracked DXVK command list. |
| `rt/geometry_observer.cpp` 193, `.h` 58, `rt/world_locations.cpp` 101, `.h` 35 | Reconcile draw-time material bits and attach the classification to the correct spatial row. |

| Other files | Purpose |
|---|---|
| New `subprojects/war3fx/shaders/warvk_rt_sun.comp` 69 | Private raster-depth sun query and reference witness dispatch. |
| `AutoTest/rt_stage_a_runs.py` 132, `AutoTest/rt_stage_a_summary.py` 318 | Post-receipt dump cleanup, measured extent and four material states. |
| New `AutoTest/rt_stage_c.py` 142, `rt_stage_c_results.py` 112 | Leased build, scene and owner film commands, pixel comparisons and measurement verification. |
| New `AutoTest/rt_stage_c_matrix.py` 80, `rt_stage_c_support.py` 19, `rt_stage_c_control.py` 44 | Layer-aware device matrix, bounded cleanup and positive RGBA asset. |
| New `AutoTest/test_rt_stage_c.py` 114, `test_rt_stage_c_material.cpp` 51 | CPU regressions and production material-observer test. |
| `docs/agent-history/2026-11-24-rt-stage-c-report.md` | This report, 181 lines. |

The compiled include path is `indexed_scene.cpp → indexed_scene.h → query.h → scene.h / ray_device.h → Vulkan loader`, plus `structure.h → query_resources.h → query.h`, the generated compute shader and standard headers. `scene.h` uses the standard library. The film adapter knows the glTF loader and DXVK. The core knows indexed vertices, indices, affine instances and alpha material data. A future D3D11 or remote producer can send those values and texture payloads. Its adapter must supply compatible views on the Vulkan device and retain them through completion. A process-local image handle alone cannot do that. The current descriptor limit is 32 alpha views and the scene has fixed topology and instance count during updates.

The build tree is approximately **79.5 MB** and Stage C artifacts **1.12 GB** in decimal units. The final host SHA-256 is `e36e09b501d0628df64a49bd8b7d72d116880bc525600fde44362fd851728c3a`.

## 5. Owner checks, in order

Run from the repository root in PowerShell. Use fresh run names when repeating the procedure. The wrappers check `PAUSE_HEAVY` before acquisition and before launching heavy work, use the cooperative lease, and release it in `finally`. The scene suite takes a separate game lease per process.

```powershell
$b = 'build64_render_host_rt_20261123_a'
$bin = "$b/tools/render_host/dxvk_core"
$art = 'AutoTest/artifacts/rt_stage_c'
$a = 'AutoTest/artifacts/rt_stage_a'
$c = 'AutoTest/rt_stage_c.py'
$lock = 'D:\tmp\AppData\Administrator\Local\Temp\claude\a66d1abe2490ff62\0261171f-6707-49c0-8309-6ba7b932d19e\scratchpad\locks\lock.py'
$f16 = 'build64_render_host_f16_20261119_a/tools/render_host/dxvk_core/warvk-d3d9-host-dev.exe'

# 1. Rebuild. The last line of the build log should say "ninja: no work to do."
python -B $c --lock $lock build
Get-Content "$art/build.log" -Tail 2

# 2. Earlier and new tests, decoded asset census, and device regression.
meson test -C $b --no-rebuild --print-errorlogs warvk-nextgen-unit-test warvk-rt-geometry-test warvk-rt-stage-a-analysis warvk-rt-census-test warvk-rt-scene-contract warvk-rt-stage-b-contract warvk-rt-material-test warvk-rt-stage-c-contract
python -B AutoTest/rt_stage_a_assets.py --decoded "$bin/warvk-rt-asset-census.exe" --json "$art/review-assets.json"
python -B $c --lock $lock matrix --name review-device

# 3. Run all three scenes, both day cameras and the RGBA control.
python -B AutoTest/rt_stage_c_results.py review --run --lock $lock
python -B AutoTest/rt_stage_c_results.py review-sync --run --validation --lock $lock

# Two extra exact-camera timings per day view reproduce the three-launch comparison.
foreach ($n in 2,3) {
  foreach ($shot in 'day2700','day3480') {
    python -B $c --lock $lock scene --shot $shot --name "review-r$n-$shot"
  }
}

# 4. Inspect the raster and visibility images.
foreach ($shot in 'day2700','day3480') {
  Invoke-Item "$art/review-$shot/capture/frame_000002.png"
  Invoke-Item "$art/review-$shot/capture/scene_2_sun.png"
}

# 5. Recheck CPU witnesses, all pixels, AS accounting and culling from disk.
python -B AutoTest/rt_stage_c_results.py review
(Get-Content "$art/review-day3480/capture/scene_2.json" -Raw | ConvertFrom-Json).reference
(Get-Content "$art/review-control/capture/scene_2.json" -Raw | ConvertFrom-Json).reference

# 6. Owner-only live film parity, using the same two-frame config as the Stage B review.
$cfg = "$a/cv1-short/f2700-t2-M/config_000.json"
python -B $c --lock $lock film --name review-f16 --config $cfg --host $f16
python -B $c --lock $lock film --name review-off --config $cfg --host "$bin/warvk-d3d9-host-dev.exe"
python -B AutoTest/rt_stage_a_summary.py pictures "$art/review-f16/capture" "$art/review-off/capture"
```

Expected results are **8/8** Meson targets, decoded agreement on every field, twelve identical colour/depth frame pairs across the four views, three identical culled-query sun images, zero reference errors, positive-control rejections and two identical live film PNGs. The layer-aware commands write their receipts even when layers are unavailable. In an elevated shell an exit of 2 is reported as *not validated here*. My final synchronization and device receipts are under `sync-*` and `release-device-*`. A specific camera can be run with `scene --shot day2700 --name NEW`; `--depth-only` selects raster measurement, and `--cull` enables camera culling independently.

For the owner’s next geometry recording, for example, run `python -B AutoTest/rt_stage_a_runs.py game --lock $lock --name review-echo-material --kind echoisles`, then `python -B AutoTest/rt_stage_a_summary.py geometry "$a/review-echo-material/geometry.jsonl" --window 1000 --json "$art/review-echo-material.json"`. Inspect `client_extents`, `material_states` and `material_evidence`. The old recordings remain usable for the extent check.

## 6. Changes to D and E

**D can proceed with the full TLAS, transform-only wind and independent camera culling.** Replace the fixture’s synchronous D32 round trip with a GPU depth input before optimizing traversal. The diagnostic path spends 29–32 ms recording a frame containing only a few milliseconds of traversal. Preserve the signed sun direction and test receiver ownership, protected matte and the horizon crossing around 3053. Keep the existing cascade path for volumetrics. The owner’s existing Stage A film baseline remains the live timing reference.

**E still needs a separate feasibility measurement for secondary shading.** Retain compact traversal geometry and borrowed material views. Budget surface attributes, texture residency, accumulation and denoising with their own peak and per-view measurements. Measure divergent sky and bounce rays on the actual 2700 and 3480 cameras before setting sample counts. Stage C supports a direct-sun feasibility decision. It does not establish a multi-bounce cost or Tier 1 game-stream coverage.

**Owner decision before judging foliage in D.** The present film assets yield geometric leaf silhouettes. If an opacity atlas or a different material channel was intended, identify it and rerun this same workload with that content before using these candidate tails to budget foliage. The current assets are sufficient to begin D’s receiver and signed-sun work.