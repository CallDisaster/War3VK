**Stage V 的电影时钟原型已冻结，实机验收仍待完成。**
宿主按绝对帧请求姿态，读取游戏已求值的动画时间，并在 PNG 和清单写入后推进。426 秒定位抬手第 5.500 秒，432 秒定位保持动作第 0.500 秒。
17 项 Meson 测试及独立 32→64 位进程测试通过。关时钟的八张夹具图与 U 逐像素一致，GPU 同步验证通过。
宿主投影五个可见标记的最大误差为 0.0512 像素。十张旧实机图显示姿态倾斜比单纯平移更能解释双手的位置；现有证据不足以给出几单位精度的地图补偿。
同一人物主网格作为原生投影物提交时，14 秒、0.35 雾密度下有 416,624 个像素因雾中阴影多暗了至少约四级。真实地图人物的投影记录仍缺。
本次隔离桌面在创建受限令牌时返回 Win32 87，Warcraft 未启动。426/432 秒双负载接缝、真实人物雾影及原生动作条均未验收。

## Delivery

Stage U's report was present before this work started. The ending configurations use the mountain team's Stage E set and fog volumes, the real-scale cloud sea, anchor EV100 12 and adaptation fraction 0.5. All artifact paths below are relative to `AutoTest/artifacts/rt_stage_v/`.

| Artifact | Identity or purpose |
|---|---|
| `host-r3/warvk-d3d9-host-dev.exe` | Final x64 host, 11,321,344 bytes, SHA-256 `f97e1208896f0381004fd0bb67d5d659a6aa155e2f9cbebf3c9e0ed8c2705c85` |
| `module-r3/wvk_film.dll` | Map-owned i686 module, 549,888 bytes, SHA-256 `0bee512eb5c48515b4150899ff55e95c785302a7a3db3999b534dfff693b4728` |
| `maps/nominal-r3/nominal-r3.w3x` | Registered at the authored position, SHA-256 `81b0a226b424ddc34a242776ab908543317d4a57e628f3ca8168647a10f655d4` |
| `maps/comp-r3/`, `maps/upright-r3/`, `maps/missing-r3/` | Independently change placement by (+5,+22), set Footman maximum pitch and roll to zero, or omit actor registration. Each directory contains its map hash, script, PJASS log and archive builder. |

`FINAL.txt` identifies the matching pair. The earlier `host/` and `module/` are the preserved protocol-2 diagnostic. The probe selects the host from the map receipt and checks the map and module hashes. All four final maps passed PJASS and byte readback of the patched archive entries. A private instance containing the final nominal map and its module allowlist was successfully prepared and removed.

## Registration and the mist

Three native squares at the surveyed A/B/C origins went through ordinary vertex buffers, the fixed-function world matrix and the production cinematic camera. Five projections were visible in the two archived top cameras. The final left-handed host's maximum error against independent pinhole projection was **0.0512 px**, including the close top view at 0.5291 War3 units/px. The earlier right-handed camera control also passed. A common shift in this host projection cannot account for the observed displacement. A silhouette centroid does not locate a unit root.

The MDX extracted from the test map matches the mountain team's MDX byte for byte. The original map has no unit-object override or UnitUI table. All three sandbox MPQs give Footman `maxPitch=10`, `maxRoll=10`, `elevRad=20` and `modelScale=1`. At (−2194,1152) the map terrain gives a bilinear height of 266.34 War3 units and footprint slopes of −51.92° along X and +6.21° along Y. These are measurements of map data. The engine's applied attitude requires its sprite matrix.

| Fit to ten archived native pictures | Mean silhouette Dice |
|---|---:|
| Authored placement and pose | 0.118 |
| Translation, scale and yaw | 0.667 |
| Tilt, scale and yaw with a fixed origin | 0.799 |
| Translation, tilt, scale and yaw | 0.822 |

The fits use the two opposite facings, south and west views, and three D2 views at each of two placements. Translation alone with free scale and yaw suggests a Y displacement of −25.7 units. Allowing tilt changes that estimate to −12.2. The old captures did not record the engine pose stamp, and outline segmentation depends on lighting. I have left the host coordinate transform alone. The upright-control map changes only the two real object fields `umxp` and `umxr` on `hfoo` relative to the nominal control. The new receipts give the map origin, sprite position, its raw 3×4 world matrix, submitted world bounds and cascade coverage for the same saved frame. `placement.json` measures the outline at three thresholds against an empty plate. A correction within three War3 units still needs this comparison and a side-view check of both hands. [Archived camera fits](../../AutoTest/artifacts/rt_stage_v/model-registration/attitude.json) · [D2 overlay](../../AutoTest/artifacts/rt_stage_v/placement-d2-mesh.jpg) · [Map facts](../../AutoTest/artifacts/rt_stage_v/map-inputs/facts.json)

The mist fixture submits the decoded 435-triangle main geoset as a posed native dynamic buffer. The raster draw is present in both arms. Only delivery of the unit caster annotation changes. The host accepted the unit, and the same-frame 4096² shadow snapshot agreed with the sun direction. At 14 s the bounds span approximately 312 × 422 texels of cascade 0 at 0.218857 War3 units/texel. At 18 s the corresponding figures are 337 × 454 and 0.203224.

| D2 time | Extra pixels darkened by >4 luma levels, density 0.35 | Density 1.0 |
|---|---:|---:|
| 14 s | 416,624 | 550,662 |
| 18 s | 216,901 | 306,844 |

This comparison subtracts the caster-on/off surface difference at zero fog. At 14 s the hood and arm edges interrupt the light. The later view still has substantial illuminated mist. A correctly admitted native caster has sufficient cascade coverage at these cameras. The archived game pictures alone cannot tell whether the real unit lost its annotation on the front, was refused by host admission, or arrived with different bounds or geometry. The frozen front can suppress a caster for unsupported shader, vertex blending or material state before the host sees it. No admission rule was changed on this evidence. [Fixture mist sheet](../../AutoTest/artifacts/rt_stage_v/final-mist/fixture-mist.jpg) · [Caster-on/off measurements](../../AutoTest/artifacts/rt_stage_v/final-mist/metrics.json)

For the water and terrain strip I added the top-level host configuration key `nativeActorOnly`, default false. It requires hidden UI and the film actor clock. The host draws the cinematic set and native draws bearing the registered actor's handle, and suppresses the native water replacement. A real actor part whose draw has no such annotation can also disappear. The live registration, mist and normal-playback controls expose that failure.

## Film time and publication

The map keeps its authored placement and ordinary animation setup. Import `warvk_modules\wvk_film.dll`, include the helper and its three globals from the generated `war3map.j`, and add `call FilmActorRegister(u)` after the normal animation selection. The per-instance allowlist pins the module hash. The module checks the sandbox identity, the exact 1.27a game binary and the private per-run token. The normal map path continues if loading is unavailable. No product x86 change is needed for the prototype.

Set `capture.actorClock=true`, `capture.fps=24` and an absolute frame-aligned `capture.startTime`. The defaults for `actorWaitTimeoutMs` and `actorWriteTimeoutMs` in `capture` are 45,000 and 5,000. The host issues one outstanding request. The map-thread callback selects a sequence on cue changes and sets the registered sprite's stored time. It leaves the unit time scale alone. The callback reads the evaluated animation interval and timestamp on a subsequent poll. For this model one-millisecond resolution is sufficient. The private 64-entry history permits already-submitted camera frames to arrive behind newer map polls. Missing or overwritten entries cannot authorize a frame.

| Absolute frame | Film time | Sequence | Requested phase | Required evaluated MDX time |
|---:|---:|---|---:|---:|
| 10092 | 420.500 s | 22, raise | 0 ms | 340000 ms |
| 10224 | 426.000 s | 22, raise | 5500 ms | 345500 ms |
| 10356 | 431.500 s | 23, hold | 0 ms | 352000 ms |
| 10368 | 432.000 s | 23, hold | 500 ms | 352500 ms |

Absolute targets use integer `floor(F × 1000 / 24)`. Sequence 0 loops for the opening stand, sequence 22 spans 264 frame intervals, and sequence 23 loops every 96 frames. The director requires the original game-camera frame, the host Present identity, an earlier application of the target, a same-frame actor draw, the map epoch, and the expected interval and timestamp. Warm-up, stale or repeated observations leave the target outstanding. It publishes the PNG and atomically replaces the manifest before acknowledging the sample. A write deadline, missing actor or lost peer ends the capture incomplete. The manifest is the authority after a hard process stop. The outer probe reports any unjournaled frame files it finds.

The publication deadline starts at a successful match and includes GPU readback and WIC encoding. It measures whether that frame can be published in time, without attributing an overrun to PNG compression alone.

## Checks performed and open

- Both Ninja builds reported `no work to do`. All 17 Meson tests passed. A separate i686 test executable ran the module's typed clip reader against a controlled animation record and communicated with the x64 production director. The director saved a real WIC PNG. It refused a wrong sequence with the right phase, a one-millisecond mismatch, repeated or stale frames and a ring slot overwritten 64 frames later. The cross-process test's final hold timestamp was 352500 ms.
- The publication tests exercised a missing actor, delayed publication, peer loss and termination of the owned test director after one commit. The manifests stayed incomplete. The forced termination preserved one committed frame. These tests ran without Warcraft.
- The frozen U and final V host independently rendered all eight clock-off fixture views at 1902×963, passes A/M on 1900, 2700, 3053 and 3480. Each comparison found zero differing pixels. Vulkan synchronization validation loaded for the native-caster fixture and returned no VUID or synchronization hazard. [Parity](../../AutoTest/artifacts/rt_stage_v/final-off/parity.json) · [Validation](../../AutoTest/artifacts/rt_stage_v/final-validation/validation.json)
- The 24-frame D2 reference samples the authored MDX across all eleven seconds. It uses a dark, untextured main geoset in the Stage E set. The arms spread and rise into the hold. The picture-based phase check measures upper silhouette width and tries the authored, 2.5× and 10× time progressions. The held and accelerated controls are rejected. [D2 reference sheet](../../AutoTest/artifacts/rt_stage_v/final-reference/d2-reference.jpg) · [World-space hand positions](../../AutoTest/artifacts/rt_stage_v/final-reference/hands.json)
- The isolated desktop CPU preflight failed with `CreateRestrictedToken failed: Win32=87; no privilege/fallback change allowed`. This happened before either desktop probe child or Warcraft could start. No native film seam, D2 phase strip, game-produced mist sheet, live clock-off comparison or game-process failure case was obtained here. Real registered-handle delivery, sprite seeking and mesh evaluation under actual game scheduling remain open. [Desktop receipt](../../AutoTest/artifacts/rt_stage_v/runs/desktop-cpu/probe.json) · [Final private-instance preparation](../../AutoTest/artifacts/rt_stage_v/runs/final-r3-prepared/probe.json)

## Reproduction

Run these PowerShell commands from the DXVK repository root. The build and GPU wrappers acquire the shared leases, check `PAUSE_HEAVY` and release the leases on exit. The probes use fresh output names. Reuse the supplied frozen host and four maps for the check.

**1. Build, verify identity, and run the CPU tests.**

```powershell
$v = 'AutoTest/artifacts/rt_stage_v'
python -B AutoTest/rt_stage_v_build.py build
Get-Content "$v/build.log"
Get-FileHash build64_render_host_rt_20261123_a/tools/render_host/dxvk_core/warvk-d3d9-host-dev.exe
Get-FileHash "$v/host-r3/warvk-d3d9-host-dev.exe","$v/module-r3/wvk_film.dll"
python -B AutoTest/rt_stage_v_build.py tests
python -B AutoTest/rt_stage_v_shots.py suite
python -B AutoTest/rt_stage_v_map_facts.py
```

Both Ninja invocations should report no work. The two host hashes should match `FINAL.txt`. For independent re-packaging, `python -B AutoTest/rt_stage_v_map.py review-upright --upright` writes a new map under `maps/review-upright/`. The generator also accepts `--compensated` and `--missing`. Each map build uses a fresh name and verifies the embedded script and module.

**2. Run the fixture controls and inspect the pictures.**

```powershell
python -B AutoTest/rt_stage_v_controls.py parity cvv-off
python -B AutoTest/rt_stage_v_registration.py cvv-markers
python -B AutoTest/rt_stage_v_mist.py cvv-mist
python -B AutoTest/rt_stage_v_controls.py validation cvv-validation
python -B AutoTest/rt_stage_v_reference.py cvv-reference
python -B AutoTest/test_rt_stage_v_phase.py cvv-reference
```

Expect eight zero-difference entries, five visible markers, the 2×3 mist sheet and a 24-frame reference strip. Validation returns 2 if this shell cannot load the layer. To repeat the ten-picture attitude comparison using the saved empty backgrounds, run `python -B AutoTest/rt_stage_v_attitude.py`.

**3. In the authorized isolated game environment, measure registration first.**

```powershell
python -B AutoTest/rt_stage_v_probe.py --desktop-only --name cvv-desktop --shot registration
python -B AutoTest/rt_stage_v_probe.py --sandbox-film --name cvv-registration --map nominal-r3 --shot registration --geometry
python -B AutoTest/rt_stage_v_probe.py --sandbox-film --name cvv-registration-comp --map comp-r3 --shot registration --geometry
python -B AutoTest/rt_stage_v_probe.py --sandbox-film --name cvv-registration-upright --map upright-r3 --shot registration --geometry
foreach ($r in 'cvv-registration','cvv-registration-comp','cvv-registration-upright') {
  python -B AutoTest/rt_stage_v_join.py $r
  python -B AutoTest/rt_stage_v_placement.py $r
}
```

The desktop-only command launches only the two existing desktop probes. A successful isolated game run yields `runs/<name>/probe.json`, `capture/capture_manifest.json`, actual PNGs and the requested traces. For an extent other than 1902×963, render the empty plate at the dimensions in the manifest with `rt_stage_v_controls.py registration-plate cvv-plate --extent WIDTH HEIGHT`, then pass `--plate cvv-plate` to the placement tool. Compare `spriteMinusMap`, the raw sprite matrix, fitted apparent displacement and the accepted world bounds across all three maps. On an incomplete capture, the join also accepts the last observed actor. Its rows without a source serial are diagnostic and cannot establish a specific cascade match.

**4. Run the live seam, phase, fog, off controls and failures.**

```powershell
python -B AutoTest/rt_stage_v_review.py run cvv --sandbox-film
python -B AutoTest/rt_stage_v_review.py review cvv
python -B AutoTest/rt_stage_v_join.py cvv-mist-14s-35
python -B AutoTest/rt_stage_v_join.py cvv-mist-18s-100
```

The suite recognizes the registration runs from step 3. For each cloud workload it captures an uninterrupted 280-frame take from F10091 through F10370 and compares three fresh frames at each seam. The main metric is upper-silhouette intersection over union, with a gate of 0.995. The report also gives changed mask pixels and full-image equality. The phase comparison samples 24 positions in the 11-second interval, under the moving D2 camera. It checks the stamp and the picture's motion independently. For the normal-playback controls it uses the same map on U and V. The three deliberate failure runs must have incomplete receipts. A load that cannot finish before its watchdog also remains incomplete. Long successful runs retain every PNG's hash and the individual frames used for the checks.

Successful live output is `cvv-review/seams.jpg`, `seams.json`, `d2-raise.jpg`, `phase.json`, `native-mist.jpg` and `off-control.jpg`. These are the native acceptance pictures. They have not been produced in this session.

## Files and machine state

| Files | Responsibility |
|---|---|
| `tools/render_host/dxvk_core/nextgen/film_actor_clock.h`, `film_actor_capture.h` | Private cross-bitness map channel, integer timeline, exact frame history, matching and commit. |
| `nextgen/cinematic_director.{h,cpp}`, `nextgen_config.{h,cpp}`, `nextgen_runtime.cpp`, `cinematic_config.schema.json` beneath the same host directory | Capture configuration and schema, frame lifetime, WIC publication, manifest and diagnostics. |
| `d3d9_backend.{h,cpp}`, `d3d9_host_main.cpp`, `shadow_before_ui.cpp` | Original-frame, per-draw identity, actor-only native replay and water, opt-in caster and cascade evidence. |
| `rt/scene_fixture.cpp`, `meson.build` | Native marker and shadow fixture entrypoints, CPU targets. |
| `AutoTest/film_clock/{actor.j,actor_module.cpp,peer_test.cpp,read_map_inputs.ps1}` | Author helper, map module, i686 peer and read-only input extraction. |
| `AutoTest/rt_stage_v_{build,map,map_facts,probe,shots,review,join,placement}.py` | Build, map tools, private sandbox, capture jobs, native acceptance and registration checks. |
| `AutoTest/rt_stage_v_{controls,registration,model,fit,attitude,mist,reference}.py` | Independent GPU controls, model and image measurements, reference pictures. |
| `AutoTest/test_rt_stage_v.cpp`, `test_rt_stage_v_capture.{cpp,py}`, `test_rt_stage_v_phase.py` | Sample arithmetic and history, WIC and process failure cases, cross-bitness readback, motion discrimination. |

No changes under `src/`, to the frozen front or wire, to a shader, or to a pre-existing AutoTest file. The film, original maps, mountain and earlier frozen hosts remained read-only. The probe has a dedicated sandbox entry point and does not invoke the standard runner's player-install identity checks. Automatic approval review rejected cleanup of the first partial private instance, including a second request narrowed to its verified files. Its 17,069,280 bytes remain in the owned build tree at `film-sandbox/_AutoTestInstances/check-instance-886ae9e7`. Later private preparations cleaned their own instances.

The Stage V artifact directory occupied **126,036,520 bytes** at handoff. The source inventory lists whole-file line counts and SHA-256 for all 37 implementation and test files. The visual record identifies the reviewed sheets and their hashes. [Source inventory](../../AutoTest/artifacts/rt_stage_v/sources.json) · [Visual review](../../AutoTest/artifacts/rt_stage_v/visual-review.json)
