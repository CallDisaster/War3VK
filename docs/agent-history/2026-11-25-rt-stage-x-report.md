Sonne 的山顶夜空已经接入冻结的 x64 宿主。朝东看时，北在左边。旧镜像模式的八张画面逐像素相同。
实测 18 颗具名亮星，最大位置误差 0.0066°。4,138 次独立孔径测光得到斜率 −0.399985，理论值为 −0.4。
银河暗裂、天鹅座与人马座的 Hα 发射来自实测星图。Stage E 山湖和原生水面都能映出银河。
564 帧高转速测试发现一次真实的明暗脉冲。太阳在 −14.74° 时，相邻两帧平均亮度跳了 5.26 级，当时曝光只变了 0.00445 EV。
牛郎星经过云海照明积分的一个采样点，时间与闪亮吻合。工作树已给照明加上角度预滤波；Windows 沙箱启动器缺失，修订未能构建或复测。影片运动验收仍未通过。
1902×963 下，更新星空环境图用时 1.02 ms GPU，整个天空阶段 2.35 ms。17 项既有测试和 2 项新测试通过。
实测使用无游戏宿主。公开预览只含 Sonne 的画面，私人参考照片留在原位置。

# Sonne — Stage X

**Frozen host for the stills and all GPU results** `AutoTest/artifacts/rt_stage_x/host/warvk-d3d9-host-dev.exe`  
**SHA-256** `b0399b2d8aba215e5bef6cd15c78a5f388544ab36cf4c0a434d9408e033e8b11`

The **564-frame motion check failed** on this executable. The working tree contains a subsequent angular-filtering change. The Windows sandbox setup helper became unavailable before that change could compile. No executable contains the tested results of that correction. The frozen executable remains available for reviewing orientation, stills, photometry and reflections.

All evidence paths below are relative to `AutoTest/artifacts/rt_stage_x/`. The file `final-wide/private-panorama.html` opens the private original beside the five-camera summit panorama on this machine. `final-views/private-comparison.html` does the same for the single required southern camera. Both viewers reference the original in place. `owner-preview.jpg` is a 1440×931 local review sheet made solely from the rendered panorama, summit camera and tarn.

## Pictures and film configuration

| Open | What it shows |
|---|---|
| `final-wide/summit-panorama.jpg` | Cygnus on the left, the Great Rift overhead, Sagittarius and the core on the right. Five rectilinear exposures from one pupil, reprojected onto a 204° panorama. |
| `final-views/south-18/capture/frame_000001.png` | Single summit eye (−2194, 1152, 2100), compass bearing 180°, pitch +20°, vertical FOV 88°, LST 17.60 h. In the film world this direction is −Y. |
| `final-views/twilight.jpg` | East and south at −18°, −15°, −12°, −9° and −6°. Each cell has its full-size source PNG beside its config. |
| `final-motion/twilight.mp4`, `final-motion/strip.jpg`, `final-motion/exposure-series.json` | 24 fps sweep from −21° through −6°, including the full astronomical-night hold. |
| `final-views/tarn/capture/frame_000001.png`, `final-views/tarn-control.jpg` | The actual Stage E glTF lake, viewed southward from its north shore. The control rotates LST by 6 h. |
| `final-water/native-water.jpg` | A native fixed-function draw over a black bed through WaterInPlace. |
| `final-camera/D2-Blender.jpg`, `final-figures/capture/frame_000001.png` | The unflipped D2 side-by-side and the SVS constellation overlay. |
| `final-film16/capture/frame_000001.png` | The 16K rather than 8K source atlas rendered at camera resolution. |

For the ordinary film wrapper, set `gl.HOST_EXE` to the frozen executable and put `atmosphere.model="spectral"`, `stars.model="catalog"`, `stars.photographicExposure=true` and `stars.atlas="D:/Video/GurreLieder_Cinema/sky_data/converted/sonne-8192.atlas"` into the generated config. The 16K atlas has the same interface. The host also accepts `WARVK_STAR_ATLAS` if the JSON omits the path. The probe filters the parent environment, so pass that variable explicitly with its `--env` option when using it instead of the JSON path. The film's `GURRE_SUN=v3` and `GURRE_STARS=catalog` provide the time and orientation through `shots.py`. The photographic keys and atlas path still need to reach the generated look.

## X0 — Geographic camera and winding

The sign of D3D view Z still comes from the incoming projection. The director constructs geographic screen right independently of that sign and applies roll afterward. A positive-view-Z east-facing camera projects +Y to the left. The glTF pass already handles mirrored placements. The host now includes the camera determinant in its winding decision. Fixed-function game geometry consumes the reversed front face in the prepared rasterizer state. Screen-space draws can restore the original front face even when the native state delta is empty. Shadow maps keep their light-space winding. The small D2 disc probe retains its existing local sample convention.

The three Stage V markers yielded five visible marker/view pairs under each input projection. Worst centroid residual was **0.0513 px**. With the two one-sided cull modes, both mirror settings gave **0** and **1,012** marker pixels respectively. The Blender comparison at 14.54 s places the tall summit left of the figure and the separate range on the right. Both raised arms agree in orientation. The scene, pose and material rendering differ from the Blender preview, so this is a directional visual check. Both A and M at 1900, 2700, 3053 and 3480 had **zero differing pixels** against the frozen U captures used by V with procedural stars and `camera.legacyMirror=true`.

## X1 and X2 — Sources, flux and orientation

| Data | Use and credit |
|---|---|
| SVS Deep Star Maps 2020, `milkyway`, `hiptyc` and constellation figures | NASA/Goddard Scientific Visualization Studio, Ernie Wright. Underlying data include Hipparcos-2, Tycho-2, Gaia DR2 (ESA/Gaia/DPAC) and UCAC3. [SVS 4851](https://svs.gsfc.nasa.gov/4851/) |
| BSC5, HR order | Hoffleit & Warren, Yale Bright Star Catalogue, 5th revised edition. Harvard–Smithsonian Center for Astrophysics Telescope Data Center binary. [Harvard TDC](http://tdc-www.harvard.edu/catalogs/bsc5.html) |
| Full-sky H-alpha template | Douglas P. Finkbeiner, ApJS 146, 407 (2003), distributed by NASA LAMBDA. [Publication](https://doi.org/10.1086/374411) |
| 三嗯措 panorama | Private composition reference supplied by the owner. The delivered pictures contain only renderer output. |

I converted and loaded both **8192×4096** and **16384×8192** maps. The base RGBA16F files occupy 256 MiB and 1,024 MiB plus 16-byte headers. Each sibling set also has 8 MiB of figure data, 291,084 bytes of stellar records and a calibration JSON. Total converted payload across both resolutions is **1,360,085,819 bytes**. The data stays on D:. The table above records the credits for packaging.

Of 9,110 Harvard records, **9,096 have positions**. The host applies the two proper-motion components to the observation year, then uses precession, local mean sidereal time, observer latitude and geographic north to orient the sky. The file has only two spectral-class characters and a V magnitude. Individual colours therefore use approximate intrinsic B−V inferred from spectral class, a Ballesteros temperature, a Planck spectrum and CIE integration. The bright-star flux is **2.54 × 10⁻⁶ × 10^(−0.4 V) lx**. The fragment integrates a Gaussian of default σ = 0.32 raster pixels with the pixel's own solid angle. It reconstructs the direction from the intersection of two camera projection planes to avoid loss of angular precision at a large farZ. The atmosphere's spectral solar LUT supplies an effective RGB transmittance along the ray.

I calibrated **3,195 isolated, unclipped HipTyc apertures** at native resolution, accounting for solid angle. The common map conversion is **0.10490746 cd/m² per SVS unit** in linear photopic Y. The raw SVS magnitude slope is **−0.51861**, with **0.04687 dex** scatter about its fit. Thus one scalar fixes a zero point and leaves a magnitude-dependent residual for the faint population. Every BSC position has its native footprint removed from HipTyc before downsampling. This can also take out an unresolved neighbour. Bright catalogue flux is independent of the source map's clipping.

**Rendered test.** Four cameras at 1400×760, each paired with an otherwise identical capture with the BSC point layer disabled. I subtracted the GPU linear frame, measured the apertures and removed the model's own line-of-sight extinction. Across **4,138 isolated apertures**, including repeat observations in overlapping views, the observed log-flux slope was **−0.3999848 per magnitude**, residual scatter **0.0007031 dex** and median measured/expected flux **0.999957**. The named-star check also admits bright close pairs as position controls. The independent solution uses forward spherical precession and a horizontal spherical triangle. The renderer instead transforms directions back into J2000. All azimuths below are compass bearings east of true north. Error is angular separation on the sphere.

| Star | Predicted az / alt, ° | Measured az / alt, ° | Separation, ° |
|---|---:|---:|---:|
| Vega | 50.267 / 74.183 | 50.257 / 74.182 | 0.00288 |
| Deneb el Okab (Epsilon Aquilae) | 121.755 / 65.583 | 121.766 / 65.584 | 0.00469 |
| Altair | 115.840 / 51.950 | 115.845 / 51.952 | 0.00369 |
| Sadr | 60.963 / 54.362 | 60.964 / 54.365 | 0.00306 |
| Deneb | 53.319 / 50.373 | 53.318 / 50.368 | 0.00434 |
| Acrab | 205.995 / 36.132 | 205.996 / 36.129 | 0.00290 |
| Antares | 196.985 / 31.831 | 196.983 / 31.828 | 0.00307 |
| Shaula | 180.005 / 23.280 | 180.010 / 23.280 | 0.00415 |
| Kaus Australis | 168.525 / 24.929 | 168.522 / 24.927 | 0.00377 |
| Nunki | 158.686 / 30.826 | 158.684 / 30.830 | 0.00407 |
| Dubhe | 329.356 / 22.360 | 329.356 / 22.359 | 0.00104 |
| Alioth | 319.787 / 35.115 | 319.788 / 35.117 | 0.00180 |
| Spica | 245.455 / 17.506 | 245.452 / 17.506 | 0.00362 |
| Arcturus | 268.521 / 43.906 | 268.523 / 43.909 | 0.00340 |
| Kochab | 346.148 / 40.901 | 346.147 / 40.905 | 0.00425 |
| Alphecca | 270.893 / 63.532 | 270.893 / 63.530 | 0.00184 |
| Polaris | 0.437 / 29.100 | 0.443 / 29.104 | 0.00657 |
| Eltanin | 8.987 / 67.740 | 8.984 / 67.739 | 0.00110 |

At latitude 29.6°, LST 17.59 h and epoch 2026, I independently obtain **176.96° / 31.39°** for the Galactic centre. Antares, Altair and Deneb have the altitudes requested in the brief. The composition at 17.60 h and solar elevation −18° is a test pose. The corrected film clock places astronomical-night end at 17.20 h around **3 April**, with north at **82.956°** in world coordinates and epoch **2026.25**. Those exact keys and the +X-toward-+Y convention are supported. LST interpolation wraps across midnight.

## X3 and X4 — Emission and the night exposure

The FITS header says **NESTED**, Nside 512, Galactic coordinates and Rayleigh units. The conversion rotates J2000 directions into Galactic coordinates and decodes nested pixel indices. The 8K atlas contains **350.5 R** at the chosen NGC 7000 coordinate, **7,096 R** at M8, **2,322 R** at M20 and **186.625 R** at sigma Sco. Coordinates and sampling are in `halpha.json`. I use 656.3 nm. One Rayleigh gives 10¹⁰/(4π) photons m⁻² s⁻¹ sr⁻¹. Photon energy, the photopic response and the XYZ → linear sRGB matrix convert the lines into the same units as the sky.

Default intrinsic zenith intensities are **200 R at 557.7 nm**, **45 R at 630.0 nm** and **45 R at 589 nm**. The neutral continuum defaults to **0.000035 cd/m²**. In total these give approximately **0.0000820 cd/m²**, or **22.80 visual mag/arcsec²**, above extinction, for airglow alone. These are representative variable dark-site values. Green, sodium and continuum use a 95 km shell and red oxygen uses a 250 km shell. The line-of-sight enhancement is the van Rhijn factor 1/√(1−[((R+h)/(R+H))²(1−sin²e)]). Limb occultation and attenuation come from the atmosphere. [Leinert et al., the diffuse night sky brightness reference](https://doi.org/10.1051/aas:1998105)

The **photographic example** uses EV100 −7.2 up to −15°, H-alpha gain 24, celestial saturation 1.35, contrast 1.12, 600/120/110 R in green/red/sodium and a continuum of 0.000020 cd/m². These are explicit author choices. Physical gains default to one. The example makes pink emission visible without repainting its spatial distribution. Stage T uses the film's anchor 12 and adaptation 0.5. A cubic smoothstep blends EV to the Stage T law by −6°. In this look the mid-twilight film gets darker as the photographic exposure closes. The author controls that transition with its endpoints and EV. The sky model's atmosphere-only illuminance still drives the dawn exposure.

| Sun, ° | Captured EV100 | Atmosphere-only horizontal lx | Southern pre-grade log mean, cd/m² |
|---:|---:|---:|---:|
| -18 | -7.20000 | 0.00098312 | 0.00061952 |
| -15 | -7.20000 | 0.0010870 | 0.00065085 |
| -12 | -4.40172 | 0.0087401 | 0.0021962 |
| -9 | 2.44240 | 0.19073 | 0.043531 |
| -6 | 8.28127 | 5.8065 | 1.3396 |

I rendered **564 consecutive samples at 24 fps** in fresh chunks, sweeping −21° to −6° and rotating the stellar sky at **0.64° per film second**. The largest adjacent exposure change was **0.06829 EV** and the largest adjacent whole-image mean luma change was **5.259 levels** on the 8-bit scale. The series includes both blend endpoints and the chunk boundaries.

### Where the motion check fails

At sample 234 the southern frame averaged 127.48 luma levels. Sample 235 rose to 132.74 at a solar elevation of −14.7389° and sample 236 reached 135.75. The entire EV change from 234 to 235 was 0.00445 stops. The images and exposure trace are in `final-motion/`.

The real-scale cloud-sea irradiance shader integrates 48 × 24 directions at the finest level of a 4096 × 2048 stellar dome. A narrow stellar PSF can pass directly over one tap. I projected HR 7557 (Altair) into that same grid. At sample 231 it was 1.20 texels across and 1.70 below the nearest tap. At sample 235 its horizontal offset was nearly zero and its vertical offset was −0.76 texel. At the brightness peak it lay within 0.31 and 0.52 texel on the two axes. The measured pixel series and the independent angular calculation are in `pulse.json`. The proximity score is a CPU estimate. The isolated GPU comparison with the point-source layer disabled is outstanding.

The subsequent source change generates six successively filtered levels of the floating-point dome. Diffuse integrations, including the cloud-sea pass and the glTF diffuse taps, use the 64×32 view. The 512×256 RT environment capture uses the matching level. The observer and sharp mirror still use the full-resolution dome. The added levels require about 42.7 MiB at RGBA32F before allocator overhead. Their frame time, synchronization, stability and effect on the rendered result are unmeasured.

`rt_stage_x_pulse.py` replays samples 192–239 with identical clouds and exposure, toggles BSC point sources, and compares the two frame-to-frame mean-luma traces. The proposed limit is one luma level for the point-source contribution. A passing focused comparison plus a new full 564-frame sweep is needed to close X4.

## X5 — Reflections and visual limits

A 4096×2048 floating-point horizontal map supplies the spectral glTF mirror, native water, cloud illumination and the RT environment capture. The main sky resolves the bright stars against the actual screen footprint. Stars reflected by a material inherit the angular resolution of the environment map. The native wave phase uses the absolute film sample time on this path. At fixed geometry, camera and time, rotating LST changed **46,794 of 46,800** pixels in the measured native-water rectangle. The mean maximum-channel difference was **59.89 levels**. Repeating the first hour yielded **zero differing pixels** across the full frame. The fixture rejects a native draw that falls back to the stock shader.

The Milky Way structure, pink emissions and reflected core are visible in the output. The smooth shells produce a weak greenish-to-orange horizon band. The real site's patchy airglow, snow lighting, and the blue/yellow reflection nebulae near rho Ophiuchi are absent. A registered, independently calibrated broadband dust map with its stellar continuum removed would supply that last component. H-beta, atmospheric refraction, aberration and nutation are omitted. Per-source extinction is an RGB effective transmittance, and inferred stellar colours carry uncertainty for giants, reddened stars and ambiguous spectral types.

## Cost and verification

This is a **1902×963** southern Stage E fixture capture with 8K sky data and the set's spectral raster path. Ten changing-sun exposures, three warmup frames, medians of the last eight recorded views. Inclusive rows overlap. The separate RT-enabled validation ran the same catalogue through the set-lighting consumers.

| Pass | GPU median, ms | CPU median, ms |
|---|---:|---:|
| `frame` | 26.8319 | 224.9590 |
| `camera_color` | 20.5414 | 0.5112 |
| `mask_depth` | 0.1219 | 0.0167 |
| `cascade_map` | 0.0000 | 0.0003 |
| `cascade_receiver` | 0.1121 | 0.0207 |
| `sky` | 2.3496 | 0.1435 |
| `clouds` | 1.5181 | 0.0431 |
| `grade` | 0.1809 | 0.0327 |
| `readback_copy` | 0.7414 | 0.0070 |
| `readback_wait` | — | 27.3440 |
| `png_encode_write` | — | 185.1034 |
| `png_publish_manifest` | — | 3.4420 |
| `set_inclusive` | 20.7626 | 2.5992 |
| `png_encode` | — | 182.4155 |
| `png_file_stream` | — | 2.8711 |
| `spectral_view` | 0.4321 | 0.0683 |
| `spectral_aerial` | 0.2115 | 0.0059 |
| `spectral_resolve` | 0.0097 | 0.0053 |
| `spectral_ambient` | 0.0174 | 0.0043 |
| `catalog_dome` | 1.0204 | 0.0146 |

The median saved-view interval was **225.15 ms**. Both sizes fit on the tested RTX 4060 Ti. The last measured allocator-used values were **2,601,570,560 B** for the 8K timing run and **3,705,274,368 B** for the 16K still, including the set and other host resources. These are whole-host measurements from two different runs. GPU mip levels add about one third of the source atlas size.

The rebuild for the frozen executable reported `ninja: no work to do`. All **19 Meson targets** passed, comprising 17 earlier targets, one geographic-camera/timeline test and one independent HEALPix-centre/colour test. Swapping the longitude axes in memory caused the HEALPix test to fail. The two one-sided marker controls expose an omitted or double winding reversal. The Vulkan loader inserted the Khronos layer with synchronization validation enabled on both `final-validation` and `final-validation-rt`; each log had **zero VUIDs and zero SYNC-HAZARDs**. Game integration has source coverage and fixture coverage. Live Warcraft verification remains with the film operator.

After the motion diagnosis, each attempt to launch the locked build failed before Python or Ninja started. The local orchestrator reported `orchestrator_helper_launch_failed` for `codex-windows-sandbox-setup.exe`, with `program not found`. `PAUSE_HEAVY` was absent at the final check. The later filter, converter interruption assertion and optional native-water validation have no new run receipt. The two synchronization-clean logs and 19 test passes above apply to the frozen host.

## Files

| Location | Change |
|---|---|
| `tools/render_host/dxvk_core/d3d9_backend.{cpp,h}`, `water_in_place.cpp`, `d3d9_host_main.cpp` | Native winding at replay, deterministic catalogue-mode water time and water fixture entry. |
| `nextgen/cinematic_director.cpp`, `nextgen/nextgen_config.{cpp,h}`, `nextgen/cinematic_config.schema.json` | Camera axes, wrapped orientations, validated look/timeline keys, UTF-8 asset resolution and per-process atlas option. |
| `nextgen/catalog_sky.{cpp,h,md}`, `nextgen/sky_atmosphere_pass.{cpp,h}`, `nextgen/cinema_gpu.{cpp,h}` | Converted map/point loading, epoch binning, shared dome, texture bindings and camera/lighting integration. The Markdown file is the author key reference. |
| `nextgen/nextgen_runtime.cpp`, `nextgen/volumetric_clouds_pass.cpp`, `nextgen/cloud_trace.cpp`, `nextgen/generate_spectral_variant.py`, `nextgen/gltf_scene_pass.cpp` | Linear night precision, exposure, opt-in photometric readback and reference lighting consumers. The final two files add the unpublished split between diffuse and mirror bindings. |
| `rt/film_timers.{cpp,h}`, `rt/scene_fixture.cpp`, host `meson.build` | Dome timestamp, one-sided and native-water fixtures, variant and test builds. |
| `subprojects/war3fx/shaders/warvk_catalog.glsl`, `warvk_catalog_{dome,resolve,ambient,exposure}.comp`, `warvk_catalog_composite.frag` | Catalogue evaluation and new spectral variants. |
| `AutoTest/rt_stage_x.py`, `rt_stage_x_{convert,astrometry,camera,water,views,sequence,receipt,pulse}.py`, `test_rt_stage_x_camera.cpp`, `test_rt_stage_x_data.py` | Local conversion, closure tests, fixture recipes, measurement and review tooling. |

Host paths in the table are relative to `tools/render_host/dxvk_core/`. All changes are on the host/fixture side. The product x86 code, f8 front and wire have no Stage X changes.

## Reproduction, in order

Run in PowerShell from the repository root. The build wrapper takes the build lease and uses BelowNormal priority with `ninja -j2`. GPU wrappers check `PAUSE_HEAVY` and take the game lease for each launch. Use a fresh prefix for each sweep. The converter reads the downloaded originals from D: and publishes its siblings to `sky_data/converted/`.

```powershell
python -I AutoTest/rt_stage_x_convert.py --width 8192
python -I AutoTest/rt_stage_x_convert.py --width 16384
python AutoTest/rt_stage_x.py build
python AutoTest/rt_stage_x.py tests
$xHost = 'AutoTest/artifacts/rt_stage_x/host/warvk-d3d9-host-dev.exe'
Get-FileHash -Algorithm SHA256 -LiteralPath $xHost
python AutoTest/rt_stage_x_camera.py check-camera --host $xHost
python AutoTest/rt_stage_x_astrometry.py check-stars --host $xHost
python AutoTest/rt_stage_x_views.py parity check-parity --host $xHost
python AutoTest/rt_stage_x_views.py figures check-figures --host $xHost
python AutoTest/rt_stage_x_views.py stills check-views --host $xHost
python AutoTest/rt_stage_x_sequence.py panorama check-wide --host $xHost
python AutoTest/rt_stage_x_sequence.py ramp check-motion --host $xHost
python AutoTest/rt_stage_x_water.py check-water --host $xHost
python AutoTest/rt_stage_x_sequence.py cost check-cost --host $xHost
python AutoTest/rt_stage_x_views.py film16 check-film16 --host $xHost
python AutoTest/rt_stage_x_views.py validation check-validation --host $xHost
python AutoTest/rt_stage_x_views.py validation-rt check-validation-rt --host $xHost
python AutoTest/rt_stage_x_receipt.py check
```

The cameras and captures above use the frozen binary. The `build` and `tests` commands operate on the *current* source. For the outstanding angular-filter verification, continue with the following commands. The first comparison on the frozen host is a negative control. Its outcome has yet to be measured. Run the candidate under a different prefix to preserve the evidence.

```powershell
$candidate = 'build64_render_host_rt_20261123_a/tools/render_host/dxvk_core/warvk-d3d9-host-dev.exe'
python AutoTest/rt_stage_x_pulse.py check-control-pulse --host $xHost
python AutoTest/rt_stage_x_pulse.py check-filtered-pulse --host $candidate
python AutoTest/rt_stage_x_sequence.py ramp check-filtered-motion --host $candidate
python AutoTest/rt_stage_x_views.py parity check-filtered-parity --host $candidate
python AutoTest/rt_stage_x_views.py validation check-filtered-validation --host $candidate
python AutoTest/rt_stage_x_views.py validation-rt check-filtered-validation-rt --host $candidate
python AutoTest/rt_stage_x_water.py check-filtered-water --host $candidate --validation
python AutoTest/rt_stage_x_sequence.py cost check-filtered-cost --host $candidate
```

Read the candidate's motion series, inspect the film and confirm the tests and validation before using `python AutoTest/rt_stage_x.py freeze --destination host-filtered`. The measured executable under `host/` is preserved. The command to collate receipts and the optional new pulse and native-water validation commands are supplied for reproduction. They were not executed after the sandbox launcher failed.

The Stage X repository artifacts occupy 673,859,933 bytes, including development captures, linear aperture readbacks and the local review sheet. The converted data sits separately on D:.
