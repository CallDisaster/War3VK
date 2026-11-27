Stage B 已在 RTX 4060 Ti 上构建并通过设备测试。默认关闭；关闭和未设置开关时，Vulkan 建链参数与 Stage A 基准一致。
四条射线分别验证了不透明命中、穿过 MASK 孔、完全未相交、命中 MASK 实心区。随后原光栅路径的 16,384 字节读回全部一致。
同步验证通过；实测 GPU 提交被阻塞时资源仍存活，完成后 25 个对象均已释放。微型场景显存分配峰值为 6,624 字节。
11 种强制缺失或失败均回退成功。真实片场 fixture 已默认左手系，两帧在 RT 关闭与开启但不发查询时逐像素一致。
尚待业主核验 f16 与新宿主的实机电影像素。未运行 Warcraft，未在真实缺少 RT 的显卡上测试。三图覆盖率和 Tier 1 仍待定。

## 1. Delivery and evidence

The production host and `warvk-rt-device-test.exe` are each **9,265,152 bytes**, with the same SHA-256, `E4CA94868703F3AA3F986143409CCA618435C4A3E74019C328F26FF50150EF07`. Both link the same objects and use the production device factory and command stream. The assigned build completed. A second BelowNormal `ninja -j2` and its dry run both returned `no work to do`. Six Meson targets passed. Build and game leases were released. The build tree occupied **76.7 MB** and Stage B artifacts **40.2 MB** in decimal units.

`WARVK_RT_DEVICE=1` requests the optional device at startup. `WARVK_RT_MEASURE=1` enables per-resource accounting and per-operation timing on that device. The only caller that issues a query in B is the no-game device test. Film rendering can use the enhanced device without creating a ray pipeline or building an AS. The fixture defaults to LH and still accepts explicit `rh`. The frozen Stage A Python wrapper supplies its own handedness argument, so use `--hand lh` with that wrapper.

| Final RTX 4060 Ti measurement | Result |
|---|---|
| Four GPU readbacks | Opaque instance 0 at `t=2`, zero candidates. MASK hole, one candidate and a miss. Geometric miss, zero candidates. Solid MASK texel on instance 1 at `t=2`, one candidate. Both hits identified primitive 0. |
| Stock draw immediately after the query | Known green triangle and background. All 64×64×4 bytes matched the stock control in both DXVK descriptor modes. |
| BLAS / TLAS / dispatch, GPU ms | Descriptor buffers **0.046624 / 0.022816 / 0.004096**. Descriptor sets **0.046560 / 0.023552 / 0.004096**. |
| Same operations, CPU ms | **0.3207 / 0.0466 / 0.0617** and **0.4975 / 0.0478 / 0.0888** respectively. These are command-recording intervals, one validation-enabled sample per mode. |
| AS and scratch bytes | BLAS size **2,560**, requested scratch **512**. TLAS size **2,176**, requested scratch **896**. Both builds reused one aligned scratch buffer backed by **1,024** bytes. |
| Lifetime and accounting | **25** Vulkan handles across **15** kinds. Peak explicit device allocation **6,624 bytes**, live **0** after releasing the readback ticket. All per-kind driver host allocation balances returned to zero. |
| Default, OFF and fallback | **14** API-dump comparisons passed against stock controls. Eleven injected cases exercised fallback. The late missing-entry-point case created and destroyed the optional device before using stock. |
| Real film fixture, frames 2699–2700 | Both 1902×963 images matched between B OFF, B enabled-idle and the owner's Stage A LH fixture. Both B runs matched the live film on pose, camera, placements, triangles, MASK triangles and legacy admission. Warm raster allocator use/reservation was **2,879,874,816 / 3,732,937,728 bytes** in both arms. |

The ledger reports buffer payload, actual `VkDeviceMemory` allocation, AS scratch requirements and Vulkan host-allocation callback high-water marks by kind. The aggregate peak tracks simultaneously live explicit device allocations. Driver-private GPU storage for opaque pipeline objects has no byte count exposed through these calls. The tiny dispatch does not establish a foliage traversal rate. [Device receipt](../../AutoTest/artifacts/rt_stage_b/release-on/result.json) · [API comparisons](../../AutoTest/artifacts/rt_stage_b/release-audit.json) · [Film fixture comparisons](../../AutoTest/artifacts/rt_stage_b/release-film-checks.json)

I did not launch Warcraft or run a game gate. The **B versus f16 live-film pixel check is pending**. Comparing the owner's existing LH fixture to their f16 game capture directly produced a pixel difference at the first time, even though the six film-input fields matched. The fixture omits the native game scene. The owner's quiet-machine Stage A medians remain the film baseline, **0.146 s/view at night and 0.30–0.34 s/view by day**. The three-map census and OFF-pacing pairs remain owner checks.

## 2. Files and producer boundary

Counts are whole-file lines in the shared working tree. The host paths in the table are relative to `tools/render_host/dxvk_core/`.

| File | Stage B change |
|---|---|
| `src/dxvk/dxvk_adapter.h` (336) | Declares the Win64 per-create callback overload so the host can request an optional bundle for one device. Diff **+6**. |
| `src/dxvk/dxvk_adapter.cpp` (359) | Calls that callback at the native create boundary when supplied and exposes DXVK's selected queue-family indices on Win64. The ordinary call still supplies the original create info and allocator. Diff **+18/−1**. |
| `d3d9_backend.cpp` (3,457), `d3d9_backend.h` (437) | Startup gate, device ownership, adapter to the current command stream, and a no-game test hook that holds and releases a real GPU submission. |
| `d3d9_host_main.cpp` (1,683), `rt_device_test.cpp` (124) | CLI entry, synthetic scene, readback assertions, stock draw and accounting receipt. |
| `rt/scene_fixture.cpp` (85), `meson.build` (199) | LH default and explicit projection override. Build the private shader, host, device test and CPU contracts. |
| `rt/ray_dxvk.h` (20), `rt/ray_dxvk.cpp` (139) | Probe the selected adapter, negotiate or roll back the bundle, retain work on the DXVK command list and restore stock bindings. |
| `rt/core/scene.h` (37), `rt/core/scene.cpp` (32), `rt/core/ray_device.h` (28) | Producer geometry, transforms, alpha and rays, input validation, and the core's Vulkan device/dispatch contract. |
| `rt/core/query.h` (50), `rt/core/query.cpp` (269) | Recording interface, completion ticket, tiny AS builds, barriers, private pipeline, dispatch and results. |
| `rt/core/query_resources.h` (87), `rt/core/query_resources.cpp` (115) | Scoped object/backing ownership, partial-construction cleanup, addressable allocations and accounting. |
| `subprojects/war3fx/shaders/warvk_rt_query.comp` (41) | New compute shader for opaque and UV-dependent cutout intersections. |
| `AutoTest/rt_stage_b.py` (208), `AutoTest/rt_stage_b_audit.py` (97) | Leased build, device matrix, fixture and owner film commands, receipt checks and Vulkan API comparison. |
| `AutoTest/test_rt_stage_b_scene.cpp` (36), `AutoTest/test_rt_stage_b.py` (93) | Native input contract, compiled include boundary, OFF path, accounting and API-audit regression tests. |
| `docs/agent-history/2026-11-24-rt-stage-b-report.md` | This report. |

Those two adapter files are the complete Stage B `src/` change. The 32-bit preprocessor path retains the original device creation. I inspected that path and did not build x86. Stage B made no change to `src/vulkan/`, `src/d3d9/`, `shadow_before_ui.*`, the wire, existing shaders or existing AutoTest files.

```text
rt_device_test.cpp  ->  D3D9 backend + rt/ray_dxvk.h       [host adapter]
rt/ray_dxvk.h       ->  DXVK device/context + core/query.h
core/query.cpp      ->  core/query_resources.h + generated shader words
core/query_resources.{cpp,h} -> core/query.h
core/query.h        ->  core/scene.h + core/ray_device.h
core/scene.{cpp,h}  ->  standard C++ library
core/ray_device.h   ->  vulkan_loader.h -> Vulkan headers + DXVK reference counting
```

The compiler dependency lists for all three core translation units passed the forbidden-header check. A future Audastra producer can hand over owned object-space positions and UVs, triangle order, object-to-world matrices and alpha samples/cutoffs with matching material identity. A process or D3D11 boundary also needs a snapshot lifetime and a completion agreement. B accepts CPU arrays, one non-indexed mesh and a 2×2 alpha payload. A producer can copy into that contract today. Zero-copy exchange, indexed meshes, full textures and persistent identities require additional design.

## 3. OFF guarantee and failure evidence

At `d3d9_backend.cpp:1488` the host samples `WARVK_RT_DEVICE` before opening the cinema runtime. Only the enabled arm reads the measurement switch and enters capability probing. The stock arm calls `adapter->createDevice()`. At `src/dxvk/dxvk_adapter.cpp:175` and `:263` that selects the original `vkCreateDevice` call with the original extensions, feature chain and null allocator. The host owner carries one nullable pointer. There is no RT check in the film draw loop. In the tiny stock fixture, the unset and explicit-zero API dumps matched the frozen Stage A create call, all **40 extensions**, feature values and checked allocation/binding parameters, including **7** memory allocations, **5** buffers and **12** images. Enabled-idle added three extensions and two feature bits. The unmeasured active-query trace showed two AS builds and one additional dispatch with zero additional timestamp calls.

| Test | Failure observed |
|---|---|
| `warvk-rt-scene-contract` | A valid mirrored instance survived before and after eight rejected inputs. Temporarily making the singular-transform case invertible produced **7/8**, exit 1. Restored. |
| `warvk-rt-stage-b-contract` | The compiled dependency check exposed an SDK `d3d9.h` dependency during development. Its negative inputs cover D3D9, game, producer and wire headers. In-memory mutations also rejected a bypassed startup flag, a changed stock callback, extra capability/allocation/pipeline/AS calls, a changed feature bit, missing resource accounting, a leak, a wrong peak and an invalid timestamp. |
| Device hit and stock-state checks | Temporarily accepting every alpha texel changed ray two from a miss to an instance-1 hit. The executable exited 1. An earlier stock draw produced `VUID-vkCmdSetDescriptorBufferOffsetsEXT-pBufferIndices-08065` even with matching pixels. Restoring DXVK's external-rendering boundary after the private set fixed the descriptor heaps. |
| Synchronization and retirement | Two temporary same-address writes produced `SYNC-HAZARD-WRITE-AFTER-WRITE` and failed the validation wrapper with all four hits still correct. Restored. In the passing build, early readback threw, a submitted list stayed live behind an unsignaled timeline semaphore, and readback succeeded after release and GPU completion. Both descriptor modes passed synchronization validation. |
| Fallback and film controls | All eleven forced cases disabled RT, logged the reason and preserved the stock draw. The old RH film control failed on `camera_hash` at `112.458333333333`. The new default matched the live LH fingerprint at both times. A genuinely unsupported adapter was unavailable. |

The four accepted Stage A tests passed again. The independent census and production decoder agreed on every field. The output JSON was byte-identical to `cv1-assets.json`, including **32,471,208** placed day/night triangles and **16,609,191** MASK triangles.

## 4. Owner checks, in order

Run from the repository root in PowerShell. Use fresh output names on repeats. The build and no-game wrappers check `PAUSE_HEAVY` at launch and again under the lease. The device matrix includes measured ON under both descriptor modes, unmeasured ON, OFF, unset, enabled-idle and each forced failure. Receipts land under `$art/<name>/`.

```powershell
$b = Join-Path $PWD 'build64_render_host_rt_20261123_a'
$bin = Join-Path $b 'tools/render_host/dxvk_core'
$h = Join-Path $bin 'warvk-d3d9-host-dev.exe'
$f16 = Join-Path $PWD 'build64_render_host_f16_20261119_a/tools/render_host/dxvk_core/warvk-d3d9-host-dev.exe'
$art = Join-Path $PWD 'AutoTest/artifacts/rt_stage_b'
$a = Join-Path $PWD 'AutoTest/artifacts/rt_stage_a'
$cfg = Join-Path $a 'cv1-short/f2700-t2-M/config_000.json'
$lock = 'D:\tmp\AppData\Administrator\Local\Temp\claude\a66d1abe2490ff62\0261171f-6707-49c0-8309-6ba7b932d19e\scratchpad\locks\lock.py'
$wrap = 'AutoTest/rt_stage_b.py'

# 1. Rebuild. Expect two "no work to do" lines.
python -B $wrap --lock $lock build
Get-Content "$art/build.log" -Tail 4

# 2. Stage B CPU targets. Expect 2 passed.
meson test -C $b --no-rebuild --print-errorlogs warvk-rt-scene-contract warvk-rt-stage-b-contract

# 3. No-game device matrix and API audit. Expect 14 comparisons passed.
python -B $wrap --lock $lock matrix --name review-b
python -B AutoTest/rt_stage_b_audit.py review-b --json "$art/review-b-audit.json"
Get-Content "$art/review-b-on/result.json"

# Same film fixture without a handedness argument. Expect 2 equal images and 2 matching views.
python -B $wrap --lock $lock fixture --config $cfg --name review-fixture-off
python -B $wrap --lock $lock fixture --config $cfg --name review-fixture-idle --enable
python -B AutoTest/rt_stage_a_summary.py pictures "$art/review-fixture-off/capture" "$art/review-fixture-idle/capture"
python -B AutoTest/rt_stage_a_summary.py compare "$art/review-fixture-idle/capture" "$a/cv1-film/capture"

# 4. Inspect the complete Stage B device-chain changes.
git diff -- src/dxvk/dxvk_adapter.h src/dxvk/dxvk_adapter.cpp

# 5. Owner-operated live film. Expect 2 pixel-identical frames in each comparison.
python -B $wrap --lock $lock film --config $cfg --name review-f16 --host $f16
python -B $wrap --lock $lock film --config $cfg --name review-film-off --host $h
python -B $wrap --lock $lock film --config $cfg --name review-film-idle --host $h --enable
if (-not (Select-String -Quiet -SimpleMatch 'Ray query device enabled' -Path "$art/review-film-idle/probe/logs/*host.log")) { throw 'Idle arm did not enable RT' }
python -B AutoTest/rt_stage_a_summary.py pictures "$art/review-f16/capture" "$art/review-film-off/capture"
python -B AutoTest/rt_stage_a_summary.py pictures "$art/review-f16/capture" "$art/review-film-idle/capture"

# 6. Stage A regression and decoded census. Expect 4 passed and agreement on every field.
meson test -C $b --no-rebuild --print-errorlogs warvk-nextgen-unit-test warvk-rt-stage-a-analysis warvk-rt-census-test warvk-rt-geometry-test
python -B AutoTest/rt_stage_a_assets.py --decoded "$bin/warvk-rt-asset-census.exe" --json "$art/review-assets.json"
```

The eleven injected cases are `VK_KHR_acceleration_structure`, `VK_KHR_deferred_host_operations`, `VK_KHR_ray_query`, `bufferDeviceAddress`, `accelerationStructure`, `rayQuery`, `computeQueue`, `vertexFormat`, `limits`, `dispatch` and `create`. To repeat one, run `python -B $wrap --lock $lock device --name review-one --enable --missing rayQuery`. On a genuinely unsupported adapter, use `--enable --expect-unavailable` with a fresh name. The owner film helper passes `--host`, `--env WARVK_RT_DEVICE=0|1` and `--env WARVK_RT_FILM_TIMERS=0` through the existing probe. The authored config selects the shot. The `capture` directory contains the comparison PNGs.

## 5. Stage C and decisions

B establishes device negotiation, actual triangle queries, UV-dependent candidate acceptance, resource retirement and return to raster. Stage C still needs the production glTF producer, indexed geometry reuse, pose and wind updates, texture-backed material alpha, and day/night/reflection comparisons against raster and CPU reference. It must measure cold peak, build/update times, opaque versus MASK traversal and candidate tails at 2700 and 3480. B's dedicated per-buffer allocations and per-query pipeline creation suit the bounded test. Real-set sizing and reuse need their own measurements before adopting that allocation strategy.

No new owner decision is required to start the Stage C experiment. The existing **2 s/view** budget and **2 GiB additional peak** investigation threshold stand. The future editor producer can use the same geometry boundary. The three-map census still determines whether the frozen game submission can support Tier 1.