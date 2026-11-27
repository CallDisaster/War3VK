# Stage A measurements on the shared host

Run these PowerShell commands from the DXVK repository root. Use a fresh run name whenever a command creates an output directory. The film job, player installation and other build trees have separate owners.

```powershell
$art = Join-Path $PWD 'AutoTest/artifacts/rt_stage_a'
$build = Join-Path $PWD 'build64_render_host_rt_20261123_a'
$bin = Join-Path $build 'tools/render_host/dxvk_core'
$hostExe = Join-Path $bin 'warvk-d3d9-host-dev.exe'
$f16 = Join-Path $PWD 'build64_render_host_f16_20261119_a/tools/render_host/dxvk_core/warvk-d3d9-host-dev.exe'
$lock = 'D:\tmp\AppData\Administrator\Local\Temp\claude\a66d1abe2490ff62\0261171f-6707-49c0-8309-6ba7b932d19e\scratchpad\locks\lock.py'
python -B AutoTest/rt_stage_a_build.py --lock $lock
Get-Content "$art/build.log" -Tail 4
meson test -C $build --no-rebuild --print-errorlogs warvk-rt-stage-a-analysis warvk-rt-census-test warvk-rt-geometry-test
python -B AutoTest/rt_stage_a_assets.py --decoded "$bin/warvk-rt-asset-census.exe" --json "$art/checked-assets.json"
```

The build helper acquires and releases the build lock. Both Ninja invocations use -j2 and BelowNormal priority. The final dry run should have no work. The three named tests use CPU, including Windows WIC. The asset command compares every header-derived value with the decoded production scene and prints day, night and reflection columns. The standalone decoded census accepts arbitrary production manifests in argument order and writes JSON to stdout and a table to stderr.

## Film and no-game fixture

```powershell
python -B AutoTest/rt_stage_a_runs.py prepare --name review-inputs --center 1900 2700 3053 3480 5800 --frames 48 --warmup 8
$jobs = Get-Content "$art/review-inputs/jobs.json" -Raw | ConvertFrom-Json
foreach ($j in $jobs) {
    $id = ("f{0}t{1}{2}" -f $j.center,$j.take,$j.view).ToLowerInvariant()
    python -B AutoTest/rt_stage_a_runs.py film --name $id --config $j.config --lock $lock
    if ($LASTEXITCODE) { throw "Film probe failed for $id" }
    python -B AutoTest/rt_stage_a_summary.py timing "$art/$id/capture" --json "$art/$id/timing.json"
    if ($LASTEXITCODE) { throw "Incomplete timing for $id" }
}
```

The script calls the film's own timeline and chunk writers with draft cloud quality and places all generated inputs under the named directory. These five windows are [1876,1923], [2676,2723], [3029,3076], [3456,3503] and [5776,5823] inclusive, at 24 fps. Both matte M and reflected B views are present at each center. Keep a matched quality setting for any comparison. For another production look, use its actual generated config and unchanged timeline. In gl.py's generated config set the top-level boolean **stageATimers** to true, or add **--env WARVK_RT_FILM_TIMERS=1** to the probe invocation. An explicit 0 disables timing even with the key set. Both values are sampled when the host opens cinema. Select the new host through the probe's **--host**. Supply **--env WARVK_CINEMATIC_CAPTURE_DIR=ABSOLUTE_DIRECTORY**. The new file is rt_film_timing.jsonl in that directory, alongside the production PNGs and capture_manifest.json.

Expect 48 unique manifest-matched rows, real camera draws, zero declined draws and zero missing GPU samples on a supported queue. CPU-only operations have a null GPU duration. A skipped pass has zero calls. Each camera MASK batch interleaves a depth draw with its color draw. The table sums those intervals. The inclusive set time also covers pose, sorting, state preparation and upload. The map timer covers the native directional-map block and its reuse checks. The receiver timer covers the native motion/visibility/history-barrier/final-receiver recording block. Sky includes LUT work and composition. PNG encode is WIC wall time including setup/finalization less the time in its file stream's Write, Seek, SetSize and Commit. Stream time measures synchronous calls into the OS, including file caching. The rename and manifest publication have a separate row. Frame CPU includes the wait and PNG. Frame GPU and individual passes overlap, as do the inclusive set and PNG totals. Compare successive view intervals to the 2 s/view envelope, preserving cold starts separately.

```powershell
# A quick GPU run on the actual two central timeline frames.
python -B AutoTest/rt_stage_a_runs.py prepare --name review-short --center 2700 --frames 2 --warmup 1
$j = (Get-Content "$art/review-short/jobs.json" -Raw | ConvertFrom-Json)[0]
python -B AutoTest/rt_stage_a_runs.py fixture --config $j.config --name check-fixture --lock $lock
python -B AutoTest/rt_stage_a_runs.py fixture --config $j.config --name check-fixture-off --off --lock $lock
python -B AutoTest/rt_stage_a_summary.py pictures "$art/check-fixture/capture" "$art/check-fixture-off/capture"
python -B AutoTest/rt_stage_a_summary.py timing "$art/check-fixture/capture" --json "$art/check-fixture/timing.json"
# Compare against a film run of the SAME short config and warmup.
python -B AutoTest/rt_stage_a_runs.py film --config $j.config --name check-film --lock $lock
python -B AutoTest/rt_stage_a_summary.py compare "$art/check-fixture/capture" "$art/check-film/capture"
```

The fixture calls the host backend in the current process, with no peer or Warcraft window. It loads the production scene, runs the production director, raster and BeforeUi passes, then uses the production readback and WIC. It supplies an empty native scene and a seed projection. Its default is right-handed forward depth. For an independently known left-handed game seed pass **--hand lh**. A camera hash mismatch invalidates the comparison. A match requires the submitted draw counts, triangle counts, ordered posed-instance bytes, camera and accepted caster counts to agree for each film time. The native terrain, water and native lighting environment require an actual film run. The fixture's private memory/peak working set and allocator report is capture/fixture.jsonl. Reported device memory is sampled, and the driver's heap usage includes allocator and driver effects. Compare like-for-like OFF and ON, and investigate **additional** peak above 2 GiB.

```powershell
# Native effects/shadow OFF parity. This runner acquires the game lock itself.
foreach ($r in 1..8) {
    $order = @()
    if (($r % 2) -eq 0) { $order += '--candidate-first' }
    python -B AutoTest/run_nextgen_off_parity.py --release-host $f16 --host $hostExe --output "$art/parity-$r" @order
    if ($LASTEXITCODE) { throw "Parity round $r failed" }
}
# Cinema-enabled but measurement-disabled comparison on an identical timeline.
python -B AutoTest/rt_stage_a_runs.py film --off --host $f16 --config $j.config --name film-stock-off --lock $lock
python -B AutoTest/rt_stage_a_runs.py film --off --config $j.config --name film-new-off --lock $lock
python -B AutoTest/rt_stage_a_summary.py pictures "$art/film-stock-off/capture" "$art/film-new-off/capture"
```

Native OFF parity checks complete BGRA dumps. The film comparison checks decoded RGBA at matching times. Hold shader revisions constant across arms. Existing parity reports pixel equality without a per-frame timing distribution. Use the game's own histogram in the next section for paired timing. For performance conclusions alternate at least eight pairs, keep concurrent GPU work and camera scripts comparable, and apply the assessment's 1% median / 2% p99 OFF tolerances.

## Three-map world census

The ordinary stock maps can produce the submission census immediately. The controlled off-screen test requires a scripted map copy with an independently located blocker and an unobstructed receiver. Commands below assume the three copies are saved at the displayed paths. Keep the originals and use distinct sandbox instances. Each probe has 190 seconds of play including load and a 220-second watchdog. Preserve the probe receipt, geometry trace and summary after each launch.

```powershell
python -B AutoTest/rt_stage_a_blocker.py prepare "$art/review-control"
$copies = 'E:\Work\War3_AutoTestSandbox\Maps'
$maps = [ordered]@{ losttemple='rt-losttemple.w3m'; echoisles='rt-echoisles.w3x'; shengyusi='rt-shengyusi.w3x' }
foreach ($k in $maps.Keys) {
    $map = Join-Path $copies $maps[$k]
    python -B AutoTest/rt_stage_a_runs.py game --kind $k --map $map --name "$k-off" --baseline --lock $lock
    python -B AutoTest/rt_stage_a_runs.py game --kind $k --map $map --name "$k-on" --blocker "$art/review-control/blocker.json" --lock $lock
    python -B AutoTest/rt_stage_a_summary.py geometry "$art/$k-on/geometry.jsonl" --window 1000 --json "$art/$k-on/summary.json"
    python -B AutoTest/rt_stage_a_blocker.py measure "$art/$k-on/geometry.jsonl" "$art/review-control/blocker.json"
    python -B AutoTest/rt_stage_a_summary.py pace "$art/$k-off/probe/receipt.json" "$art/$k-on/probe/receipt.json"
}
```

Omit --map and --blocker to collect stock-map counts. The wrapper gives the unchanged probe the absolute fresh output name via **--env WARVK_RT_GEOMETRY_FILE=...**. The geometry observer mirrors bounded static vertex data for spatial bounds. The optional WARVK_RT_BLOCKER file also enables the draw-time triangle witness. WARVK_RT_SUBJECTS can point to a JSON array of up to 32 objects such as [{"x":0,"y":0,"radius":12,"rawcode":0}]. Each subject emits fixed-function origin matches, tagged matches, accepted records and accepted triangles. A nonzero rawcode matches only annotated records and may identify several instances of a unit type. A position match alone cannot prove topology or a pose.

**Map-copy setup.** Import rt_blocker.mdx, place it with unit scale, yaw 0 and model origin (0,0,0), and keep its asymmetric triangle opaque and rigid. Use a flat, unobstructed, visible receiver at z=0 over x=850..1550, y=-100..100. Match the authored sun direction in blocker.json. Disable celestial motion and supply incoming light direction (+0.994521895,0,-0.104528463), in the WarVK sun-direction convention. For another flat site, generate the control with --origin X Y Z and translate every camera/receiver coordinate by the same offset. Use full-map visibility for this controlled area or label fog separately. Native units can be exercised elsewhere in the same launch.

| Seconds since map ready | Camera eye | Look target | Scripted event |
|---|---|---|---|
| 0–12 | (-400,-650,580) | (0,0,70) | Hold for an on-screen positive control. |
| 12–20 | Interpolate to (1200,-600,520) | Interpolate to (1200,0,0) | Move the blocker out of view while retaining its footprint. |
| 20–35 | (1200,-600,520) | (1200,0,0) | Hold. Logged matrices must put the whole card outside and show a nonempty footprint. |
| 35–50 | Return to the first camera | (0,0,70) | Verify reappearance. |
| 50–80 | (0,-850,620) to (700,-850,620) | (0,0,0) to (700,0,0) | Walk a unique hero across a tree and alpha card in the separately marked test area. |
| 80–105 | Orbit that test area by 90 degrees | Keep the hero at the center | Include a dying unit, animated building and attachment. |
| 105–130 | Hold, then return to the original position | Return to the original target | Pause, resume, and retain the first complete frame after a known omission. |

Use a vertical FOV around 45 degrees, continuing to hold/repeat the scene until the launch ends. Record the actual camera, sun, game frame, scene and device epochs. The control projects the authored triangle along the measured sun direction onto the declared plane, clips it to the receiver and actual frustum, and counts covered pixel centers. The host independently matches world-space vertices in the submitted draws and actual admitted records, including a triangle inside a larger batch. A valid positive control, calibrated light and off-screen receiver coverage are required. A proven absent triangle over nonzero receiver area is NO_GO for the control. Unknown geometry or an unverified positive control withholds the result. This experiment certifies one opaque shadow footprint. The map designer must check terrain height, occlusion and settings wherever the reference assumes a flat visible receiver.

**Map parser reference.** For each map export a JSON array of objects with id, model and position, for example [{"id":"tree-41","model":"oak.mdx","position":[384,-128,32],"rawcode":"LTlt"}]. The rawcode field is optional. Export Warcraft world X, Y and Z in map units (Z up), including terrain/object height. Each trace writes a sibling geometry.locations.bin. The little-endian WVKLOC01 format stores one row per submitted world draw in submission order and carries the measured caster outcome at that same batch index. Its decoder validates per-frame draw counts and map/device/scene identities against the JSONL. To inspect the first 1,000 complete frames and export an individually inspectable frame:

```powershell
python -B AutoTest/rt_stage_a_locations.py "$art/losttemple-on/geometry.jsonl" --placed "$art/losttemple-placed.json" --frames 1000 --json "$art/losttemple-on/placements.json"
python -B AutoTest/rt_stage_a_locations.py "$art/losttemple-on/geometry.jsonl" --placed "$art/losttemple-placed.json" --first 120 --frames 1 --rows "$art/losttemple-on/frame120-draws.jsonl" --json "$art/losttemple-on/frame120.json"
```

Each expanded row has world origin and source, low/high world XYZ bounds and source, null reasons, triangle/material class, annotation rawcode/handle/part and admission. A fixed-function indexed bound reads the declared POSITION float3 using the actual uint16 index stream, signed base and current VB revision, then transforms the local box. A translated FF origin or annotated world origin supports position matching. A world-baked mesh can have the identity transform and a box far from (0,0,0). The matcher uses the drawn box in that case. Annotation spheres retain source and age and are exported separately. Unannotated programmable or pretransformed positions can have no recoverable world coordinate. Their ordinals are retained with a reason. Position/model matching returns candidates, ambiguity, and placed references without a candidate. The default tolerance is four world units on each axis. The rawcode narrows candidates when both sides have one. The map supplies the model path. The frozen front supplies no model path for a generic draw. The report also counts camera-external placement origins and how often a unique submitted candidate exists while the origin is outside. Placement origin visibility does not determine the size of a shadow. Animated or spawned objects require runtime reference poses for that measurement.

**Receiver-pixel reference.** The independent blocker control measures required pixels on its authored plane. Other native class shadow coverage remains UNDETERMINED from placements alone. The optional --reference labels.jsonl accepts one record per selected world frame with map, device, frame, game_frame, reference, submitted, accepted, labels and optionally first_valid_after_fault. The three image fields are relative paths to equal-size, single-channel integer PNGs. Zero means no blocker. 65535 in the reference excludes a pixel. Positive values identify actual blockers. Labels can contain {"1":{"class":"walking_unit","cases":["hero"]},"2":{"class":"destructible","cases":["tree","off_camera_blocker"],"outside":true}}. Include zero-coverage frames and exclude occluded receivers in the reference. The ordinary probe supplies the spatial join and the controlled footprint. The optional class-wide pixel comparison requires independent masks.

Use --window 1000 for the first consecutive 1,000 world frames after a 1080p camera appears. Later resolution changes or incomplete scenes withhold a pass. Inspect the full trace as well for phase coverage and repeat scripted windows where a 1,000-frame segment covers only a hold. For the native class reference, qualify ≥99% overall, ≥98% in each of the four dynamic classes, the individual hero/tree/off-camera/alpha-card controls, zero persistent ghosts and the first valid complete frame after a fault. A missing sample, unlabelled case or missing recovery prevents qualification. The pace command reads both arms' frozen-product quarter-millisecond histograms. It reports upper bucket edges and paired differences. Host and x86 process CPU and request bytes in the geometry trace are ancillary measurements. Stage A has no AS, shadow-ray or AO GPU workload to measure against the eventual 1 ms host p95, 4 ms GPU p95 and 5 ms paired frame p99 limits.
