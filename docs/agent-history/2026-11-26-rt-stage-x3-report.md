# Sonne · RT Stage X3

保留业主选定的「中间」夜景，三条镜头共用一张曝光表，第 2098 帧交回 Stage T。三条 24 fps 短片均已完整渲染、解码，各 3,409 帧。
东向通过两项门槛。原来下降 1.76 级的区间现在上升 0.78 级，全段最大累计回落 0.255 级。
南向真夜背景为 45.84–46.63 级，亮天空为 139.76–141.20 级。全段累计回落 22.84 级；即使把夜景压到容许下限，准时交接也必然回落超过 3.39 级。
影片机位在合唱切镜时单帧下降 35.68 级，切镜前后都已进入 Stage T。同一镜内也有超过门槛的下降，三镜头的全段单调性无法同时验收。
20 秒的银河倒影比可见天空低 2.836 档，人物从 57.5 秒到 74 秒的抽查均保有清楚剪影。保留 300 R 绿线。
21 项 Meson 测试和 X2 渐变、湖面回归通过。X3 冻结宿主与 X2 字节一致，改动在曝光表和测量工具，影片脚本由作者接线。

## Decision and evidence

Two endpoint tests constrain any possible exposure table. The first uses one fixed south camera, the same set, and the same resolution as the accepted Middle still. It brackets the dimmest admissible night against the compulsory dawn exposure. The second compares consecutive film frames across the chorus cut after the handover. In that interval the brief already fixes the exposure at both ends. The signed steps and cumulative drawdown below include the cut.

| Fixed south, 1280×648 | EV100 | Background | Bright sky P98 | Whole-frame mean |
|---|---:|---:|---:|---:|
| 0 s, Middle | −6.100 | 44.91 | 140.09 | 60.76 |
| 45 s, Middle | −6.100 | 45.34 | 139.60 | 61.97 |
| 45 s, 0.2 stop darker | −5.900 | **40.42** | 132.08 | **56.70** |
| 87.4167 s, compulsory Stage T | 10.419 | 53.47 | 103.87 | **53.30** |

The background cutoff is 40.50. The −5.9 EV frame is already too dark. Meeting the cutoff requires a brighter frame and hence a mean above 56.70. This forces a decline greater than **3.39 levels** by the handover, even with arbitrary exposure keys between those frames. Holding the chosen Middle at 45 s forces **8.67 levels**. This test uses identical optics, resolution and grade at both ends. [Southern bounds](../../AutoTest/artifacts/rt_stage_x3/night-and-dawn/bounds.json) · [Seven-EV bracket](../../AutoTest/artifacts/rt_stage_x3/night-diagnostics/south-bracket/limits.json)

On the actual film strip the chorus cut, frames **2553 → 2554**, changes mean luma from **105.127 to 69.450**. Stage T changes EV by only **+0.00083 stop** over that cut. There is an independent failure within a continuous take. From 87.417 to 92.500 s, while Stage T already owns both endpoints, take 1 falls from 44.506 to 18.126 as the framing changes. Exempting the cut alone would still leave the film outside the gate. [Film series](../../AutoTest/artifacts/rt_stage_x3/film/series.json)

### All 142 seconds at 24 fps

| View | Mean, first → last | Max adjacent EV (stops) | Worst signed step (levels) | Steps below −0.25 | Largest cumulative decline | Motion gates |
|---|---:|---:|---:|---:|---:|---|
| East | 57.016 → 91.187 | 0.04937 | −0.188 | 0 | 0.255 | **Pass** |
| South | 61.210 → 94.008 | 0.04937 | −0.204 | 0 | 22.836 | **Cumulative fail** |
| Film takes 1 and 2 | 13.702 → 56.657 | 0.04937 | −35.677 | 146 | 90.404 | **Both fail** |

All three use the same keys through handover. After handover the EV recorded in each view agrees with the Stage T formula to within 0.00000066 stop. Both fixed views have zero cumulative decline from the handover onward. Within the moving shot, the largest declines entirely under Stage T were 26.57 levels in take 1 and 49.97 in take 2. The 90.40-level decline spans frames 2494 to 3215. No pre-handover exposure key can change these values. I preserved the Middle still and Stage T lock and calibrated the eastern shot in the intervening time. Applying a monotonicity gate to a fixed reference view while evaluating the moving shot on its sky, reflection and figure would preserve the author's camera composition. A requirement for monotonically rising whole-frame luma through both shots would instead require flexibility in post-handover exposure, grade or composition. [Luma curves](../../AutoTest/artifacts/rt_stage_x3/review/curves.png) · [Gate measurements](../../AutoTest/artifacts/rt_stage_x3/review/gates.json)

| 480×244 view | 24 fps MP4 | Strip | Per-frame mean, EV, lux, sun and scene luminance |
|---|---|---|---|
| East | [Video](../../AutoTest/artifacts/rt_stage_x3/east/ramp.mp4) | [Strip](../../AutoTest/artifacts/rt_stage_x3/east/strip.jpg) | [Series](../../AutoTest/artifacts/rt_stage_x3/east/series.json) |
| South | [Video](../../AutoTest/artifacts/rt_stage_x3/south/ramp.mp4) | [Strip](../../AutoTest/artifacts/rt_stage_x3/south/strip.jpg) | [Series](../../AutoTest/artifacts/rt_stage_x3/south/series.json) |
| Film | [Video](../../AutoTest/artifacts/rt_stage_x3/film/ramp.mp4) | [Strip](../../AutoTest/artifacts/rt_stage_x3/film/strip.jpg) | [Series](../../AutoTest/artifacts/rt_stage_x3/film/series.json) |

### Cause of the east dip

I reproduced the accepted X2 result at frames 1839 and 2050, 76.625 and 85.417 s. The table gives full-frame display luma in levels out of 255. The repeated X2 arm differed by less than 0.001 level at either endpoint. [Controlled renders](../../AutoTest/artifacts/rt_stage_x3/east-cause/diagnosis.json)

| Same east view, X2 celestial look | 76.625 s | 85.417 s |
|---|---:|---:|
| X2 exposure | 61.396 | 59.640 |
| Lock both to the first EV, 5.90292 | 61.396 | 183.455 |
| X2 exposure with all three airglow lines and continuum zeroed | 61.394 | 59.640 |
| Stage T alone at both frames | 22.586 | 57.148 |
| X3 delivered Middle track | **60.888** | **61.668** |

The hemispheric meter rose from 3.841 to 80.649 lx over the interval. The X2 transition raised EV from 5.903 to 10.074. Incident scene log-average luminance rose from 1.110 to 19.804 cd/m². The same scene brightens strongly at fixed EV and under the Stage T law alone. The pre-join exposure transition took away enough of the east view's increase to darken its graded mean. This is why the correction belongs in the film exposure. Removing the airglow changes the endpoint difference by only about 0.002 level.

Across all 212 frames of the former dip, X3 gained **0.780 level** with a largest intervening decline of **0.00050 level**. The six-EV sparse fit by itself failed near 66.5 s, with three steps below −0.25 and a 1.182-level drawdown. The continuous eastern calibration changed the sparse EV by −0.00833 to +0.03346 stop. [Draft negative control](../../AutoTest/artifacts/rt_stage_x3/east-calibration/result.json) · [Final eastern series](../../AutoTest/artifacts/rt_stage_x3/east/series.json)

## Authoring

The southern true-night test passed at every one of the 1,081 samples from 0 through 45 s. At strip resolution the background ranged from 45.84 to 46.63 and the bright-sky statistic from 139.76 to 141.20. The X2 targets were 45.0 and 139.9. With the shared eastern exposure, the southern mean then falls from 62.58 at 40.917 s to 39.74 at 74.208 s. Its adjacent steps all pass. The cumulative test is what catches the visible loss. The 22.84-level decline belongs to this table. Only the smaller 3.39-level lower bound above is proved unavoidable under the brief.

The film can use the existing X2 host. The frozen X3 copy has the same bytes, SHA-256 `596fa78aa62ec079f4896e38003554cb25fe54f16f0ee0ed76b963b33be7eed5`. There is no production source or shader edit. The two repository additions are this report and the offline authoring and measurement tool. [Host receipt](../../AutoTest/artifacts/rt_stage_x3/host-x3/READY.txt) · [Tool](../../AutoTest/rt_stage_x3.py)

Load the JSON once, then apply these keys **after** the normal catalogue look in `shots.frame_state`. Index by absolute film frame on every pass, including reflected passes and the first saved frame of a new chunk. [Exposure track](../../AutoTest/artifacts/rt_stage_x3/track/exposure-track.json)

```python
# At film setup, with track_path pointing to the delivered exposure-track.json
track = json.loads(Path(track_path).read_text(encoding="utf-8"))

# In frame_state, with s the authored state and f the absolute frame at 24 fps
s["stars"].update(track["stars"])
a = s["atmosphere"]
a.update(track["atmosphere"])
if f < track["stageTFromFrame"]:
    a.update(track["beforeJoin"], anchorEV100=track["anchorEV100"][f])
else:
    a.update(track["afterJoin"])
```

Keep `GURRE_STARS=catalog`, `GURRE_SUN=v3`, and `GURRE_CAM1=core`. The source supplies the atlas, orientation, LST and camera. The delivered star keys are `nightEV100=-6.1`, `nightAdaptationFraction=0.90`, `nightAdditionalLux=0.00030`, `saturation=1.20`, `contrast=1.17`, `hAlphaScale=6`, `greenRayleigh=300`, `redRayleigh=65`, `sodiumRayleigh=55`, and `continuumCdM2=0.000028`. `stars.photographicExposure=false` selects the atmosphere exposure owner so the night adaptation is applied only once. Frames 0–2097 use `exposureMode="illuminance"`, `referenceIlluminanceLux=1006.5`, `adaptationFraction=0`, and the tabulated EV. From frame 2098, 87.4167 s, the same mode and reference use `anchorEV100=12` and `adaptationFraction=0.5`.

The table is an exposure choice for this clock and look bank. I bracketed the eastern composition in EV, inverted its response at each sampled film time, interpolated in absolute frame, then refined against a continuous capture. The eastern target rises gently from the night mean to the value at the astronomical handover. The capture tool verifies the host's applied EV against each authored key and, after the join, against the host's own horizontal illuminance. No previous frame enters runtime exposure. [Response brackets](../../AutoTest/artifacts/rt_stage_x3/east-response/response.json) · [Fit receipt](../../AutoTest/artifacts/rt_stage_x3/track/fit-receipt.json)

At frame 2098 the analytic clock reads −3.29998°. The film serializes its interpolated sun as −3.30010° and reaches −3.29345° one frame later. Both paths already use the exact Stage T parameters at 2098. The exposure table SHA-256 is `2c3ee99ebd17041e736a92d6ab6d063effc927f100bdb85f1323578c20b59178`.

| Film time (s) | 0 | 20 | 45 | 47 | 62.583 | 76.625 | 80 | 85.417 | 87.375 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Authored EV100 | −6.1000 | −6.1121 | −6.0957 | −6.0704 | −4.3104 | 5.9245 | 7.9549 | 9.9893 | 10.4103 |

## The moving camera, colour and lake

I rendered the seven requested stills at **1902×963**, with the real `core` eye, lens, roll, sun, LST and grade from the first two `TAKES`. The sheet shows the reflected core below the opposite shore at 20 s, the tilt into the galactic bulge at 47 s, and the dark figure outlined against an intensely bright horizon at 62.583 s (nearest frame to 62.6). I used StageE `summit_arete.json`, the plain A view, the film's draft cloud steps, and the real-scale cloud sea. These are no-game fixture pictures. [Seven stills](../../AutoTest/artifacts/rt_stage_x3/stills/film-stills.jpg) · [Native 20 s](../../AutoTest/artifacts/rt_stage_x3/stills/f0480/capture/frame_000001.png) · [Native 62.583 s](../../AutoTest/artifacts/rt_stage_x3/stills/f1502/capture/frame_000001.png)

| Native film frame | Graded background median RGB | HSV hue | HSV saturation | Appearance |
|---|---:|---:|---:|---|
| 20 s | 90, 85, 26 | 55.31° | 71.11% | Dark gold above the shore |
| 47 s | 92, 91, 74 | 56.67° | 19.57% | Muted olive-grey outside the bulge |

I kept the owner's **300 R** green line. Both median samples lie on the yellow side of 60°. The 200 R control at fixed EV moves the samples farther toward orange, to 48.62° and 41.25°. The line intensity is an authored dark-site scenario. Its value does not establish the radiance at the reference photograph's location. The green/red/sodium and continuum were identical on all three tracks. Normalized ROI coordinates and the pre-grade samples are in the receipt. [Native colour and reflection](../../AutoTest/artifacts/rt_stage_x3/stills/night.json) · [20 s green control](../../AutoTest/artifacts/rt_stage_x3/night-diagnostics/f480-green200/background.json) · [47 s green control](../../AutoTest/artifacts/rt_stage_x3/night-diagnostics/f1128-green200/background.json)

At 20 s the pre-grade linear lake mean was **89.42 µcd/m²**, against **638.37 µcd/m²** for the visible sky patch above the lake. That puts the reflection **2.836 stops** under the sky. The central lake patch had zero exactly black display pixels. This is measured from the spectral scene buffer at the same instant as the native PNG.

I checked the silhouette by rendering with and without the `statue` placement at the same pose, clock, exposure and size (960×486). The image sheet shows the pedestal in both arms. The table compares the largest contiguous region where the intact figure is at least five levels darker than its background. The head and shoulders remain recognizable even against the broad white glow at 62.6–68 s. At exactly 55 s the camera still frames the sky. The A/B difference is empty, and projection of the glTF bounding box places even its rightmost point left of the image. [Silhouette comparison](../../AutoTest/artifacts/rt_stage_x3/silhouette/silhouette.jpg) · [Pixel measurements](../../AutoTest/artifacts/rt_stage_x3/silhouette/silhouette.json)

| Time (s) | Connected pixels | Figure mean | Same pixels with figure removed | Contrast (levels) |
|---|---:|---:|---:|---:|
| 55.0 | 0 | — | — | — |
| 57.5 | 3,350 | 66.4 | 141.2 | 74.8 |
| 62.583 | 3,762 | 100.3 | 145.4 | 45.1 |
| 68.0 | 6,668 | 96.4 | 139.3 | 42.9 |
| 74.0 | 9,587 | 53.6 | 118.4 | 64.8 |

## Reproduction

The full-strip statistic is the mean of display RGB weighted by 0.2126, 0.7152 and 0.0722, measured on PNGs before video encoding. It includes the authored letterbox in the film view. The camera poses and look come from `shots.frame_state` at the absolute frame, with take 1 through frame 2553 and take 2 from 2554 through 3408 inclusive. Fixed east and south use the X2 neutral grade and geographic bearings 90° and 180°, at pitches 5° and 20°. The cumulative metric is the largest decline from any earlier peak. As a negative control the checker rejects 10.0 → 9.8 → 9.6 → 9.4 on cumulative loss alone, and 10.0 → 9.7 on the single-step gate.

The locked rebuild reported `ninja: no work to do`. All 21 Meson tests passed. The four X2 gradient controls (EV −6 and −8, each with bloom 0 and 0.24) had a maximum adjacent channel step of **1** and zero steps above 2. The X2 seven-exposure lake test passed at −5 through −8 in half-stop steps. Its incident lake luminance was constant at 62.51 µcd/m² and the sky at 544.46 µcd/m². At −8 the measured display-linear lake mean was 0.024565 against the tone curve's 0.024595 prediction. These regression ROIs are the X2 fixed camera. The film measurement at 20 s uses the moving core camera. [Build](../../AutoTest/artifacts/rt_stage_x3/build.log) · [Meson](../../AutoTest/artifacts/rt_stage_x3/tests.log) · [Gradient](../../AutoTest/artifacts/rt_stage_x3/gradient/gradient.json) · [Lake](../../AutoTest/artifacts/rt_stage_x3/lake/response.json)

From the DXVK repository root in PowerShell, choose a fresh group name for a rerun. Each fixture acquires the game lease as `astra-rt` and checks `PAUSE_HEAVY` before starting. The build wrapper uses the build lease, BelowNormal priority and `ninja -j2`. The scripts import the film read-only with bytecode writing disabled. The published-track commands reuse the delivered table and host.

```powershell
$x = 'AutoTest/rt_stage_x3.py'
$r = 'verify-1'
python -B $x build --run $r
Get-FileHash AutoTest/artifacts/rt_stage_x3/host-x3/warvk-d3d9-host-dev.exe -Algorithm SHA256
python -B $x tests --run $r
python -B $x gradient gradient --run $r
python -B $x lake lake --run $r
python -B $x bounds bounds --run $r
python -B $x diagnose east-cause --run $r
foreach ($v in 'east','south','film') {
    python -B $x strip $v --view $v --track published --run $r
    if ($LASTEXITCODE) { throw "Incomplete capture for $v" }
}
python -B $x stills stills --track published --run $r
python -B $x silhouette silhouette --track published --run $r
python -B $x assess review --track published --run $r
```

To refit the table from the source clock and captures, use a fresh group for these commands. Then run the same three strips, stills, silhouette and assessment against that group, omitting `--track published`. The assessment writes the curves and explicit per-view verdict before returning 2 for any failed gate. It requires all 3,409 frame records and an MP4 reporting 3,409 frames at 24 fps in each view.

```powershell
$r = 'refit-1'
python -B $x probe endpoint-probe --run $r
python -B $x response east-response --run $r
python -B $x fit draft-track --run $r
python -B $x strip east-calibration --view east --track draft-track --count 2101 --run $r
python -B $x refine track --track draft-track --measurement east-calibration --run $r
```

I decoded all 10,227 delivered video frames and checked their dimensions. Intermediate strip PNGs were deleted after encoding, retaining the seven sheet samples per view. Stage artifacts occupy about 142.1 MB. The 72 fixture log lifetimes sum to 35.85 minutes, with a longest individual launch of 63.45 s. Both leases were free at closeout. [Playback receipt](../../AutoTest/artifacts/rt_stage_x3/review/playback.json) · [Source identities](../../AutoTest/artifacts/rt_stage_x3/review/sources.json)
