A 阶段已在独立 x64 构建目录完成；最终宿主重建无待办，四个 Meson 测试目标全部通过。  
日、夜主场景每视图均提交 32,471,208 个三角形，其中 MASK 为 16,609,191。原级联准入日景 248 个实例、夜景 32 个，与评估一致。  
RTX 4060 Ti 上，最终宿主的日景热帧用时 622 ms，其中级联图占 GPU 221 ms，CPU 等读回 357 ms，PNG 编码与写流 220 ms。等待与 GPU 时间有重叠。  
第 3480 帧附近的 16 个反射视图，热帧间隔中位数 813 ms。以上为无游戏夹具实测；五段实片、游戏内 OFF 对照和三图覆盖率仍待您运行。  
观察器为每个世界绘制保留序号，输出可恢复的 Warcraft 世界坐标、包围盒、来源与准入结果。无可靠坐标的绘制会明确标为未知。  
最终宿主日景两帧的计时开关对照逐像素一致。尚不能据此判定一档可行。本次未启动 Warcraft，也未进入 B 阶段。

## 1. Delivered and verified

| Deliverable | What ran | Remaining acceptance |
|---|---|---|
| Asset census | Independent accessor/image-header walk and native production decode agreed on every reported field for day, night and reflection. JSON and a terminal table are available. | Complete for the three measured manifests. |
| Film timers | CPU and GPU samples on real scene draws, including interleaved MASK depth, color, map, receiver, sky, clouds, grade and copy. CPU samples cover readback wait, WIC encode, file stream and publication. | Five 48-frame M/B film windows and measurement overhead in the game. |
| No-game fixture | The candidate executable loaded the real timeline and models through the production loader, emitted actual DXVK draws, executed the native map and receiver, and captured PNGs. The final executable reproduced both day images and draw fingerprints from the earlier link. | A same-config game capture is required to establish equivalence with the live film. The fixture supplies an empty native scene and a right-handed seed projection. |
| Native geometry | Production observer and binary spatial trace exercised by the CPU test. The decoder matched an independent placement at `(101,202,30)` in 4/4 frames, found caster admission in 3/4, and found zero matches for the absent control. | Lost Temple, Echo Isles and 生与死. Coverage and gameplay timing are **undetermined**. |
| Owner procedure | Ten real timeline configs and the scripted blocker model/reference were generated. Commands are below. | Map copies, editor exports, game launches and independent class-wide coverage labels belong to the owner. |

The final host is `build64_render_host_rt_20261123_a/tools/render_host/dxvk_core/warvk-d3d9-host-dev.exe`, 9,211,904 bytes, SHA-256 `D186F94569813274CE9B8A72BD6848B8285D5ADF56259145ECAEE7191BCCB473`. The f16 control hashes to `9E25BE1B1ECDAE5459E72F6E64184CD8186370DEB56F131C361064CA86AD0196`. The final build used the assigned lease, BelowNormal priority and `-j2`. All six offscreen fixture processes exited successfully under separate game leases. Their measured frame loops totaled 385.5 s. Both leases were released.

## 2. Files and footprint

Numbers in parentheses are **current whole-file lines**, including existing work in the shared tree. They describe the files to review without attributing other authors’ changes to this session.

| Directory | Files touched | Purpose |
|---|---|---|
| `tools/render_host/dxvk_core/` | `d3d9_backend.cpp` (3414), `d3d9_backend.h` (431), `d3d9_host_main.cpp` (1682), `meson.build` (183) | Validated draw batches, buffer revisions, world boundaries, stream timing, fixture entry and build/test targets. |
| Same directory | `shadow_before_ui.cpp` (700) | Carries the actual caster refusal from `AppendShadowCaster`, supplies authored-set admission counts, and installs the film timestamp callback while measuring the native pass. |
| Same directory | `shadow_before_ui.h` (86) | Returns the existing admission result to the observer at the calling draw. |
| `src/d3d9/` | `d3d9_war3_shadow.cpp` (12904) | Two x64-only markers enclose the receiver's motion, visibility, history barrier and final receiver work inside its actual command recording. A host-side wrapper around the entire shadow pass could not separate that interval. |
| `src/d3d9/` | `d3d9_war3_shadow.h` (1361) | x64-only callback storage and dispatch for the film clock, including the existing directional-map boundaries. The legacy six-slot query consumer retains its indices. These are the only two `src/` files touched. |
| `tools/render_host/dxvk_core/nextgen/` | `scene_assets.cpp` (46), `scene_assets.h` (16), `gltf_scene_pass.cpp` (195), `gltf_scene_pass.h` (34) | Shared production scene loading and texture policy, measured/unmeasured raster paths and actual draw/admission counters. |
| Same directory | `nextgen_runtime.cpp` (178), `nextgen_runtime.h` (47), `cinematic_config.schema.json` (163), `cinematic_director.cpp` (146), `cinematic_director.h` (39), `wic_image_io.cpp` (116), `wic_image_io.h` (11) | Startup switch, load/pass timing, capture identity, WIC stream accounting. |
| `tools/render_host/dxvk_core/rt/`, all new | `asset_census.cpp` (94), `film_timers.cpp` (168), `film_timers.h` (57), `scene_fixture.cpp` (80), `geometry_observer.cpp` (171), `geometry_observer.h` (54), `world_locations.cpp` (100), `world_locations.h` (35), `blocker_witness.cpp` (82), `blocker_witness.h` (31) | Decoded census, timestamp pages, production fixture, frame/draw observation, placement coordinates and independent triangle control. |
| `AutoTest/`, all new | `rt_stage_a.md` (114), `rt_stage_a_build.py` (52), `rt_stage_a_runs.py` (127), `rt_stage_a_assets.py` (101), `rt_stage_a_summary.py` (303), `rt_stage_a_locations.py` (174), `rt_stage_a_blocker.py` (144), `test_rt_stage_a.py` (252), `test_rt_stage_a_geometry.cpp` (129) | Runbook, leased build/launch, independent census, timing/coverage, editor join, control model, CPU and native tests. |
| `docs/agent-history/` | `2026-11-23-rt-stage-a-report.md` (200) | This report. |

Build tree **64,795,709 bytes**. Artifacts under `AutoTest/artifacts/rt_stage_a/` **42,542,186 bytes**. The largest run was `measured-reflection/` at 30,986,410 bytes. The final day ON/OFF directories were 2,349,986 and 2,342,108 bytes. The five-window inputs were 863,007 bytes. The frozen front, wire, existing AutoTest runners, shaders and film source received no edits from this task. Thirteen protected baseline hashes, including the f16 binary, two shaders and the checked film inputs, matched at closeout.

## 3. Measurements against the assessment

| Metric | Day | Night | Reflection | Assessment comparison |
|---|---:|---:|---:|---|
| Assets / source primitives | 27 / 110 | 27 / 110 | 18 / 98 | All three asset counts and the day primitive count match |
| Source vertices | 3,666,546 | 3,666,546 | 3,088,957 | Day matches |
| Source triangles | 4,628,043 | 4,628,043 | 3,548,234 | All match |
| Placed primitives | 6,255 | 6,255 | 5,879 | All match |
| Placed vertices | 26,149,965 | 26,149,965 | 20,868,096 | All match |
| Placed triangles | 32,471,208 | 32,471,208 | 22,871,238 | All match |
| MASK primitives / triangles | 5,137 / 16,609,191 | 5,137 / 16,609,191 | 5,091 / 15,352,149 | Day MASK triangles match |
| OPAQUE / BLEND triangles | 15,862,017 / 0 | 15,862,017 / 0 | 7,519,089 / 0 | Day OPAQUE count matches |
| Wind placements | 5,693 | 5,693 | 5,647 | Day matches |
| Legacy caster placements / triangles | 248 / 7,646,321 | 32 / 1,804,399 | 247 / 7,094,641 | Both main placement counts and all triangle counts match |
| Mesh payload, bytes | 290,195,460 | 290,195,460 | 240,272,056 | Day rounds to 276.75 MiB |
| Images / base BGRA bytes | 99 / 1,660,944,384 | 99 / 1,660,944,384 | 72 / 1,207,959,552 | Day matches 99 and 1,584 MiB |
| Nominal mipped bytes | 2,164,260,744 | 2,164,260,744 | 1,565,873,408 | Day matches about 2,064 MiB |

**GPU fixture.** All captures used the RTX 4060 Ti at 1902×963. The two short controls deliberately selected the full day and night manifests at film camera times 2699–2700 and 1899–1900. The 16-view run used the actual reflected B configuration at 3472–3487. Each captured frame’s placed, MASK and admitted counts agreed with its manifest. The map and receiver executed. There were zero declined draws and zero missing applicable GPU measurements. Night and reflection ran on the pre-mutation link `6CF0EE86467804E16F65DE67B5522C6C6E270DE54EFDDCA4BB0385FCDA08C483`. Day ON/OFF was repeated successfully on the final link.

| Observation | Final day, second frame | Night, 2 warmed frames, median | Reflection, 16 warmed frames, median |
|---|---:|---:|---:|
| Production scene load, ms | 15,124 | 14,019 | 9,683 |
| Cold first fixture frame including load, s | 57.87 | 61.57 | 46.58 |
| Frame CPU wall / GPU, ms | 621.81 / 353.67 | 717.91 / 130.92 | 815.30 / 330.65 |
| Camera color / MASK depth GPU, ms | 66.22 / 59.09 | 66.84 / 53.80 | 60.34 / 55.79 |
| Cascade map / receiver GPU, ms | 221.21 / 0.39 | 4.62 / 0.46 | 205.36 / 0.46 |
| Peak sampled all-heap allocator reservation, bytes | 3,732,937,728 | 4,686,444,544 | 3,534,364,672 |
| Peak process working set, bytes | 4,088,438,784 | 4,087,709,696 | 3,114,409,984 |

On the final warm day frame, GPU sky/clouds/grade/copy were 0.28/5.25/0.08/0.93 ms. CPU readback wait was **356.87 ms**. WIC took **220.00 ms**, including 7.18 ms in synchronous file-stream calls and 212.83 ms in codec/setup/finalization. Rename and manifest publication took a further 34.11 ms. The receiver was small in the warmed fixtures. The cascade maps, camera passes and capture path are individually material. GPU work overlaps the CPU wait. Inclusive and nested pass times cannot be added to recover frame time.

Reflection view intervals had median **813.38 ms**, p95/p99 **1,067.86 ms** over 15 intervals. The two independent warm day observations were 622.90 and 1,079.80 ms apart from their preceding views. The assessment’s 0.15–0.51 s/view came from the film workflow. Instrumented fixture samples with shared-machine variability cannot revise that historical baseline or qualify the 2 s/view budget. Final day ON/OFF showed equal 3,732,937,728-byte allocator reservations and 2,879,857,920 logical all-heap bytes. Sampled local committed memory was 2,691,514,368 bytes on day ON. These are raster measurements. The owner’s **2 GiB additional peak** gate remains open for later RT work.

## 4. Owner checks, in order

Run from the repository root in PowerShell. Use fresh output names for repeat runs. The build and fixture wrappers check `PAUSE_HEAVY` before acquiring the lease and again before the heavy command. The fixture timeout is 110 s. The owner’s game probes use 190 s and a 220 s watchdog. The detailed map setup and trace formats are in [the runbook](../../AutoTest/rt_stage_a.md).

```powershell
$art = Join-Path $PWD 'AutoTest/artifacts/rt_stage_a'
$b = Join-Path $PWD 'build64_render_host_rt_20261123_a'
$bin = Join-Path $b 'tools/render_host/dxvk_core'
$h = Join-Path $bin 'warvk-d3d9-host-dev.exe'
$f16 = Join-Path $PWD 'build64_render_host_f16_20261119_a/tools/render_host/dxvk_core/warvk-d3d9-host-dev.exe'
$lock = 'D:\tmp\AppData\Administrator\Local\Temp\claude\a66d1abe2490ff62\0261171f-6707-49c0-8309-6ba7b932d19e\scratchpad\locks\lock.py'

python -B AutoTest/rt_stage_a_build.py --lock $lock
Get-Content "$art/build.log" -Tail 6
meson test -C $b --no-rebuild --print-errorlogs warvk-nextgen-unit-test warvk-rt-stage-a-analysis warvk-rt-census-test warvk-rt-geometry-test
python -B AutoTest/rt_stage_a_assets.py --decoded "$bin/warvk-rt-asset-census.exe" --json "$art/review-assets.json"
```

Expect two `ninja: no work to do.` results, four passing tests, and `decoded_agrees: true` in the census JSON.

**Film baseline.** The prepared jobs cover 1876–1923, 2676–2723, 3029–3076, 3456–3503 and 5776–5823 inclusive, each in M and B. They use the film's own chunk writer, draft cloud setting and eight warmup frames. Use the exact production quality config when comparing with an existing production run. For the existing `gl.py` workflow, select `$h` as the probe’s `--host` and set top-level `"stageATimers": true` in the generated NextGen config, or pass `--env WARVK_RT_FILM_TIMERS=1` to the probe. An explicit environment value `0` takes precedence. `WARVK_CINEMATIC_CAPTURE_DIR` selects the output directory. The host writes `rt_film_timing.jsonl` beside the PNGs and `capture_manifest.json`.

```powershell
$jobs = Get-Content "$art/film-input/jobs.json" -Raw | ConvertFrom-Json
foreach ($j in $jobs) {
    $id = ("review-f{0}t{1}{2}" -f $j.center,$j.take,$j.view).ToLowerInvariant()
    python -B AutoTest/rt_stage_a_runs.py film --host $h --name $id --config $j.config --lock $lock
    if ($LASTEXITCODE) { throw "Film failed at $id" }
    python -B AutoTest/rt_stage_a_summary.py timing "$art/$id/capture" --json "$art/$id/timing.json"
    if ($LASTEXITCODE) { throw "Invalid capture at $id" }
}
```

Expect 48 distinct manifest-matched frames per job, zero declined camera draws and zero missing applicable GPU samples. CPU-only rows have null GPU time. A pass with zero calls was skipped. For the film target inspect view-interval p50 ≤2 s and p95 ≤3 s, and report cold load separately.

**Same-camera fixture and OFF checks.** This short config uses the actual scene selected by the film at 2700. It differs from the intentionally full-day control in §3. The fixture also accepts other authored cameras/times through a production config/timeline.

```powershell
python -B AutoTest/rt_stage_a_runs.py prepare --name review-short --center 2700 --frames 2 --warmup 1
$j = (Get-Content "$art/review-short/jobs.json" -Raw | ConvertFrom-Json)[0]
python -B AutoTest/rt_stage_a_runs.py fixture --name review-fixture --config $j.config --lock $lock
python -B AutoTest/rt_stage_a_runs.py fixture --name review-fixture-off --config $j.config --off --lock $lock
python -B AutoTest/rt_stage_a_summary.py pictures "$art/review-fixture/capture" "$art/review-fixture-off/capture"
python -B AutoTest/rt_stage_a_runs.py film --host $h --name review-film --config $j.config --lock $lock
python -B AutoTest/rt_stage_a_summary.py compare "$art/review-fixture/capture" "$art/review-film/capture"

foreach ($r in 1..8) {
    if (Test-Path (Join-Path (Split-Path $lock) 'PAUSE_HEAVY')) { throw 'Heavy work paused' }
    $order = @()
    if (($r % 2) -eq 0) { $order += '--candidate-first' }
    python -B AutoTest/run_nextgen_off_parity.py --release-host $f16 --host $h --output "$art/review-parity-$r" @order
    if ($LASTEXITCODE) { throw "OFF parity round $r failed" }
}
python -B AutoTest/rt_stage_a_runs.py film --off --host $f16 --config $j.config --name review-stock-off --lock $lock
python -B AutoTest/rt_stage_a_runs.py film --off --host $h --config $j.config --name review-new-off --lock $lock
python -B AutoTest/rt_stage_a_summary.py pictures "$art/review-stock-off/capture" "$art/review-new-off/capture"
```

Expect two equal decoded RGBA frames, two matching posed-set/camera/admission records, and equal stock/candidate dumps in both parity scenarios and all arm orders. Keep shader revisions fixed across each pair. A camera fingerprint mismatch invalidates the live-film comparison. Use `--hand lh` only if the game projection is independently known to be left-handed. The existing OFF parity runner measures pixels. For the 1% median / 2% p99 OFF pacing gate, also pair frozen-front probe receipts from f16 and the candidate with observation disabled.

**Three maps and the editor reference.** Export one JSON array per map at `$art/<key>-placed.json`, with unique `id`, `model`, `position:[x,y,z]`, and optional four-character `rawcode`. Include object height in Z. The observer emits `geometry.jsonl` and `geometry.locations.bin` under the named run directory. Every submitted world draw has a frame ordinal. Expanded rows contain the Warcraft world-space origin and/or bounds in map units, Z up, with provenance and an explicit reason for an unrecoverable position. The host joins caster annotations at their validated batch index. The editor supplies model paths. A draw can have multiple placement candidates or an unknown model.

Create the three map copies below. Import `$art/control/rt_blocker.mdx` at the origin with unit scale and zero yaw. Use the flat visible z=0 receiving strip x=850..1550, y=−100..100 and incoming sun (+0.994521895,0,−0.104528463). Run the map script from map-ready time. Hold eye (−400,−650,580) toward (0,0,70) through 12 s. Move to eye (1200,−600,520) toward (1200,0,0) by 20 s, hold through 35 s and return by 50 s. Over 50–80 s pan eye (0,−850,620) to (700,−850,620) following a hero past a tree and alpha card. Orbit 90° over 80–105 s with the dying-unit, building and attachment controls. Hold, pause/resume and return by 130 s. The runbook gives the translation rule for another flat site. Actual camera matrices, a visible positive control, and projected receiver pixels determine which observations qualify.

```powershell
$copies = 'E:\Work\War3_AutoTestSandbox\Maps'
$maps = [ordered]@{losttemple='rt-losttemple.w3m'; echoisles='rt-echoisles.w3x'; shengyusi='rt-shengyusi.w3x'}
foreach ($k in $maps.Keys) {
    $map = Join-Path $copies $maps[$k]
    python -B AutoTest/rt_stage_a_runs.py game --kind $k --map $map --host $f16 --name "$k-f16" --baseline --lock $lock
    python -B AutoTest/rt_stage_a_runs.py game --kind $k --map $map --host $h --name "$k-off" --baseline --lock $lock
    python -B AutoTest/rt_stage_a_runs.py game --kind $k --map $map --host $h --name "$k-on" --blocker "$art/control/blocker.json" --lock $lock
    $trace = "$art/$k-on/geometry.jsonl"
    python -B AutoTest/rt_stage_a_summary.py geometry $trace --window 1000 --json "$art/$k-on/summary.json"
    python -B AutoTest/rt_stage_a_locations.py $trace --placed "$art/$k-placed.json" --frames 1000 --json "$art/$k-on/placements.json"
    python -B AutoTest/rt_stage_a_locations.py $trace --placed "$art/$k-placed.json" --first 120 --frames 1 --rows "$art/$k-on/draws120.jsonl" --json "$art/$k-on/frame120.json"
    python -B AutoTest/rt_stage_a_blocker.py measure $trace "$art/control/blocker.json"
    python -B AutoTest/rt_stage_a_summary.py pace "$art/$k-f16/probe/receipt.json" "$art/$k-off/probe/receipt.json"
    python -B AutoTest/rt_stage_a_summary.py pace "$art/$k-off/probe/receipt.json" "$art/$k-on/probe/receipt.json"
    if (Test-Path "$art/$k-labels.jsonl") {
        python -B AutoTest/rt_stage_a_summary.py geometry $trace --window 1000 --reference "$art/$k-labels.jsonl" --json "$art/$k-on/coverage.json"
    }
}
```

Use at least 1,000 measured 1920×1080 world frames per map. Check identities across the spatial and coverage windows and inspect the later scripted phases as well. The placement join reports unmatched references, ambiguous draws, outside-camera placement origins and frames with a unique candidate. Default matching tolerance is four world units per axis. A current indexed world box can locate world-baked geometry with an identity transform. Annotation bounds carry their provenance and age. Unknown programmable, pretransformed or unreadable positions remain in the denominator of submitted draws.

For the controlled triangle, `CONTROL_PASS` requires its actual vertices to be submitted and admitted over the independently predicted footprint. A verified absence over required receiver pixels gives `NO_GO`. For the class-wide gate, supply independent same-frame reference, submitted and accepted blocker-ID masks in the runbook format. Require ≥99% eligible opaque/MASK shadow pixels overall, ≥98% per named dynamic class, individual hero/tree/off-camera/alpha-card controls, zero persistent ghosts and first-valid-frame recovery. Without this evidence, `UNDETERMINED` is the correct result. A placed origin outside the camera does not by itself establish a missing shadow pixel. The eventual ≤1 ms additional host CPU p95, ≤4 ms GPU p95 and ≤5 ms paired frame p99 gates apply to the gameplay preset. This stage measures the submission baseline and diagnostic cost.

## 5. Tests and observed failure modes

| Test | Failure exercised |
|---|---|
| Native `warvk-rt-geometry-test` | Temporarily restored the interrupted world-entry bug in the production source. The rebuilt test exited 1 with `world enter did not enable collection`. Restored the source byte-for-byte, rebuilt the host and test, and observed exit 0. Other negative inputs gave different/unknown for a duplicate corner, wrong world pose and destroyed static bytes. The same test checks VB revisions and map reset, actual refusal, offset/negative-base fetch, a triangle inside a batch, ordinal-specific programmable annotation, and WIC byte equality/write accounting. See `mutation.log`. |
| `test_off_path` and `test_receiver_hooks_are_x64_only` | In-memory source mutations removed the batch guard, early observer return, static mirror guard and compile-time MASK guard, forced timer construction and introduced a blocking query flag. The checks rejected all six. Moving a marker outside the x64 guard was rejected for both source files. |
| `test_census_loader` | Traversed a selected nested scene with OPAQUE/MASK/BLEND and mirrored placements. Disabling casting produced zero eligible triangles. Holding the input casting flag on in an isolated negative control failed the oracle with `8 != 0`. See `census-negative.txt`. |
| `test_timing_identity_and_quantiles` | A missing GPU sample counted as missing. Synthetic 1..48 ms yielded 24.5/46/48 ms. Duplicate serials failed identity validation. A changed camera fingerprint failed a same-time fixture comparison. |
| `test_picture_comparison` and `test_paired_pacing` | Changing one alpha byte rejected the image pair. A 99-frame arm failed the 1,000-frame pace requirement. The valid pair returned its known 1 ms p99 difference. |
| `test_label_identity_gate` | Swapped blocker IDs failed coverage, two consecutive ghost IDs tripped persistent-ghost detection, missing controls withheld a pass, and mismatched game-frame identity raised an error. |
| `test_spatial_records_and_map_join` | Truncated delta data failed decode. Overlapping placements yielded ambiguity. A world-baked box matched its actual placement. Terrain and missing coordinates produced no object match. |
| `test_control_geometry` | A complete calibrated triangle passed. Removing it with a visible required footprint yielded `NO_GO` and nonzero missing pixels. An unreadable draw or missing on-screen calibration yielded `UNDETERMINED`. |

Meson ran the two Python targets, the native geometry test and the existing NextGen unit target, **4 passed, 0 failed**. The existing target was rerun without mutation. GPU fixture image equality was also checked on the final executable. No in-game outcome was simulated for acceptance.

## 6. Default-off cost

`GeometryObserver::open` reads `WARVK_RT_GEOMETRY_FILE` at backend initialization and returns before constructing the sink on an unset/empty path. The two validated draw batch paths in `d3d9_backend.cpp` at lines 2623 and 2692 test the cached pointer before entering the observation loop. The upload mirror at line 1822 and caster inspection at line 2772 are similarly gated. The stock `recordDraw` contains no observation loop. Trace vectors, bounded vertex mirrors, bounds cache, process clocks and output streams live on the enabled side.

`NextGenRuntime` samples the environment/config switch in its constructor. It constructs `FilmTimers` only when enabled. The plain `recordOpaque<false>` path compiles out per-batch stamps and hashes. Query pages, query reads, extra clocks and the timed WIC stream require the enabled owner. Native shadow markers test the optional callback. With measurement off, the final fixture produced both PNGs and no timing file. The zero-work claim concerns added measurement operations after the cached flag checks. The source and mutation tests cover those gates. A statistical bound on ordinary-game OFF performance still requires the paired owner runs.

## 7. Implications for stage B

The assessment’s asset counts hold. Two implementation details affect the next experiment. MASK depth is interleaved with color for each batch, so its cost requires individual intervals. A single bracket around the set would hide it. The receiver’s full recording boundary sits inside `d3d9_war3_shadow.cpp`. Its existing map timestamps alone cannot recover that interval. The real reflection fixture also shows why end-to-end timing matters. Its median cascade-map GPU time was 205 ms and its median WIC time was 414 ms on this machine. Neither figure estimates masked-ray traversal cost.

Stage B’s expected review surface is the host’s pre-device initialization in `d3d9_backend.cpp`, host-only `rt/` ownership/dispatch and a tiny compute shader, `meson.build`, and a device test using the existing fixture entry. Inspect `src/dxvk/dxvk_adapter.*`, `dxvk_device_info.*` and `src/vulkan/vulkan_loader.*` for the opt-in per-device create chain. Inspect `dxvk_buffer.*` and `dxvk_memory.*` for actual AS usage, slice alignment and relocation before deciding which need edits. A late cinema-config request misses device creation. Ordinary device selection, fallback, stock-draw state after external compute, command-list retirement and allocator peak remain risks. Stage A provides no ray hit, acceleration-structure size, traversal cost or unsupported-adapter result.

## 8. Decisions before proceeding

The owner’s transport boundary, film budget and three-map choice stand. The next unresolved decision is whether the **recorded world geometry covers the required off-camera shadows**. Use the editor export to locate missing candidates, then adjudicate ambiguous matches, animated poses and receiver coverage with the calibrated control or independent labels. Keep the frozen front while that result is undetermined. A demonstrated missing live blocker would justify a separate decision about upstream geometry. The present evidence supports no change in caster admission or shading.

