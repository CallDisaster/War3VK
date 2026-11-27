S 阶段的光谱晨曦已构建并冻结。默认仍为原天空；四帧、八张 A/M 视图与 E2 逐像素相同。
太阳在 −6° 时，海平面水平照度为 4.45 lx，海拔 3.58 km 为 5.76 lx；离线参考分别为 4.48 和 5.91 lx。
300 DU 臭氧使山顶天顶呈深蓝色。增加平流层气溶胶后，−4° 的向阳天空出现了可测的紫光带。
默认 21 波长相对 41 波长的最差穹顶亮度误差为 0.328%。太阳移动时，主相机和照明参考点合计更新约 1.49 ms GPU。
七个太阳高度的原版、固定曝光和半适应对照已出图。正高度的亮云洞仍会在 8 位链路中截断。
13 项测试通过，重建无工作，四次同步验证通过。游戏内对照留给你运行；Prague 参考辐亮度仍待提供。[七组对照图](<E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_s/east-final/owner-preview.jpg>)

## Delivery

Set `atmosphere.model` to `"spectral"` in a cinematic look or timeline. The frozen x64 host is **11,108,352 bytes**, SHA-256 **`31b0bb9013256ef4c680d9e44bbe7a02c9eae4916bb7cea2472ea10f5b935bfb`**. I verified that the build-tree executable and frozen copy match. The stage artifacts occupy **237 MiB**. [Frozen host](<E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_s/host/warvk-d3d9-host-dev.exe>) · [Checksum](<E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_s/host/READY.txt>) · [Authoring guide](<E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/tools/render_host/dxvk_core/nextgen/spectral_atmosphere.md>)

The interrupted run had incomplete capture directories. I used fresh output directories, rebuilt the shader variants, and ran the final measurements against the rebuilt binary. The film's existing default `SUN_V2` timeline already ends at +2.50°. I read that track and made the comparison stills in the fixture. No film files were edited.

## Atmosphere and shared light

The solver uses a spherical Earth of radius 6,371 km, a 100 km atmosphere and geometric Earth shadow. Observer height in km is `baseAltitudeKm + (world.z − seaLevelZ) × worldToKmScale`. These keys default to 0.1, 0 and 0.001. The film uses 1.2 km and 0.0012 km per world unit. For a clear solar path, `Tλ = exp(−Σ βᵢλ Cᵢ)`, where each column `Cᵢ` integrates a vertical density profile along the curved-Earth ray. A ground intersection blocks the beam. There is no refraction.

| Author controls under `atmosphere` | Defaults and interpretation |
|---|---|
| `molecularDensity`, `rayleighHeightKm` | 1 and 8 km. Rayleigh scattering varies as λ⁻⁴. |
| `ozoneDU`, `ozonePeakKm`, `ozoneHalfWidthKm` | 300 DU, 25 km, 15 km. A column-normalized triangular profile uses Bruneton's wavelength-dependent Chappuis absorption. |
| `visibilityKm`, `aerosolHeightKm`, `angstromExponent`, `aerosolAlbedo`, `aerosolG` | 82.13 km, 2 km, 1.3, 0.95, 0.75. The 550 nm aerosol extinction is the nonnegative remainder of 3.912/V after molecular extinction and `backgroundAerosolPerKm` (default 0). The summit comparison uses 73.05 km to match the supplied atmosphere. |
| `stratosphericAOD`, `stratosphericHeightKm`, `stratosphericWidthKm` | 0.005 at 550 nm, 20 km centre, 4 km Gaussian standard deviation. `stratosphericAngstrom`, `stratosphericAlbedo` and `stratosphericG` default to 1.2, 1 and 0.7. |
| `groundAltitudeKm`, `groundAlbedo` | 0 km and 0.8. Direct Lambertian ground return enters the isotropic multiple-scattering calculation. Raising this boundary raises the opaque horizon in every direction. |
| `spectralSamples`, `nightFloorCdM2`, `exposureEV100`, `measure` | 21, 0, 10, false. The 21/41 selector switches at its timeline key. Exposure applies `1/(1.2 × 2^EV100)`. |

The solver integrates solar spectral irradiance and CIE colour-matching functions over 380–780 nm. XYZ Y is in **cd/m²**. The disc, RT primary and bounce light, raster materials, cloud lighting and cinematic water sample the same transmitted solar beam. The beam also carries the opaque boundary used to compute it. The camera and fixed lighting reference share the medium tables. Each has its own directional sky and finite-distance in-scatter and extinction tables, which stage T can sample along a mist ray. Cloud density and the two cloud decks retain the film's shapes. Their spectral variants use the transmitted beam, droplet phase, density shadows and a sky mean for diffuse incident light.

The spectral path removes the stock solar rings, sky colour patches and far silhouette recolouring. The authored stars, moon and hearth remain. `lighting.keyTint` and `lighting.fillTint` remain explicit gels. The numerical sky checks below are ungraded.

## Photometric and sampling checks

Each lux cell gives **GPU / supplied offline model**. Sea level uses the reference's 2 m observer. I ran the supplied equations again at 3.58 km with both lower boundaries because the original summit panels use 3.00 km. The last two columns compare the production 20 nm spacing with a 10 nm run of the same GPU solver at 3.58 km. They cover the upper hemisphere with solid-angle weighting. [All 30 comparisons, including zenith and dense results](<E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_s/measured/summary.json>) · [Independent 3.58 km calculations](<E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_s/author-358/reference.json>)

| Sun | Sea level, lx | 3.58 km, sea boundary, lx | 3.58 km, 2.85 km deck, lx | Mean / p95 Δu′v′ | Relative absolute Y error |
|---:|---:|---:|---:|---:|---:|
| −6° | 4.45 / 4.48 | 5.76 / 5.91 | 5.62 / 5.76 | .00125 / .00143 | 0.257% |
| −4° | 41.73 / 41.92 | 54.64 / 55.33 | 53.67 / 54.34 | .00111 / .00119 | 0.246% |
| −2° | 245.20 / 246.13 | 316.86 / 319.13 | 311.34 / 313.53 | .00095 / .00103 | 0.213% |
| 0° | 787.64 / 789.88 | 1,006.51 / 1,013.72 | 988.04 / 995.04 | .00084 / .00093 | 0.155% |
| +2° | 1,761.73 / 1,765.51 | 2,587.47 / 2,602.50 | 2,554.32 / 2,569.21 | .00082 / .00093 | 0.134% |
| +4° | 3,221.92 / 3,228.17 | 5,284.84 / 5,307.89 | 5,251.45 / 5,274.65 | .00084 / .00095 | 0.120% |

Across all five atmospheres and six elevations, the largest 21-versus-41 p95 chromaticity difference was **0.001434 Δu′v′**. The largest relative absolute Y error was **0.328%**. The largest horizontal illuminance difference against the independent calculation was **2.60%** rounded up.

- **Ozone.** At −6° the 3.58 km zenith was xy **(0.2264, 0.2117)** and 0.742 cd/m². The independent result was (0.2253, 0.2124) and 0.746 cd/m². Removing ozone moved it to (0.2951, 0.3050) and increased horizontal illuminance from 5.76 to 12.98 lx. Sea-level zenith was (0.2363, 0.2269). With the 300 DU summit atmosphere, I also measured 0.00854 lx at −12° and 111,647 lx at +60°. [Intervention receipts](<E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_s/controls-final/controls.json>)
- **Purple light.** At sun −4°, looking 35° above the sunward horizon, raising stratospheric AOD from 0.005 to 0.060 changed linear RGB normalized to green from **0.96 : 1 : 1.88** to **1.74 : 1 : 1.66**. The upper band goes from blue to purple at identical exposure. Other parts of the background dome already contain some violet. [Same-exposure sulfate pair](<E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_s/measured/sulfate.jpg>)

## Film pictures and exposure

I held the east-facing frame-2700 camera, clouds, set, hearth and grade constant and varied solar elevation. The left column uses the frozen E2 stock host. The middle column uses locked **EV100 14**. The right uses `14 + ½ log₂(Llog / Llog at 0°)`. I chose that anchor after EV10 and EV12 clipped 68.38% and 19.81% of pre-grade pixels at +2.5°. All 21 source PNGs are 1902×963. [Seven-angle comparison, 494,289-byte JPEG](<E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_s/east-final/owner-preview.jpg>) · [Original spectral stills](<E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_s/east-final>) · [Original stock stills](<E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_s/stock-control>)

| Sun | Fixed-EV frame log mean, cd/m² | Half-adapted EV100 | Pre-grade pixels with a clipped channel, fixed / half |
|---:|---:|---:|---:|
| −6° | 0.096 | 8.17 | 0.02% / 1.61% |
| −4° | 2.062 | 10.38 | 0.02% / 0.30% |
| −2° | 29.406 | 12.30 | 0.02% / 0.02% |
| −1° | 102.261 | 13.20 | 0.05% / 0.96% |
| 0° | 309.875 | 14.00 | 1.84% / 1.84% |
| +1° | 614.970 | 14.49 | 4.04% / 2.68% |
| +2.5° | 1,159.485 | 14.95 | 6.36% / 3.23% |

With `measure=true`, each capture writes `spectral.jsonl`. `horizontal_lux` integrates the **clear** dome plus the horizontal centre-direction solar beam. `frame_log_mean_cd_m2` meters a 320×180 grid with sky, disc and clouds before display clipping on clear-depth pixels. Surface samples inherit the 8-bit bridge. `pregrade_log_mean_cd_m2` meters the actual full pre-grade image and records its black and clipped fractions. At −6° and locked EV14, 49.88% of those pixels were black, so the log mean there is exposure-sensitive. The hearth and stars retain their authored renderer units. [Per-angle exposures](<E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_s/east-final/exposures.json>)

## Cost and validation

On the RTX 4060 Ti, one clear-camera cold LUT build totaled **1.77 ms at 21 wavelengths** and **2.82 ms at 41**. With the medium cached and the sun moving, the sums of median pass times were **0.792 ms** and **1.431 ms**.

| GPU pass, ms | 21 wavelengths | 41 wavelengths |
|---|---:|---:|
| Cold optical columns | 0.144 | 0.144 |
| Cold multiple scattering and solar beam combined | 0.920 | 1.390 |
| Changing sun, directional sky | 0.515 | 0.929 |
| Changing sun, finite-distance aerial tables | 0.260 | 0.479 |
| Changing sun, XYZ resolve and cloud ambient | 0.016 | 0.023 |

The 21-band cold solar pass had zero separation between its boundary timestamps, so I report it with multiple scattering. In the real four-frame take, the three changing-sun frames updated both the camera and fixed reference for a median **1.49 ms A / 1.48 ms B**. Median whole-frame GPU time was **1.707 s A / 0.600 s B**, and wall time was **1.807 s / 0.722 s**. Across the seven separately launched locked-exposure stills, wall time ranged from **1.822 to 2.577 s**. Some stills exceed the two-second target. The A-view RT lighting dispatch alone took a median 1.419 s on the moving sequence. [Main timing](<E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_s/controls-final/A/run/capture/rt_film_timing.jsonl>) · [Reflection timing](<E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_s/controls-final/B/run/capture/rt_film_timing.jsonl>)

The final rebuild reported `ninja: no work to do.` All **13 tests passed**. With spectral sky off, **zero pixels differed** from frozen E2 on frames 1900, 2700, 3053 and 3480 in both A and M. Synchronisation validation loaded for the physical clear-sky sweep, the 0° east film frame, the reflected film sequence and the raised-boundary test. Those runs produced no VUID or SYNC-HAZARD. [Test log](<E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_s/tests.log>) · [Eight parity receipts](<E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_s/off-final/parity.json>)

The raised-boundary test caught a defect during this turn. The earlier host reported disc fractions **1, 1, 1, 1** and retained a dark beam after returning to the original atmosphere. The final host uses the beam's boundary for RT disc eligibility and rebinds the descriptor when the beam image changes. It reported **1, 0, 0, 1**, with identical first and last RGB. [Failing run](<E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_s/legacy-boundary/boundary.json>) · [Passing run](<E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_s/boundary/boundary.json>)

## Reproduction

Run from the repository root in PowerShell. Use a fresh tag per repetition. The wrappers handle the build and GPU locks and check `PAUSE_HEAVY`.

```powershell
$s = (Resolve-Path AutoTest/artifacts/rt_stage_s).Path
$h = "$s/host/warvk-d3d9-host-dev.exe"
$e2 = (Resolve-Path AutoTest/artifacts/rt_stage_e2/host/warvk-d3d9-host-dev.exe).Path
$tag = "cv-s1"

python -B AutoTest/rt_stage_s.py build
python -B AutoTest/rt_stage_s.py tests
Get-FileHash $h -Algorithm SHA256
python -B AutoTest/rt_stage_s.py parity-base "$tag-e2"
python -B AutoTest/rt_stage_s.py parity "$tag-off" --baseline "$tag-e2" --host $h
```

The following block is the **owner-operated live stock comparison**. I ran the no-game fixture and did not launch Warcraft.

```powershell
$cfg = "$s/$tag-e2/2700A/cfg/config_000.json"
python -B AutoTest/rt_stage_s.py live "$tag-live-e2" --config $cfg --host $e2
python -B AutoTest/rt_stage_s.py live "$tag-live-s" --config $cfg --host $h
python -B AutoTest/rt_stage_a_summary.py pictures "$s/$tag-live-e2/capture" "$s/$tag-live-s/capture"
```

Reproduce the physical measurements and pictures in this order. The last command writes `$s/$tag-east/owner-preview.jpg`.

```powershell
python -B AutoTest/rt_stage_s.py reference "$tag-author"
python -B AutoTest/rt_stage_s.py series "$tag-atm" --host $h
python -B AutoTest/rt_stage_s_analysis.py "$tag-atm" --reference "$tag-author"
python -B AutoTest/rt_stage_s.py boundary "$tag-boundary" --host $h
python -B AutoTest/rt_stage_s.py controls "$tag-controls" --host $h
python -B AutoTest/rt_stage_s.py stock "$tag-stock"
python -B AutoTest/rt_stage_s.py film "$tag-east" --baseline "$tag-stock" --ev100 14 --host $h
```

## Remaining limits

The adapted east view has an orange band and dark land before sunrise. At +2.5° the opening below the disc is pale gold and loses detail. Overhead cloud hides most of the blue zenith in this take. The cloud solver uses a mean diffuse incident sky and a density-shadow approximation. Multiple scattering uses an isotropic closure. Near a geometric sunrise, omitted refraction can shift the apparent first-light time.

**Prague and live acceptance remain open.** The supplied offline equations support the magnitude and colour checks above. Independent Prague directional radiance, zenith chromaticity and illuminance at matched parameters are still pending. The fixture exercises the reflected set and shared sky lighting. Native Warcraft water and a live stock frame still require the owner's run.
