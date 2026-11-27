**山顶云海已在 Stage D 新场景上完成。** 40 游戏单位/米，沿用半适应曝光，锚点 EV100 为 12.0。
总览中原先露出的平坦山脚已被云海遮住，近处能看见成簇的云顶，远处连续过渡到弯曲的地平线。[五组前后对照](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_u/pictures/summit-before-after.jpg)
水潭上方的测试视点距云顶 86 米，理论切线距离 33.11 公里；关闭稀薄雾滴时，GPU 测得最远云层光学中心为 34.68 公里。
东向三幅的云通道耗时 1.60–1.68 毫秒，总览 2.39 毫秒，分辨率 1902×963。旧片两组共 16 幅对照均逐像素一致。
旧片在太阳 −6°、−4°、−2° 时的白条来自上层云隙透出的亮天空。新路径消除了三组白条，保留了地平线的宽亮带。[旧片负太阳高度对照](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_u/pictures/old-set-upper-bank.jpg)

### Pictures and authoring

The left column is the frozen Stage T host. The right is the frozen Stage U host. Both used the same Stage D mountain manifest, cameras, exact scale of 0.000025 km per world unit, and illuminance exposure with `adaptationFraction=0.5` and `anchorEV100=12.0`. All 115 manifest, model and texture hashes matched at the end of the run. [Five summit views](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_u/pictures/summit-before-after.jpg) · [Summit at −6°, −4° and −2°](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_u/pictures/summit-negative.jpg) · [Native overview crop](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_u/pictures/overview-detail.jpg) · [1 km and 2 km cloud contours](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_u/pictures/billows-by-distance.jpg)

Enable `clouds.realScaleSea` with spectral atmosphere and clouds enabled. The switch defaults to false. The summit uses `baseZ=-3940`, `topZ=-1540` and coverage 0.84. Billow size defaults to 115 m, relief to 46 m and peak extinction to 0.22 m⁻¹. I used a 23 m scale height and 0.18 km⁻¹ extinction for the dilute droplets above the tops. The defaults are 12 m and 0.075 km⁻¹. The supplied override applies to the existing film look and preserves its time-varying density and wind. [Summit look override](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_u/film-look.json) · [Look keys, units and defaults](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/tools/render_host/dxvk_core/nextgen/spectral_atmosphere.md:65)

The old marcher faded out from 650 to 950 m at this scale. The new marcher intersects a spherical layer, terminates rays at the actual raster surface and lets sky rays travel beyond the mesh far plane. One world-anchored field supplies the near tops and broad distant banks. Fine relief fades continuously with distance. The camera, solar-disc probe and RT lighting panorama use the same cloud operator. It takes the transmitted solar beam, local Earth shadow, directional diffuse sky and HDR aerial transfer from the spectral path. [Cloud marcher](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/subprojects/war3fx/shaders/warvk_spectral_sea_march.glsl) · [Host selection and resource allocation](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/tools/render_host/dxvk_core/nextgen/volumetric_clouds_pass.cpp:55)

### What the GPU measured

Medians of three timed frames after three warm-up frames, in milliseconds. The cloud column covers the screen pass. The panorama and solar probe are timed separately. The 60 ms cloud target was met in every view. Whole-frame time increased in the overview despite the cheaper cloud pass.

| Camera | T clouds | U clouds | U panorama | U solar probe | T whole frame | U whole frame |
|---|---:|---:|---:|---:|---:|---:|
| East −6° | 3.91 | 1.91 | 0.27 | 0.09 | 161.33 | 164.21 |
| East −4° | 4.19 | 2.01 | 0.27 | 0.15 | 168.22 | 160.53 |
| East −2° | 4.01 | 1.60 | 0.27 | 0.23 | 186.04 | 178.00 |
| East 0° | 4.16 | 1.67 | 0.29 | 0.38 | 181.89 | 169.87 |
| East +2.5° | 5.01 | 1.68 | 0.27 | 0.13 | 188.75 | 190.00 |
| Overview +2.5° | 5.10 | 2.39 | 0.27 | 0.13 | 325.23 | 337.24 |
| Ending start +2.5° | 0.74 | 1.43 | 0.26 | 0.13 | 143.02 | 146.83 |

**Range bases.** I joined raster D32 to the cloud transmittance for geometry below the cloud base, 0.9–4.2 km from the camera. In the east view, 32,977 of 69,445 such pixels previously transmitted more than 1% of the background. In the overview, 71,620 of 72,141 did. Stage U brought both counts to zero. The maximum remaining transmission in either view was 0.100%. Applying the new coverage check to the disabled control fails on the exposed base. [Enabled measurements](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_u/geometry12/geometry.json) · [Disabled measurements](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_u/geometry12-before/geometry.json) · [Failure control](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_u/mutation-check.json)

**Horizon.** From 86 m above the nominal top the geometric tangent lies at −0.298°. In the dense-only GPU control, 50% transmission occurred at −0.309°. With the authored droplets, 10%, 50% and 90% occurred at −0.280°, −0.224° and −0.098°. That gives a 0.183° transition. The farthest opacity-weighted distance was 34.68 km for the dense body alone and 24.52 km with the fringe, which gives more weight to nearer droplets. The diagnostic excludes the clear-ray distance sentinel before reporting those ranges. At −2° the eastern disc previously visible through the missing deck is now obscured. This changes the timing of *visible* first light on the new set. [Measured horizon profiles](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_u/pictures/curved-horizon.png)

**White streaks.** I repeated the original old-set review at its brighter exposure. Removing the upper bank brought the reviewed band within 0.003–0.006 luma levels of clear sky. Removing the lower deck preserved the streaks. The old bright pixels were all as bright as or dimmer than their clear-sky counterparts. The upper layer now integrates a finite cloud bank with continuous unresolved optical depth and local spectral illumination. In the original 1902-pixel-wide band, compact bright pixels fell from **23,138 / 35,026 / 39,782 to 0 / 0 / 0** at −6° / −4° / −2°. Disabling the beam changed the new band by zero at −6° and −4°, and by at most 0.93 luma levels at −2°. [Upper-bank controls and metric](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_u/pictures/upper-bank.json)

**Compatibility.** The final build reported `no work to do`. All 15 Meson tests passed. With the new keys off, frames 1900, 2700, 3053 and 3480 in A and M matched the recorded E2 stock controls and the freshly rendered Stage T spectral controls. All 16 pairs had zero differing pixels. The ending-start fixture loaded the Khronos validation layer with synchronization validation and logged zero VUIDs or synchronization hazards. These are no-game fixture results. [Stock parity](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_u/stock-final/parity.json) · [Spectral parity](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_u/spectral-final/parity.json) · [Validation receipt](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_u/summit12-after/ending/status.json)

### Frozen host and reproduction

SHA-256 `2432913b4714db7bb732b657a55606861b038380442a92bfa6ed516d691cdd25`. The frozen executable matches the build tree. Stage U artifacts occupy approximately 615 MiB. [Frozen host](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_u/host/warvk-d3d9-host-dev.exe) · [Full pass timings](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_u/summit12-after/records.json)

Run from the repository root in PowerShell. The wrapper checks `PAUSE_HEAVY` and takes the corresponding build or GPU lock.

```powershell
$u = 'AutoTest/artifacts/rt_stage_u'
$s = 'AutoTest/rt_stage_u.py'
$h = "$u/host/warvk-d3d9-host-dev.exe"
$t = 'AutoTest/artifacts/rt_stage_t/host/warvk-d3d9-host-dev.exe'
$p = 'review-' + (Get-Date -Format 'yyyyMMdd-HHmmss')
python -B $s build
python -B $s tests
python -B $s parity "$p-stock" --host $h
python -B $s old-spectral "$p-spectral" --host $h
python -B $s before "$p-before" --host $t
python -B $s after "$p-after" --host $h --fringe-height 23 --fringe-extinction 0.18
python -B $s layers "$p-upper" --host $h
python -B $s witness "$p-geometry" --host $h --baseline "$u/$p-after"
python -B $s witness "$p-geometry-before" --host $h --baseline "$u/$p-before"
python -B AutoTest/rt_stage_u_pictures.py "$u/$p-before" "$u/$p-after" "$u/$p-upper" "$u/$p-pictures" --geometry "$u/$p-geometry"
Get-FileHash $h -Algorithm SHA256
```

**Remaining visual limits.** The near tops read most clearly in the overview. Looking straight into the sun reduces their contrast, and some fine ridges still read as streaks. A nearly overcast upper bank can look flat underneath. The model represents stratiform clouds with a height field and local self-shadowing. Detached towers, mountain shadows cast onto the sea, and full multiple scattering between banks remain outside this implementation. The pictures use the Stage D mountain assets. Stage V remains queued.
