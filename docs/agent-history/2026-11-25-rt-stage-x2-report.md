# Sonne X2 — 夜空到黎明

最终宿主在真实 A 时钟的东、南各 3,361 帧都通过逐帧门槛，最暗的一步分别为 −0.199、−0.059 级。
东向仍有一段 8.79 秒的缓慢回落，共 1.76 级；严格意义的全程单调尚未达到。暗色静帧预设也不能直接当作整段曝光轨。
目录星空已改用照度控制夜间曝光。测得三个夜景预设在太阳 −3.37° 至 −3.25° 之间完全交还原有的黎明曝光。
夜空的蓝底来自多次散射表把深夜夹在 −14.48°。修正天空及空气透视的读写坐标后，关闭所有夜光源时，−25° 的银心测试区为黑。
银河色环来自泛光缓冲的半精度量化。连续渐变在 EV −6 和 −8 的最大相邻色阶从 16、15 都降为 1。
湖面还有独立的压黑原因。修正中灰以下的对比曲线后，在作者机位的 EV −6 水面测区，全黑像素从 98.4% 降至 0%。
三套夜景的山顶南望背景分别为 93.9、45.0、23.7 级。三嗯措私人照片只通过本机网页引用。
21/21 测试通过。冻结 X 与最终 X2 的光栅、RT 同步验证均为零报错。冻结 X 的完整双机位回放仍待补齐。

## 24 fps measurements

The final executable passed the specified adjacent-frame threshold on both camera runs with its default exposure law and the dark preset's **colour** settings. The three still presets intentionally expose true night more brightly. Use the full preset or the metering defaults as a unit. Setting only `nightEV100=-6` with the default additional lux leaves the night branch 1.44 stops below Stage T at the chorus, and does not complete the join by +2.5°. The metering defaults start blending at −3.676°, cross at −3.485° and use Stage T exactly from −3.283°.

| Final host, 3,361 frames per view | First → last mean | Max adjacent EV | Max absolute adjacent luma | Worst signed step | Steps below −0.25 | Largest cumulative decline |
|---|---:|---:|---:|---:|---:|---:|
| East | 14.35 → 90.76 | .064956 | .26829 | −.19882 | 0 | 1.75569 over 76.625–85.417 s |
| South | 14.28 → 93.48 | .064956 | .29350 | −.05898 | 0 | .09012 over 46.458–46.875 s |

The small drop in the east remains visible in the curve. I would use the neutral metering defaults for judging the transition. The dark still recipe itself opens at 39.73 / 41.41 levels and loses 17.03 / 28.16 levels in east / south. On the FP32 candidate it failed the east adjacent gate once, at film frame 1596 (66.5 s, −11.554°, −.25498 level). The south recipe had zero such steps. Both runs used the same neutral scene grade that selects the original spectral grade shader on the final executable. I have not verified a motion-safe exposure track that also keeps the brighter photographic opening. [Luma curves](../../AutoTest/artifacts/rt_stage_x2/dawn-luma.png) · [East strip](../../AutoTest/artifacts/rt_stage_x2/dawn-24fps/east/strip.jpg) · [East MP4](../../AutoTest/artifacts/rt_stage_x2/dawn-24fps/east/ramp.mp4) · [South strip](../../AutoTest/artifacts/rt_stage_x2/dawn-24fps/south/strip.jpg) · [South MP4](../../AutoTest/artifacts/rt_stage_x2/dawn-24fps/south/ramp.mp4)

**Frozen-host limit.** The unchanged filtered X executable cannot execute the X2 metering shader. Its original photographic law reproduced −.575 east / −.715 south in the 67–69 s control. I also drove the old executable with per-frame EV baked into its supported fixed Stage T anchor. That control uses its own brighter atmospheric floor, EV₀ −3.3, s .95, L₀ .000983 lx and a .0035 lx. Its crossing is approximately −3.56°. Both 48-frame checks spanning frame 1596 passed (worst −.15149 east and +.02253 south). The full replay stopped after the first 576 eastern frames; those had zero threshold failures. A full frozen-host pass for either view remains **unverified**. Completing the old executable's two strips takes 142 distinct launches due to its 48-frame fixture limit. I closed the control at a chunk boundary under the shared GPU allowance. The final-host strips both contain 3,361 decoded frames at 24 fps. [Frozen negative control](../../AutoTest/artifacts/rt_stage_x2/original-transition) · [Baked control at the transition](../../AutoTest/artifacts/rt_stage_x2/base-check) · [Measured series](../../AutoTest/artifacts/rt_stage_x2/film-evidence.json)

## Exposure and film clock

Catalogue photographic exposure reads the clear-sky horizontal illuminance already integrated on the GPU. Let L be the meter reading bounded below at 0.000001 lx, a the additional metering lux, L₀ the reference reading, s the night adaptation fraction and w the transition width in EV. The night branch is N = EV₀ + s log₂[(L+a)/(L₀+a)]. The daylight branch D is the authored Stage T exposure. The result is min(N,D) − max(w−|N−D|,0)²/(4w), with an ordinary minimum at zero width.

The night slope in EV per doubling of illuminance is sL/(L+a). The daylight slope is its authored adaptation fraction. The join is a convex combination of these slopes. Both are bounded to [0,1] for fixed look keys. Measured on 189 elevations, −21° through +2.5°, the worst GPU/reference discrepancy was 0.00000177 EV. Once N ≥ D+w, the result is exactly D. The source kernel doubles as the numerical test kernel. The meter has no image feedback, previous frame or dependence on rendering order.

The film measurements import the actual option-A clock from the read-only film tree and use its LST at each saved frame. The endpoints are 0 and 140 seconds inclusive, 3,361 samples per view. The chorus is at −1.85°. The clock reaches approximately −1.08° at 140 s. The separate elevation sweep extends to +2.5°. East and south are geographic bearings 90° and 180°, with pitches 5° and 20°, at the summit. Each 480×244 frame contributes its full-image Rec.709 weighted mean in 8-bit display levels. This diagnostic resolution allows independent starts and two complete movies. The lake, gradient, bulge and timing checks use 1902×963.

The author defaults are EV₀ −3.7, s 0.95, L₀ 0.000001 lx, a 0.003482 lx and w 0.12 EV. Stage T keeps its own anchor and adaptation fraction. The three proposed still looks have independent exposure settings. A bound on the derivative of EV cannot guarantee that the graded mean of a directional camera remains increasing. Each lens sees only part of the metered hemisphere, the stars rotate, and the scene shadows part of the view. Peak-to-trough changes are important even where every individual step passes.

## Three night choices

The table gives the −20° south sky patch median and the 98th percentile of the upper sky after spatial averaging. Individual star peaks are excluded from the latter measure. All three come from the same geographic pose. The tarn photo uses the north shore.

| Preset | Night EV / slope / added lx | Celestial saturation / contrast / H-alpha | Green / red / sodium in R | Background / bright sky, levels | Transition starts / crosses / fully Stage T |
|---|---|---|---|---|---|
| Stage X photograph | −7.2 / .95 / .00026 | 1.35 / 1.12 / 24 | 600 / 120 / 110 | 93.9 / 180.3 | −3.75° / −3.57° / −3.37° |
| Middle | −6.1 / .90 / .00030 | 1.20 / 1.17 / 6 | 300 / 65 / 55 | 45.0 / 139.9 | −3.77° / −3.56° / −3.34° |
| Dark | −5.3 / .85 / .00028 | 1.08 / 1.25 / 1.5 | 200 / 45 / 45 | 23.7 / 116.8 | −3.76° / −3.51° / −3.25° |

The respective neutral continua are 20, 28 and 35 µcd/m². The dark preset gives a readable Milky Way and weak Sh2-27 in the summit view. In the corresponding tarn view the fixed upper-right patch reads 34.4 levels. The bright preset deliberately exaggerates H-alpha and airglow. The images and exact presets are in [the six-picture sheet](../../AutoTest/artifacts/rt_stage_x2/final-looks/looks.jpg) and [keys.json](../../AutoTest/artifacts/rt_stage_x2/final-looks/keys.json). The [local comparison](../../AutoTest/artifacts/rt_stage_x2/final-looks/private-comparison.html) loads the owner's private image directly from D:.

## Airglow, clouds, dust and the blue floor

The catalogue atmosphere inherited a solar-cosine grid starting at −0.25. Every lower solar elevation sampled its boundary multiple-scattering solution. With stars, all airglow lines, continuum and diagnosed solar single scattering controlled independently, the old atmosphere alone produced 340.5 µcd/m² in the high-sky patch at −21°. At −25° with celestial inputs disabled, the old core camera's atmospheric meter still read 0.000982758 lx. Its central sky patch averaged 210.60 µcd/m². The corrected meter read 3.02×10⁻¹¹ lx and the same stored scene patch measured zero. The patch includes the old colour defect even when floor luminance is explicitly zero.

The catalogue multiple-scattering grid now spans the full solar cosine, with 104×32 angular/altitude cells and the prior 64 daytime columns retained at their original positions. The view, ground contribution and aerial-volume lookup use the extended grid. Finite solar-disc integration across the planetary shadow uses four strips weighted by projected disc area. The spectral mode uses molecular density for Rayleigh. The legacy RGB look's `rayleighScale` did not control this spectral lookup.

The new night sources are sunlight scattered by a flattened interplanetary dust cloud and single molecular scattering of stellar light incident on the local hemisphere. The dust column is in a 128×64 R32F table. Its 60 S10(V) ecliptic-pole normalization is 50.0 µcd/m². The catalogue bright flux and the calibrated unresolved star map supply the incident field. The model approximates the visible dust phase and angular variation of the atmospheric source. It omits localized dust bands and aerosol scattering of stars. The stage adds no uniform night floor. Physical assumptions and author controls are in [catalog_sky.md](../../tools/render_host/dxvk_core/nextgen/catalog_sky.md).

At the author's 47 s core pose, locked EV −6, the old darkest 5% of the central upper sky averaged RGB (6.9,19.9,46.8). After correcting the atmosphere and adding the physical night sources it was (22.7,20.8,13.6), with middle pixels (80.2,72.2,61.2). These are the report's stated rectangular mask at 1280×648, distinct from the owner's original mask. The all-zero, no-dust and no-scattered-starlight pictures are in [core controls](../../AutoTest/artifacts/rt_stage_x2/resolved-core/core-controls.jpg).

At −21°, photographic preset, fixed EV, removing solar illumination from the cloud integration leaves the following values unchanged. These are scene-referred luminances before grading, in µcd/m².

| Sources | Upper sky | Horizon band | Cloud deck |
|---|---:|---:|---:|
| Photograph | 393.7 | 251.0 | 498.9 |
| Diffuse illumination only | 393.7 | 251.0 | 498.9 |
| Red and sodium lines disabled | 349.5 | 217.6 | 456.8 |
| Green line disabled | 183.1 | 131.6 | 299.8 |
| All airglow disabled | 109.2 | 79.8 | 236.8 |
| Atmosphere alone | <0.1 | <0.1 | <0.1 |

The cloud receives the sky integrated over the hemisphere. A deck can therefore outshine a particular dark patch of sky. The red and sodium shells brighten the horizon over a longer slant path. Their photographic settings are 2.67× and 2.44× the physical-mode examples, and the green shell is 3×. The old false atmospheric floor also contributed to the deck. The controls do not establish a measured albedo or an absolute brightness for the private reference location. [Source-isolation measurements](../../AutoTest/artifacts/rt_stage_x2/final-transport/audit.json)

## Contours and lake response

The quarter-resolution glare target stored scene radiance divided by 32768 in FP16. One subnormal increment represented 0.001953125 cd/m², substantially brighter than the dark background. With the film's bloom weight of 0.24 this was about 0.000469 cd/m² per glare code in the composite. Changing EV enlarged the display error. The catalogue world target, copy, linear resolve, glare and bloom target now use RGBA32F. The procedural and non-catalogue paths retain their formats. The native water draw supports the catalogue target. This precision correction is unconditional on the catalogue path.

| Smooth atlas, 1902×963 | Filtered X maximum horizontal step | FP32 maximum horizontal step |
|---|---:|---:|
| EV −6, bloom off | 1 | 1 |
| EV −6, bloom 0.24 | 16 | 1 |
| EV −8, bloom off | 1 | 1 |
| EV −8, bloom 0.24 | 15 | 1 |

Each old bloom case contained 360 channel steps above two codes in the test band. Both new cases contained zero. The post-grade channel ranges in the four positive controls span 70–79 codes. The real bulge also contains stars and dark-lane edges. The native 3×3-averaged diagonal still has maximum red steps of 17.7 and 16.3 levels at EV −6 and −8 with bloom. Those figures must be reported separately from the smooth-gradient gate. [Controlled gradient](../../AutoTest/artifacts/rt_stage_x2/gradient-final/gradient.json) · [Native bulge and measured diagonal](../../AutoTest/artifacts/rt_stage_x2/graded-bulge/response.json)

On the owner's north-west lake camera, the other measurable loss was the authored 1.1 contrast tangent about grey. It cut positive post-AgX channels below 0.01636 to zero. Below grey the catalogue grade now uses 0.18(x/0.18)^contrast, continuous at the original pivot with the same slope. Higher values retain the original response. At contrast ≤1 the original shader executes. A CPU evaluation starting from the actual FP32 pre-grade buffer reproduces the lake's new display response.

| EV | Black pixels, old grade with FP32 | Black pixels, corrected | Measured display-linear Y | Predicted display-linear Y |
|---:|---:|---:|---:|---:|
| −5.0 | 99.93% | 6.93% | .000513 | .000523 |
| −5.5 | 99.68% | .01% | .001029 | .001044 |
| −6.0 | 98.43% | 0% | .002067 | .002081 |
| −6.5 | 93.19% | 0% | .004057 | .004068 |
| −7.0 | 75.15% | 0% | .007694 | .007709 |
| −7.5 | 51.01% | 0% | .01404 | .01406 |
| −8.0 | 15.19% | 0% | .02457 | .02459 |

The lake incident Y is 62.51 µcd/m² in this rectangle. The exposure multiplier doubles per stop before AgX. The authored tone curve, vignette, saturation and final 8-bit encoding determine display response. The region includes faint stars. [Lake series](../../AutoTest/artifacts/rt_stage_x2/graded-lake/contact.jpg) · [Lake and sky response](../../AutoTest/artifacts/rt_stage_x2/graded-lake/response.json)

I also measured the actual bulge with the film's lookup, stars and bloom. In the 360×330 crop I selected horizontal pairs differing by at most one level in the 3×3-averaged bloom-off control, then measured the same pairs with bloom on. At EV −6 / −8, the old glare format on the corrected atmosphere gave 1,213 / 1,241 edges over two levels, p99 5.89 / 5.11. The final grade gave 171 / 173, p99 1.33 / 1.22, maxima 5.22 / 4.67. Some real edges enter this broadly smooth selection. The one-level guarantee demonstrated by the synthetic ramp does not extend to every pixel of the star field. [Masks and counts](../../AutoTest/artifacts/rt_stage_x2/film-evidence.json)

## The band above the far range

The author's batch encodes twelve different film times in twelve *consecutive fixture slots*. I matched the saved state for film frame 1380 by its solar elevation of −15.3455°. I held that camera and compared the full set with a derived manifest omitting only `far` and `far_forest`. Each pair shared LST, atmosphere and exposure. The exposures at −20°, −15° and −10° were −7.2, −5.3 and +0.4. The three-column sheet shows the accepted X host, the final X2 host and the final X2 host with the ranges removed. The hard blue contours in the old −15° picture are visible in the comparison.

| Sun | Pixels changed by removing ranges, max channel ≥4 | With range, mean luma | Same pixels with range removed | Fraction brighter than their background by >1 level |
|---:|---:|---:|---:|---:|
| −20° | 153,623 | 30.20 | 84.80 | 1.15% |
| −15° | 173,464 | 16.75 | 108.21 | 0.09% |
| −10° | 184,056 | 21.20 | 154.98 | 0.08% |

Removing the ranges changed zero pixels by four levels in the broad band rectangle x=130…629, y=320…549. This rules out those two meshes as the source of the upper band for this camera. A sunward glow remains at −15° and −10°. The controls separate the mountain silhouettes and sky, but do not constitute field calibration of that glow. [Matched ridge control](../../AutoTest/artifacts/rt_stage_x2/ridge-proof.jpg)

## Build, parity, validation and cost

The build and no-work rebuild used `build64_render_host_rt_20261123_a`, BelowNormal priority, `ninja -j2`, and the cooperative build lease. Final SHA-256 is `596fa78aa62ec079f4896e38003554cb25fe54f16f0ee0ed76b963b33be7eed5`. The final build passed 21/21 Meson tests. The two added CPU tests exercise the shared GLSL exposure kernel over 40 stops and bound the dust column for finite, nonnegative and symmetric inputs. The kernel test fails for a slope above one or a deviation from the governing branch outside the transition. The gradient and lake controls above demonstrate the earlier quantization and black cutoff on rendered pixels. [Frozen executable](../../AutoTest/artifacts/rt_stage_x2/host-x2/warvk-d3d9-host-dev.exe) · [Hash receipt](../../AutoTest/artifacts/rt_stage_x2/host-x2/READY.txt) · [Test log](../../AutoTest/artifacts/rt_stage_x2/tests.log)

The filtered X executable `2a637335…bda8ae3b` and final X2 each loaded Khronos synchronization validation in the raster and RT fixtures. Each run had zero VUIDs and zero SYNC-HAZARD messages. I also ran the FP32 native water fixture with synchronization validation. Changing only the sidereal time changed all 46,800 lake test pixels, mean maximum-channel difference 65.66 levels. Repeating the first time changed zero pixels. These are no-game fixture checks. [Filtered validation](../../AutoTest/artifacts/rt_stage_x2/filtered-validation) · [Final validation](../../AutoTest/artifacts/rt_stage_x2/graded-validation) · [Native water](../../AutoTest/artifacts/rt_stage_x2/final-water/native.json)

Procedural stars with `camera.legacyMirror=true` matched all eight frozen U pictures on the FP32 candidate `47dac3f8…7ee25b19f`. The final change selects a separate shader only when the catalogue is active and film-grade contrast exceeds one. On the final executable I directly repeated 1900A against U. The other seven final-executable comparisons have the earlier pixel evidence and this source-level equivalence. [Eight pre-grade-change pairs](../../AutoTest/artifacts/rt_stage_x2/final-parity/parity.json) · [Final executable sample](../../AutoTest/artifacts/rt_stage_x2/graded-parity/parity.json)

GPU times below are steady medians on the same south camera at 1902×963, eight measured frames per arm. This cost fixture uses neutral grade contrast and bloom off. The catalogue-dome scope includes the new incident stellar-source dispatch. The half-to-full precision changes also affect memory bandwidth beyond that scope. A single run per arm limits attribution of small differences.

| Pass or interval | Accepted filtered X | Frozen X2 |
|---|---:|---:|
| Whole frame GPU | 18.559 ms | 20.998 ms |
| Sky, inclusive | 2.835 ms | 2.802 ms |
| Catalogue dome | 1.412 ms | 1.368 ms |
| Spectral sky view / aerial | 0.433 / 0.211 ms | 0.439 / 0.226 ms |
| Clouds | 1.463 ms | 1.647 ms |
| Grade | 0.178 ms | 0.343 ms |
| Wall interval | 191.84 ms | 199.02 ms |
| Last sample device-local logical bytes | 2,545,612,800 | 2,592,521,216 |

The final grade's CPU scope was 0.033 ms and the catalogue-dome CPU scope was 0.074 ms. The labelled timings are nested. These measurements do not isolate the extra cost of the bloom-enabled FP32 filter. [Filtered timing](../../AutoTest/artifacts/rt_stage_x2/filtered-cost/cost.json) · [Final timing](../../AutoTest/artifacts/rt_stage_x2/graded-cost/cost.json)

In the separate author-camera photometry captures the final grade scope, including diagnostic readbacks and bloom 0.24, measured 3.67 and 3.66 ms at −6 and −8. Total X2 artifacts occupied 450.1 MB at closeout. Fixture-log lifetimes totalled approximately 61.6 minutes, with the longest individual launch about 40 seconds. The shared build and game locks were released. The intermediate `host-fp32/` is the pre-contrast candidate, and `host-grade/` holds the same bytes as the final `host-x2/`.

## Reproduction

Run in PowerShell from the DXVK root. Names following each action are fresh output directories in `AutoTest/artifacts/rt_stage_x2/`. The wrappers check `PAUSE_HEAVY`, acquire and release the relevant lease, and time-limit individual fixtures. The reference clock import uses the read-only film source. The archived calibration series supplied to the frozen control is its clear-atmosphere meter, checked against the frozen host's own reading on each rendered frame.

```powershell
$x2 = "AutoTest/artifacts/rt_stage_x2/host-x2/warvk-d3d9-host-dev.exe"
$base = "AutoTest/artifacts/rt_stage_x/host-filtered/warvk-d3d9-host-dev.exe"
$check = "AutoTest/rt_stage_x2.py"
$filmCheck = "AutoTest/rt_stage_x2_film_checks.py"
python -B $check no-work
python -B $check tests
Get-FileHash -Algorithm SHA256 $x2
python -B $check validation verify-filtered-sync --host $base
python -B $check validation verify-final-sync --host $x2
python -B $check parity verify-U --host $x2
python -B $check calibrate verify-join --host $x2
python -B $check ramp-motion verify-dawn --host $x2
python -B $check ramp-baked verify-filtered-dawn --host $base --meter-run candidate-film
python -B $check looks verify-looks --host $x2
python -B $check audit verify-transport --host $x2
python -B $check core verify-core --host $x2
python -B $check gradient verify-gradient --host $x2
python -B $filmCheck lake verify-lake --host $x2
python -B $filmCheck bulge verify-bulge --host $x2
python -B $filmCheck ridge verify-ridge --host $x2
python -B $filmCheck ridge verify-open --without-range --host $x2
python -B $filmCheck water verify-water --host $x2
python -B $check cost verify-cost --host $x2
```

To continue the archived baked control from its measured prefix with another GPU allowance, use `python -B $check ramp-baked frozen-film --resume --host $base --meter-run candidate-film`. The `review` action in `rt_stage_x2_film_checks.py` regenerates the ridge comparison, curves and JSON from the archived names without using the GPU.

The ramp exits 2 on even one adjacent drop below −0.25 level. `old-control` on the filtered host and `ramp-dark` with the dark still preset reproduce negative controls. The local HTML viewer alone references the private panorama. The report, preview sheets, movies and converted assets contain no copy of it.

The affected host sources are in `tools/render_host/dxvk_core`: the look parser and schema, catalogue resources and uniforms, atmospheric pass, spectral shader generator, HDR targets and grade, RT target-format handling, native water target-format handling, build declarations and the opt-in fixture movie limit. The new shader code covers metering, the deep-night grid and stellar illumination. No production x86, wire header, existing stock shader, film script or game installation was edited.
