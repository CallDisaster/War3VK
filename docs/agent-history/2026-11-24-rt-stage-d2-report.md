山顶在太阳仍低于水平线时已经受光。第 2700 帧太阳中心为 −1.09°，参考点的有效可见日面为 99.996%，草叶恢复红色逆光，水平不透光地面的对照仍为零。
第 2554 帧，实际影片云层测得的日面透过比例为 32.990%，新光照算得 32.971%。第 3052 至 3053 帧跨过零度时没有光照跳变。
[四帧对照图，左 D 右 D2](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_d2/pictures/owner-preview.jpg) · [159 帧逐帧数据](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_d2/rise/sun.csv)
云画面复现问题找到了一个确定的同步错误。修复前 720 次比较有 33 次不同，修复后 r05 两次启动的 48 帧逐像素一致，同步验证零报错。修复后全部五组各三轮的验收仍待完成。
已冻结可执行文件。构建无工作，九项 Meson 测试全过。未启动游戏。

## Frozen host

[warvk-d3d9-host-dev.exe](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_d2/host/warvk-d3d9-host-dev.exe) is 9,531,392 bytes. Its SHA-256 and the build output’s SHA-256 both equal `81af4c86d2a2201904790714f477e4c6393840cbeec08c0cc674abe129826947`. The D2 artifacts occupy about 243 MiB.

## The light and the picture

I used a **32×32 cloud probe**. The existing film cloud compute shader already writes the surviving beam in alpha. The probe runs that binary with its own uniforms, clear depth, fixed sampling phase and a view centred on the sun. The film keeps its cloud look. With clouds disabled, the direct shader uses the planet limb and the atmosphere alone.

Set `sun.lightReferenceWorld` to `[-3380, 1520, 1980]` in all three passes to reproduce these pictures. This is the summit eye at the chorus entrance, held fixed as the film camera moves. The default is the first authored placement origin, or the world origin for an empty scene. Each receiver clips the disc against the planet at **its own altitude**. Each surviving sample gets the optical LUT value for its direction and that altitude, the cloud transmission from the fixed reference, and visibility against the set. Changing `sun.shadowElevationDeg` left the direct result identical.

The capture’s `rt_film_timing.jsonl` now records `sun_disc_visible_fraction`, the fraction of the full disc transmitted by the limb and cloud sea, and `sun_reference_radiance_rgb`, the mean incoming linear RGB over the full disc after atmospheric attenuation. The reference excludes local triangle shadows. Use these fields for the music cue. The film switch remains `rayTracedDirect: true` or `WARVK_RT_DIRECT=1`. For live timing use `stageATimers: true` or `WARVK_RT_FILM_TIMERS=1`.

| Film frame | Effective disc fraction | Mean direct-sun luminance on owned pixels | Reference radiance, linear RGB |
|---:|---:|---:|---|
| 2530 | 0.198663 | 0.000514032 | 0.050734, 0.000796, 0.00000012 |
| 2553 | 0.323698 | 0.001089292 | 0.102297, 0.001880, 0.00000065 |
| 2554 | 0.329711 | 0.000045412 | 0.104903, 0.001938, 0.00000066 |
| 2580 | 0.518326 | 0.000095219 | 0.210815, 0.004752, 0.00000275 |
| 2620 | 0.792757 | 0.000208084 | 0.451588, 0.012668, 0.00000990 |
| 2700 | 0.999956 | 0.000565538 | 1.128030, 0.051296, 0.00012444 |
| 2900 | 1.000000 | 0.001349514 | 2.340509, 0.200407, 0.00180348 |
| 3052 | 1.000000 | 0.001704707 | 3.14598, 0.35659, 0.00619 |
| 3053 | 1.000000 | 0.001691420 | 3.15171, 0.35764, 0.00623 |

**There is a cut at 2554.** The take changes camera and scene, so the mean over the pixels in the picture drops. Holding the summit scene and camera fixed, the same lighting timeline gives 0.000042945, 0.000044180, 0.000045412, 0.000046974 and 0.000048437 at frames 2552–2556. The stock cloud sea already transmits some red light at 2530. At 2554 the projected full-resolution cloud image gave 0.329903, dense integration of the probe gave 0.329753, and the 32-sample production shader gave 0.329711. The mean absolute per-direction difference in cloud transmission was 0.0378. Through 3040–3066 the largest adjacent change in surface direct luminance was 0.00002919, at 3045. [Dense reference, 115,816 directions](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_d2/disc01/reference.json) · [Fixed-camera measurements](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_d2/cut01/direct.jsonl) · [All 159 frames as images](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_d2/rise/frames)

I inspected the four composed comparisons and the full-resolution grass detail. At 2700 the brightest red gains follow stems and blades against the sky. The level ridge stays dark. The main and reflected passes reported identical reference fraction and RGB at each of the four instants. A separate launch reproduced the 2700 main image pixel for pixel. The sheet is 567,300 bytes. [Owner preview](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_d2/pictures/owner-preview.jpg) · [2700 grass detail](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_d2/pictures/2700-grass.png)

Fire and sun now share thin-material transmission. At −1° a sea-level receiver got zero sun. At 3.58 km the backlit thin receiver got 0.00146965 and the opaque level receiver got zero. A fire behind the same surface produced 0.00918209 with transmission and zero without it. The existing offset selects the triangle-normal side facing each emitter sample, including for a sun below the horizontal. The asset default is now `rtSurface=true`. Renaming the test mesh to `tarn_mask.gltf` preserved all 59,328 owned pixels. The three film manifests explicitly exclude their matte. [GPU controls](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_d2/physics/controls.json)

## Cloud repeatability

**The stock snapshot had a missing Vulkan memory dependency.** On r05, synchronization validation reported ten read-after-write diagnostics. The colour snapshot read a preceding colour-attachment write. The D32 snapshot read a preceding layout transition. Both needed transfer-read visibility at the copy stage. DXVK records this image copy on `ExecBuffer`. Its external-rendering handoff ends rendering and clears its access tracker, and another BeforeUi pass can write the attachment outside the cinema context. The previous dependency was enabled for the scene experiment and mixed-native fixture. Ordinary film snapshots also need it. [Failing validation log](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_d2/late05/r05_t2_A_03216-0-a/warvk-d3d9-host-dev_warvk-d3d9-host.log)

The common `CinemaGpu::snapshot` now publishes preceding writes and layout transitions to COPY before recording the copy. This covers depth, sky, clouds and grade, in the fixture and live host. It uses a GPU memory dependency with no queue wait or retry. All observed shader changes are in the RT variant. Thirteen stock generated shader headers, including the cloud march and composite, match f16 byte for byte. There were no edits under `src/`, to the wire, or to the film. [Snapshot implementation](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/tools/render_host/dxvk_core/nextgen/cinema_gpu.cpp) · [Stock binary comparison](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_d2/stock-shaders.json)

| Five supplied configs | Differing captures in each of three pre-fix pairs | Corrected executable |
|---|---|---|
| r04 | 0, 0, 0 | Full sweep pending |
| r05 | 1, 2, 0 | 0/48 different in one validated pair |
| r06 | 0, 0, 0 | Full sweep pending |
| r07 | 0, 0, 25 | Full sweep pending |
| r08 | 1, 3, 1 | Full sweep pending |

Six fully instrumented r08 launches agreed on every captured frame from the sky LUTs, noise and D32 through cloud light, distance, composite and grade input. The snapshot matched the current frame’s rendered sky in all 288 records. Tracing after the final colour copy also gave identical pairs on r04 and r08. Consequently those traces did not catch the first divergent intermediate. A forced zero cloud-jitter phase changed over 484,000 pixels at r08 capture 41, compared with 657 between the historical variants. [Intermediate hashes, variants and comparison receipts](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_d2/repeatability.json)

For r05 captures **42, 44 and 47**, the synchronized executable produced decoded RGBA hashes beginning `f0f26122`, `9e30ba03` and `9da3c3a4` in both launches. Those are the variants supported by the corrected dependency. For r08 captures 41 and 45 the traced current-frame path produced `ffda415e` and `b8ed6c63`. I could not independently assign correctness to every old variant. The missing dependency is demonstrated and repaired. Validation also changes timing. The fix’s sufficiency for whole-film repeatability remains open until all fifteen corrected pairs pass without instrumentation.

## Validation and evidence limits

The final rebuild reported `no work to do`, all nine Meson targets passed, and the independent asset census agreed. Eight D2 material/altitude controls and the actual-camera disc check ran with synchronization validation. On the **frozen binary**, both complete r05 runs and reflected 2700 loaded the layer with zero VUID and zero synchronization hazards. Main 2700 with lighting off matched the archived C and D fixture pixels. Reflected 2700 with lighting on matched the preview pixels. The full series and preview were rendered before the final snapshot dependency change. The offline review rejected seven broken physical/material controls and three injected single-frame jumps. [Nine tests](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_d2/tests-final.txt) · [Census](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_d2/census.json) · [Ten rejected mutations](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_d2/review.json)

The fixture runs used approximately 40.2 minutes of leased process time, including loading and PNG encoding. I did not rerun the full five-config sweep on the corrected host, the complete legacy device/scene/control suites, all eight short off views, or Warcraft. The prior Stage D horizontal-disc control now explicitly places its oracle at sea level. The commands below include those checks.

## Reproduction

Run from the repository root in PowerShell. Use a fresh `$p` for each repetition. Each GPU wrapper takes its own game lease and checks `PAUSE_HEAVY`. A validation command returning 2 means the layer could not load in that shell. A pixel mismatch or synchronization diagnostic fails the check.

```powershell
$b = 'build64_render_host_rt_20261123_a'
$bin = "$b/tools/render_host/dxvk_core"
$art = 'AutoTest/artifacts/rt_stage_d2'
$exe = "$art/host/warvk-d3d9-host-dev.exe"
$f16 = 'build64_render_host_f16_20261119_a/tools/render_host/dxvk_core/warvk-d3d9-host-dev.exe'
$d = 'AutoTest/rt_stage_d2.py'
$lock = 'D:\tmp\AppData\Administrator\Local\Temp\claude\a66d1abe2490ff62\0261171f-6707-49c0-8309-6ba7b932d19e\scratchpad\locks\lock.py'
$p = 'owner-d2-01'

# Rebuild and compare the build output with the frozen copy.
python -B $d --lock $lock build
Get-Content "$art/build.log" -Tail 2
Get-FileHash "$bin/warvk-d3d9-host-dev.exe",$exe

# Earlier tests and the D2 physics and optical checks.
$tests = 'warvk-nextgen-unit-test','warvk-rt-geometry-test','warvk-rt-stage-a-analysis','warvk-rt-census-test','warvk-rt-scene-contract','warvk-rt-stage-b-contract','warvk-rt-material-test','warvk-rt-stage-c-contract','warvk-rt-light-test'
meson test -C $b --no-rebuild --print-errorlogs @tests
python -B AutoTest/rt_stage_a_assets.py --decoded "$bin/warvk-rt-asset-census.exe" --json "$art/$p-assets.json"
python -B $d --lock $lock matrix "$p-device"
python -B $d --lock $lock stage-c "$p-scenes" --validation
python -B $d --lock $lock stage-d-controls "$p-old-controls"
python -B $d --lock $lock controls "$p-physics" --validation
python -B $d --lock $lock disc-check "$p-disc" --validation

# Off, first in the fixture and then in the owner-operated live film.
python -B $d --lock $lock parity "$p-parity"
$cfg = 'AutoTest/artifacts/rt_stage_a/cv1-short/f2700-t2-M/config_000.json'
python -B $d --lock $lock live "$p-f16" --host $f16 --config $cfg --off
python -B $d --lock $lock live "$p-off" --host $exe --config $cfg --off
python -B AutoTest/rt_stage_a_summary.py pictures "$art/$p-f16/capture" "$art/$p-off/capture"

# The track, fixed-camera cut, four before/afters and the repeat of 2700.
python -B $d --lock $lock series "$p-rise"
python -B $d --lock $lock cut-control "$p-cut"
Import-Csv "$art/$p-rise/sun.csv" | Format-Table
Invoke-Item "$art/$p-rise/frames"
python -B $d --lock $lock preview "$p-pictures"
Invoke-Item "$art/$p-pictures/owner-preview.jpg"
python -B AutoTest/rt_stage_d2_review.py --series "$p-rise" --cut "$p-cut" --disc "$p-disc" --controls "$p-physics" --pictures "$p-pictures"

# Lit live 2700 with the same authored reference as the preview.
python -B $d --lock $lock live "$p-on" --host $exe --config "$art/$p-pictures/2700-D2-M/config.json"

# Five configs, three pairs apiece, 48 decoded PNG comparisons per pair.
python -B $d --lock $lock sweep "$p-sweep" --host $exe
Get-Content "$art/$p-sweep/pairs.jsonl"
```

The full sweep’s acceptance condition is **15 empty `different` arrays and exit 0**. It preserves both hash lists and discrepant PNGs. For a failing config, run `python -B $d --lock $lock sweep "$p-trace" --configs r05_t2_A_03216 --repeats 1 --trace` to compare all intermediates, or replace `--trace` with `--late 36 --validation` to start readback after the final copy from host frame 36.

For Stage E I would use the same authored reference, coordinate convention and stock cloud integrator for the sky panorama. The disc test supplies a measured check on its angular alignment and transmission. E will also need the incoming **radiance** of the sky and clouds at that reference altitude. I would keep the dense reference separate from the production estimator and retain the five-config sweep as a prerequisite for interpreting small film-wide lighting differences.
