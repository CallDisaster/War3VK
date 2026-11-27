Stage T 宿主已冻结。重建无工作，14 项测试通过，最终宿主的八张默认路径图片与 E2 逐像素一致。
+2.5° 的太阳在进调色前仍有 8,042 万 cd/m²，关闭泛光时为 8,923 万。两次曝光均无浮点饱和。
0° 的默认半适应使画面亮度的对数均值达到 0.18001。七档太阳高度都有原版、锁定、半适应和全适应的实拍对照。 [四列曝光对照](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_t/east-final/east.jpg)
−4° 的单次散射已经比 Prague 的总照度高。地表反照解释不了偏差，保留原模型供你决定。
−6° 时关闭云的直射光没有改变上方云带的任何像素。考虑云层自身遮挡后，云带均值从 47.6 降到 25.8。
终镜有举臂人形的开雾、关雾和无阴影对照，以及 72 帧上升镜头。全分辨率雾耗时 0.286 毫秒 GPU，影片中位数为 0.131 毫秒。[终镜视频](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_t/ending-rise/summit-rise.mp4)
实机水面和默认路径的游戏内复核仍由你运行。

## A. HDR through the cinematic grade

The +2.5° east view retained **80,419,760 cd/m²** at the grade input at both EV100 10 and 14. Its unexposed log mean was **892.52 cd/m²** in both renders. Removing bloom raised the peak to **89,229,410 cd/m²**. All three reads had zero saturated and zero nonfinite pixels. The linear attachment has a documented per-channel ceiling of 65,504 × 32,768, about 2.15 billion in photometric RGB units. [Part A range measurement](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_t/range-a-final/hdr.json) · [Release repeat](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_t/raw-range/hdr.json)

The former display-format hops were the BGRA8 world target, the protected-colour copy used by the receiver, the pre-water colour snapshot, the sky and cloud background copies and their writes back to that target, and the final grade snapshot. The RT resolve also applied a display shoulder, the water premultiplication helper clamped RGB, and the stock bloom composite could clamp before grade. The spectral path now carries the game-compatible working colour as extended sRGB in RGBA16F, converts it to scene-linear RGBA16F, redistributes bloom, then applies exposure and the tone curve in the grade. In-place water decodes the sampled background and solves for the premultiplied output of the existing blend state. The final host starts the floating attachment at the first identified world draw, with a fallback at set insertion. The incoming native colour plate and final presentation remain BGRA8.

RGBA16F preserves the alpha used by water and protected surfaces. At 1902×963 each full-size surface uses 13.97 MiB. The linear mip chain uses 18.62 MiB and the quarter-resolution glare image uses 0.88 MiB. At EV10 the complete metered grade took 1.47 ms GPU on the A capture and 3.41 ms on the release repeat. Both are individual frame timings. During review I found a square halo from blooming an isolated bright texel in a coarse mip. Disabling bloom removed it. Radial reconstruction gives the reflected coals a round halo at the authored strength.

The routing changes are in `d3d9_backend.cpp`, `water_in_place.cpp`, and `nextgen/{nextgen_runtime,cinema_gpu,direct_lighting,cloud_trace}.*`. The spectral import, linearisation, glare, bloom, water and grade variants are built through the host Meson file and `generate_spectral_variant.py`.

## B. Physical exposure

Select the new path with `atmosphere.model = "spectral"`. The grade uses `EV100 = anchorEV100 + adaptationFraction × log2(max(E_h, 0.000001) / referenceIlluminanceLux)`. One GPU reduction integrates the clear upper dome with cosine and solid-angle weights and adds the direct horizontal beam. Scene contents, clouds and previous frames do not enter the exposure calculation. The defaults are **9.977 EV, 0.5 and 1,006.5 lux**. The zero-degree calibration frame measured **217.69 cd/m²** before exposure. An explicit `atmosphere.exposureEV100` selects fixed mode unless the author sets `atmosphere.exposureMode` explicitly. The three timeline keys are `atmosphere.anchorEV100`, `atmosphere.adaptationFraction` and `atmosphere.referenceIlluminanceLux`. [Author keys and units](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/tools/render_host/dxvk_core/nextgen/spectral_atmosphere.md)

| Sun elevation | Clear lux | Locked EV | Half EV | Full EV |
|---:|---:|---:|---:|---:|
| −6° | 5.76 | 9.98 | 6.25 | 2.53 |
| −4° | 54.64 | 9.98 | 7.88 | 5.77 |
| −2° | 316.83 | 9.98 | 9.14 | 8.31 |
| −1° | 607.02 | 9.98 | 9.61 | 9.25 |
| 0° | 1,006.52 | 9.98 | 9.98 | 9.98 |
| +1° | 1,646.69 | 9.98 | 10.33 | 10.69 |
| +2.5° | 3,166.77 | 9.98 | 10.80 | 11.63 |

Across 31 clear-sky states from −0.15° to +0.15° in 0.01° steps, the largest adjacent step was 0.003591 EV. Reversing the order gave 0 EV maximum difference. The largest difference from independently integrating the read-back dome and applying the law was **0.000000491 EV**. All 28 full-resolution images are under `east-final`, including a fresh stock column from the B host. At −6°, the full setting makes the hearth and its reflection very bright. At +2.5°, the sunward horizon still photographs nearly white, especially at locked exposure. The HDR range receipt locates this compression in the display rendering. The exposure implementation is in `nextgen_config.*`, `nextgen_runtime.*`, `warvk_spectral_exposure.comp`, and the generated grade. [East-view sheet](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_t/east-final/east.jpg) · [Per-frame records](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_t/east-final/exposures.json)

## C. Twilight against Prague

At 3.58 km, visibility 73.05 km and lower-boundary albedo 0.8, the single-scatter result already exceeds Prague’s **entire** dome at −4° and −2°. The ground column below includes its indirect contribution, obtained by subtracting the black-boundary run. The three scattering columns are diffuse lux. The total also includes direct horizontal sunlight.

| Sun | Single | Atmospheric multiple | Ground | Total / Prague, lux | Zenith / Prague, cd/m² |
|---:|---:|---:|---:|---:|---:|
| −4° | 44.88 | 9.76 | <0.001 | 54.64 / 32.12 | 7.68 / 4.51 |
| −2° | 263.44 | 53.42 | <0.001 | 316.86 / 241.59 | 45.75 / 34.55 |
| 0° | 836.51 | 169.95 | 0.046 | 1,006.51 / 895.79 | 139.65 / 120.05 |
| +2° | 1,565.63 | 341.65 | 4.635 | 2,587.5 / 2,538.0 | 257.07 / 226.44 |
| +4° | 2,201.59 | 517.98 | 32.232 | 5,284.8 / 5,331.8 | 365.07 / 320.11 |

Both the view march and the multiple-scatter LUT test the spherical Earth on the solar path at the scattering point. The ground return uses the local endpoint solar cosine, clipped at zero, and solar transmittance there. The higher orders use an isotropic closure. A diagnostic that evaluates the angular phase at the first event in that closure **raised** the totals to 58.42 and 331.84 lux. The film keeps the Stage S model. The unresolved total-illuminance differences are **+70.1%, +31.2%, +12.4%, +1.9% and −0.9%** in table order.

Relative to Prague, the model concentrates more light near the sun. At 10° viewing elevation toward the sun, luminance divided by zenith luminance is 31.57 versus Prague’s 18.23 at −4°, and 23.31 versus 13.63 at −2°. Looking the opposite way gives 0.99 versus 1.44 and 3.33 versus 4.09. The component checks use `atmosphere.scatteringDiagnostic` (`single`, `full`, `directionalFirstEvent`) and `groundAlbedo`. They are implemented in `warvk_spectral_multiple.comp`, `warvk_spectral_view.comp` and the look decoder. My proposed next comparison is a matched single-scatter calculation with explicit aerosol and ozone height profiles. Prague’s altitude, albedo and visibility alone do not identify those profiles. A Prague-backed twilight interval is the other option if matching its fitted pictures takes priority. [Vertical profiles](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_t/profiles-c-final/vertical-profiles.png) · [All matched directions](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_t/profiles-c-final/profiles.json)

## D. Clouds below sunrise

The beam already tests the limb at each cloud sample’s spherical position. The diffuse source used one sky mean with a local density factor, even when incident sky light crossed a thick bank. The spectral cloud and panorama variants now integrate upper and lower sky means separately and attenuate them through four density samples toward each face of the bank. The two-stream path factor is √3. Cloud density, animation and sky geometry retain their authored functions. The changes are in `warvk_spectral_ambient.comp`, `warvk_spectral_cloud_light.glsl`, the spectral variant generator, `nextgen/sky_atmosphere_pass.*` and `nextgen/volumetric_clouds_pass.cpp`.

| Sun | Incident sky mean, cd/m² | Upper image band before → after, display levels | Largest change with direct beam disabled |
|---:|---:|---:|---:|
| −6° | 2.78 | 47.55 → 25.77 | 0.00 |
| −4° | 20.45 | 87.29 → 47.92 | 0.00 |
| −2° | 105.17 | 131.05 → 71.25 | 4.75 |

Each pair uses the same exposure. `clouds.spectralDiagnostic` selects `previous` and `diffuseOnly` for these controls. The band covers rows 90–324. At −6° every corrected band pixel above 130 levels was dimmer than the corresponding clear-sky pixel. The remaining bright breaks therefore have a brighter sky behind them. This source still approximates the incident dome across the bank and omits multiple scattering between clouds. [Before and after](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_t/negative-final/negative-sun.jpg) · [Cloud measurements](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_t/negative-final/clouds.json)

## E. The sun in summit mist

The ending preview uses the film set, a fixture-only raised-arm figure, and the mountain layout translated to the figure’s ledge. A foreground ellipsoid brings the count to eight. The stand-in casts the two dark shafts bordering its raised arms. The camera rises 51 world units over 72 frames at 24 fps. The sun is at +2.5°, exposure is locked at EV100 14, and the shot uses HG `phaseG=0.83`. [Fog off, on and unshadowed](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_t/ending-figure/mist.jpg) · [Three-second rising shot](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_t/ending-rise/summit-rise.mp4) · [Caster isolation](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_t/figure-control/figure-caster.jpg)

A dedicated spectral froxel grid integrates 64 quadratically spaced distance intervals, with one column per 8×8 screen pixels. Each froxel uses local extinction, the spectral solar beam, Henyey–Greenstein phase and compare-first CSM visibility. Resolve stops at opaque raster depth before bloom and grade. Four current-frame cascades matched the visible sun with a direction dot of 1.0000001. Removing only the figure’s caster restored more than three luminance levels in **1,309,224** pixels after subtracting the clear control. The figure stayed visible in every arm.

The full-resolution fog pass used **0.286 ms GPU and 0.130 ms CPU**, with 14.28 MiB of froxel storage. The 960×486 movie measured **0.131 ms median and 0.136 ms p95 GPU**. All 72 frames decoded with distinct recorded camera poses. [Full-resolution timing](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_t/ending-figure/mist.json) · [Sequence timing](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_t/ending-rise/timing.json)

The look group is `summitMist`. It accepts `enabled`, `phaseG` (default 0.72), `sunShare` (1), `densityScale`, `farWorld` (1800 world units) and up to eight `volumes`. A volume has `shape` (`sphere`, `box` or `ellipsoid`), `position`, `halfSize`, `rotationDegrees`, `density` and `edgeFeather`. Peak extinction per world unit follows the mountain handoff, `densityScale × 0.0006 × density / (1 + 0.5 × density)`. The envelopes are stationary. The directional source requires an aligned current-frame shadow map. In the ending look, omit `sun.shadowElevationDeg` or set it to the visible sun’s elevation. Thin silhouettes are limited by the CSM and froxel resolution. The existing native point-light/weather volume has its own controls. The production changes are in `shadow_before_ui.cpp`, the runtime and timeline decoder, shader reflection for sampled 2D arrays, `rt/film_timers.*` and the three spectral mist shader files. The switch, volume keys and diagnostics are documented in `nextgen/cinematic_config.schema.json`. No file under `src/` changed. `AutoTest/rt_stage_t_figure.py` creates the stand-in inside the capture directory.

## Verification and reproduction

The frozen release SHA-256 is **`087543a5f7cad2c22f53cc35f49bcf87a48be760c8166062a6a4f23235fb001d`**. It matches the build-tree executable byte for byte. The final rebuild reported `no work to do` and all 14 selected Meson targets passed, including `test_rt_stage_t.cpp` for exposure defaults, volume-list keys, density interpolation and invalid radii. Eight stock views matched E2 exactly on each of the A, B, C, integrated photographic and final release builds. The release also reproduced the HDR, grey, negative-sun cloud and mist fixtures with zero differing pixels. Synchronization validation loaded for the HDR and fog captures. Their logs contain zero VUID errors and zero synchronization hazards. They retain the depth-only draw warning about an unused fragment output. Artifacts occupy 519 MiB. [Frozen host](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_t/host/warvk-d3d9-host-dev.exe)

Run these PowerShell commands from the repository root. The named frozen hosts identify the cuts that generated the corresponding pictures. A, B and D share the integrated shader build `be694f77…ef2967`. The C audit uses `d8b47aca…64bec`. The final executable also promotes the target at the first identified native world draw.

```powershell
$t = 'AutoTest/artifacts/rt_stage_t'
$tool = 'AutoTest/rt_stage_t.py'
$exe = 'warvk-d3d9-host-dev.exe'
$h = "$t/host/$exe"
$p = 'review-' + (Get-Date -Format 'MMdd-HHmmss')
python -B $tool build
python -B $tool tests
python -B $tool off "$p-off" --host $h
python -B $tool hdr "$p-hdr" --host "$t/host-a-hdr/$exe"
python -B $tool exposures "$p-east" --host "$t/host-b-exposure/$exe"
python -B $tool continuity "$p-horizon" --host "$t/host-b-exposure/$exe"
python -B $tool twilight "$p-prague" --host "$t/host-c-final/$exe"
python -B $tool clouds "$p-clouds" --host "$t/host-d-clouds/$exe"
python -B $tool mist "$p-ending" --stand-in --host $h
python -B $tool sequence "$p-rise" --stand-in --host $h
python -B $tool figure "$p-caster" --stand-in --host $h
python -B $tool verify "$p-crosscheck" --host $h
Get-FileHash -Algorithm SHA256 $h
```

The live comparison uses the stock atmosphere with E2’s set lighting enabled in both arms, matching the fixture comparison. The live stock and native water checks remain owner-operated. I ran the no-game fixture. The production water shader compiled. Its native Warcraft draw still needs a live capture. The mountain thread’s final set and actor also remain outside this fixture.

```powershell
$cfg = 'AutoTest/artifacts/rt_stage_s/parity-control/2700A/cfg/config_000.json'
python -B $tool live "$p-live-e2" --config $cfg --host "AutoTest/artifacts/rt_stage_e2/host/$exe"
python -B $tool live "$p-live-t" --config $cfg --host $h
python -B AutoTest/rt_stage_a_summary.py pictures "$t/$p-live-e2/capture" "$t/$p-live-t/capture"
python -B $tool live "$p-live-water" --config "$t/east-final/+2.5-k0.5/config_000.json" --host $h
```
