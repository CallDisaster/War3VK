E 的六项光照已接入电影宿主。日出红光、夜间火光、天空方向和遮挡都有可单独查看的输出。
默认重建压住了大部分白点，但抹软了草叶、石纹和岸线。带火移动镜头的帧间平均变化仍高于旧版门槛，画质验收未通过。
同一帧的原始光照和全景天空可重复。旧云层仍偶发两种画面；已在成片分叉的帧上验证光照全景逐位一致。
实测六组主视图和反射视图均在每视图 2 秒预算内；本次显存采样的新增峰值低于 2 GiB。
已修复夹具八帧预热超时，并把天空漫反射与镜面反射增益分开。最终宿主已冻结，实机电影比对由你运行。

## Delivery

**Steps 1–6 are implemented. Step 7 has measurements, validation, videos and a frozen executable. The moving-shore quality gate remains open.** The default 7×7 reconstruction suppresses sparkle partly by smoothing material detail. The film needs a sharper solution before I would call this look finished.

The frozen x64 host is **10,014,720 bytes**, SHA-256 **`b41f0669be7e71213dc0a3787d197cfe4920a677939502743ea7eed51ca42cbb`**. The build-tree copy has the same digest. The earlier `c0d9557d` candidate is preserved in `host-c0d9557d/`. [Final executable](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_e/host/warvk-d3d9-host-dev.exe) · [Freeze receipt](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_e/freeze.json)

The owner sheet shows **stage D on the left and E on the right** at 1900, 2700, 3053 and 3480. It is a 456,739-byte JPEG. Pass A includes the metallic tarn proxy before the film’s water composite. The protected green matte is in M. [Owner preview](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_e/owner/owner-preview.jpg) · [D2, E and 2,048-sample reference](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_e/dense/reference-preview.jpg) · [Four captured skies](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_e/film/sky-sheet.jpg) · [Native crops](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_e/film/native-crops.png)

## Lighting and ownership

The stage D switch remains `rayTracedDirect: true` or `WARVK_RT_DIRECT=1`. Rasterization supplies ownership, position and material inputs. Compute supplies emission, sun, fires, sky diffuse, sky specular and one diffuse bounce. The stock colour still feeds the protected-pixel and bloom paths. The owned aerial variant keeps extinction and in-scatter. The extra silhouette and artistic blue mist tint follow `lighting.silhouette`, default zero. Physical mist and the cloud sea remain visible. At 2700, all **353,924** green matte pixels retained their D2 values and none acquired RT ownership.

- **Sky.** A fixed reference drives a 512×256 equal-solid-angle FP16 panorama with ten mip levels and luminance importance sampling. The variant uses the stock atmosphere, upper clouds, lower mist sea, horizon envelopes, stars and corona. It removes the solar disc core to avoid counting it twice. Midpoint marching replaces view jitter. Screen-space shafts require viewer depth and have no directional counterpart. The lower hemisphere supplies the former cloud-deck term. The five-tap fill, twilight floor, material AO multiplier and 1.55 gain are gone from owned lighting. At 2700, the brightest 45° horizon sector was 3.02× its opposite. At 3480 the whole sphere averaged linear RGB (0.157, 0.056, 0.027). A, M and B at 2700 produced the same linear sky SHA-256. `sun.lightReferenceWorld` overrides the common manifest reference (−3050, 1500, 1900).
- **Diffuse and specular.** Production uses 96 deterministic samples per lobe. Diffuse mixes cosine and radiance proposals with visibility. Two-sided leaves receive the back hemisphere weighted by authored transmission. Specular samples visible GGX microfacet normals, uses Smith masking and Fresnel, traces the reflected direction and selects a sky mip from its sample solid angle. Normal variance widens the lobe for the sky, sun and fire. A generic disc operator takes direction, angular radius and radiance. Another disc would need its own directional cloud transmission.
- **Bounce and fire.** The diffuse nearest-hit ray also supplies the bounce hit. Its textured albedo and smooth normal receive one cutout shadow sample per active disc and in-range fire. Secondary sky, emissive-hit lighting and further bounces are omitted. Primary coal emission remains visible and the keyed hearth supplies its illumination once. The fire uses the apparent disc’s exact solid angle in the near field. The four film views use the author’s `_fire` manifests and `fire_proposal.json`.
- **Range and controls.** The owned result stays linear FP16 until a hue-preserving shoulder feeds the 8-bit shared target. At 1900 A, 1,770 owned pixels exceeded linear one, with a peak of 129.5. Another 46,012 fell below half the first sRGB code. Raising final exposure cannot restore those shadow distinctions. A full HDR path needs FP16 snapshots, protected composition, aerial/cloud compositing and bloom through grade, with one final encode. `lighting.skyScale`, `lighting.skySpecularScale` and `lighting.bounceScale` independently default to 1, `ambientFloor` and `silhouette` to 0, and `shoulder` and `reconstruction` to 1. The film can lift diffuse sky without lifting the tarn reflection. Primary and bounce albedo use the authored base texture, factor, vertex colour and instance tint in linear space.
- **Diagnostics.** `lighting.samples` accepts 1–8192. `lighting.term` selects `all`, `sun`, `fires`, `skyDiffuse`, `skySpecular`, `bounce`, `emission` or `sky`. Selected terms can be written as ungraded PNGs. The fixture also exports linear FP16 for numerical work. [Frame 1900 terms](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_e/film/1900) · [Frame 2700 terms](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_e/film/2700) · [Frame 3053 terms](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_e/film/3053) · [Frame 3480 terms](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_e/film/3480)

## Operators

The fire-equipped M manifest had **82 opaque primitives** covering 2,567,070 source triangles, 1,136 placements and 15,867,297 placed triangles. Its **46 MASK primitives** covered 2,066,253 source triangles, 5,137 placements and 16,609,191 placed triangles. Opaque geometry carries Vulkan’s opaque flag and bypasses shader candidate alpha fetches. Instance masks 1 and 2 select opaque and cutout, and 3 selects both. BLAS prefer fast trace with compaction. TLAS prefer fast trace with instance updates.

A nearest hit fetches indices, positions/UVs, packed smooth normals and vertex colours, the instance tint, the base texture and its factor. Geometric normals come from indexed positions and smooth normals use the inverse transpose. Secondary attributes cost eight bytes per source vertex. The film uses 36 base-image views. The 110-primitive unsuffixed stage C diagnostic increased by **1,760 bytes** for material records. Both primary and secondary origins offset to the outgoing side by the larger of 0.002 world units and eight float epsilons times the largest absolute position component. Directional rays reach 10,000,000 world units. Local rays end short of their sampled emitter.

At 2700 M, the same 42,580,216 ray directions took **58.48 ms** for first-hit shadows, **728 million rays/s**, and **96.72 ms** for nearest hits with material fetch, **440 million rays/s**. The latter fetched 21,225,909 hit materials and processed 12,718,891 cutout candidates, versus 6,525,069 candidates for shadows. These throughputs include the diagnostic dispatch and counters. [Ray counts and timings](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_e/measurements/throughput.json)

## Reference and image quality

The fixture’s dense mode uses 2,048 samples, no spatial reconstruction, level-zero environment reads and the same geometry, materials and lights. It provides a reference for this one-bounce model. It cannot measure the model error from omitting secondary sky or emissive illumination. Dense transport itself took 7.23, 7.16, 7.98 and 10.86 GPU seconds across the four frames.

| Frame A | Sun | Fires | Sky diffuse | Sky specular | Bounce | Emission | Final RGB MAE / p95, levels |
|---|---:|---:|---:|---:|---:|---:|---:|
| 1900 | 0 | .00384 | .000122 | .000142 | .0000402 | 0 | 1.00 / 2 |
| 2700 | .000338 | .00196 | .000525 | .000733 | .0000178 | 0 | 2.25 / 14 |
| 3053 | .00131 | .000442 | .000907 | .00154 | .0000250 | 0 | 3.15 / 19 |
| 3480 | .00377 | .000000665 | .00110 | .000273 | .000199 | 0 | 4.22 / 23 |

Term columns are mean absolute errors per linear RGB channel over owned pixels. Small absolute values can hide large relative errors in sparse terms. The night fire MAE is 54% of its reference channel mean. The first-light sun at 2700 is 82%. The dense image retains sharper fine structure and the difference is visible at native size. [Per-term MAE, RMSE, p95 and reference means](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_e/dense/error.json)

In pass A’s owned interior, isolated sky-specular pixels above linear luminance .01 and four times the eight-neighbour median fell from **25,877 to 1,442** at 1900 and from **30,732 to 8** at 2700. Restricting the same camera to M’s owned set, excluding the metallic tarn proxy, gives **24,382 to 0** and **30,694 to 8**. [Specular measurements](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_e/measurements/specular.json) · [Matched set mask](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_e/measurements/specular-set.json)

| Shore, 1502–1597 A | Median spikes/frame | Mean change, levels | Pixels changing >30 |
|---|---:|---:|---:|
| Owner’s D host, fire on | ~14,100 | 4.97 | 5.90% |
| Owner’s off baseline | 1,640 | 0.70 | 0.81% |
| E, default reconstruction | 1,132 | 1.00 | 0.77% |
| E, fire flicker frozen | 1,135 | 0.99 | 0.77% |
| E, reconstruction off | 3,707 | 1.54 | 1.36% |

The 48-frame fixed-camera/fixed-wind test at 2700 gave 1,982 / 0.13 / 0.00%. The moving take-4 window at 3600 gave 2 / 0.36 / 0.01%. The three numbers use the same columns as the table.

The motion test uses the author’s `shimmer.py` and its 1902×439 ground region. Removing flicker barely changes the mean. Without the fire, the first 48 shore frames measured 631 spikes, 0.58 levels and 0.49% jumps. The fire reveals moving subpixel geometry and texture. The default reconstruction averages already-shaded non-emissive radiance, including albedo, over a depth-weighted 7×7 neighbourhood. Grass, stones and shoreline all lose detail. I would next filter diffuse irradiance before reapplying the original albedo, gate neighbours by normal and depth, keep direct specular separate, then test multisampled primary coverage at thin edges. [Fixed window](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_e/fixed/window.mp4) · [Moving take 4](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_e/moving/window.mp4) · [Shore window](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_e/shore-author-a/window.mp4) · [Shore with reconstruction off](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_e/unfiltered-a/window.mp4)

## Repeatability and validation

At 2700 A two independent launches produced identical PNGs, FP16 sky, per-pixel terms and positions. The old stock-cloud fault still reproduces. In r07, captures 24–48 differed although all 56 CPU uniform blocks, the requested sampler index, and the per-frame image/view/storage binding patterns matched. A late GPU trace compared transmittance, multiscatter, sky view, weather, noise, cloud light and distance after the final colour copy. That particular pair rendered identically. It cannot identify the faulty input or which image is correct.

I also caught the fault **while recording the lighting sky**. Five r08 film captures differed on 418–1,210 pixels, with a maximum difference of 31 levels. All 96 pairs of raw FP16 lighting panoramas across r07/r08 matched bit for bit. The lighting pass writes its own directional image at the fixed scene reference. It consumes neither the screen-cloud buffers nor their composite and has no camera sequence. A fault in a shared source texture would still warrant investigation. The owner’s freeze experiments and the endpoint-texture hypothesis do not yet establish a writer. [Cloud binding evidence](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_e/binding-ids/comparison.json) · [Same-frame FP16 sky comparison](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_e/final-sky/comparison.json) · [Independent frames](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_e/identity/identity.json)

- **Ownership transfer.** The D2 compatibility mode produced the same four final M PNGs as frozen D2. FP16 sun, visibility and ownership matched. Fire differed by at most 0.00003052. A one-code change to one pixel registered as exactly one differing pixel. An injected fire change in the independent sky-gain comparison failed on the fire term. A separate raster/compute witness matched all four channels on 718,074 owned pixels. Earlier attempts that bypassed the hardware compact conversion failed the one-level gate. The zero-source control left only authored emission. With E’s actual specular and area-source model, 1900 mean fire changed from .003717 to .005888 and 3480 mean sun from .012712 to .012743. [Compatibility frames](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_e/migration) · [Direct-term regression](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_e/physical/physical-vs-d2.json)
- **Physical defaults and fault controls.** All eleven Meson targets passed. An isolated build that changed the ambient floor default to 0.5 made the native production-config test exit 1 with `physical defaults`. The asset census agreed. The device matrix passed its eleven forced missing-feature cases and all fourteen API-dump comparisons. The stage C scene/culling suite, stage D material controls with fourteen rejected mutations, and stage D2 optical controls passed. The disc visible fractions were .329903 in the raster control, .329753 in the probe and .329711 in the shader. [Native tests](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_e/tests.log) · [Negative test](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_e/negative.txt) · [Device matrix](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_e/validation-device-matrix.json) · [Scene suite](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_e/validation-scene-results.json)
- **Warm-up and gains.** The no-game fixture had queued eight unpresented RT warm-ups behind the first capture’s five-second wait. It now settles each lit warm-up. At 3480 A, host frame 9 rendered successfully and all six linear terms plus the panorama matched the two-warm-up control. The screen cloud sequence changes with the warm-up count. The final 3480 A production view took 568 ms GPU and 684 ms wall at 96 samples. Live `Present` already settles the GPU or retires the previous frame when pipelined. At 1900, independently setting sky diffuse ×8 and sky specular ×0.5 produced maximum FP16 errors of .0000153 and .000000954. The other four terms were bit-identical. [Final-host controls](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_e/measurements/final-controls.json)
- **Off path and live scope.** The eight stock shader binaries checked against f16 are byte-identical. The off fixture uses the stock surface, sky, cloud, receiver and colour path. The frozen E executable and D2 matched pixel for pixel in all eight M/B comparisons. Its four lit A stills, raw terms and linear sky also reproduce the measured E build exactly. I did not run Warcraft. The live f16 comparison remains the owner’s check. The Khronos validation layer loaded in 46 recorded cases with zero VUIDs and zero synchronization hazards. [Frozen-host comparison](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_e/measurements/frozen-comparison.json) · [Stock shader hashes](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_e/off-shaders.json) · [Validation receipts](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_e/validation.json)

## Budget at 1902×963

| Frame / view | Wall | GPU | Process CPU | Added wall / GPU / CPU | Added MiB used / reserved |
|---|---:|---:|---:|---:|---:|
| 1900 M | 372 | 317 | 477 | 242 / 239 / 266 | 1,027 / 1,098 |
| 1900 B | 235 | 179 | 352 | 84 / 89 / 117 | 866 / 841 |
| 2700 M | 488 | 393 | 719 | 203 / 199 / 320 | 1,027 / 1,098 |
| 2700 B | 365 | 263 | 633 | 14 / 30 / 62 | 866 / 841 |
| 3480 M | 662 | 550 | 906 | 342 / 364 / 406 | 1,027 / 1,098 |
| 3480 B | 512 | 396 | 711 | 217 / 224 / 227 | 866 / 841 |

Times are milliseconds. Wall and GPU are whole-view medians of the last two captured views. CPU is process CPU time summed over threads and can exceed wall time. Deltas compare against the corresponding RT-off fixture. Lit views used eight warm-ups and three captures on the final executable. MiB are changes in sampled device-local DXVK allocations plus explicit RT allocations, shown as used/reserved. Driver residency was not instrumented. At 3480 M, explicit RT allocations peaked at 830,109,168 bytes and settled at 317,708,240 bytes. The owner’s earlier live baseline was 0.146 s at night and 0.30–0.34 s by day.

| Frame / view | Sun | Fire | Sky diffuse | Sky specular | Bounce | Emission | Panorama capture |
|---|---:|---:|---:|---:|---:|---:|---:|
| 1900 M | 0.68 | 68.72 | 39.73 | 40.34 | 138.33 | 0.87 | 2.82 |
| 1900 B | 0.59 | 21.52 | 18.91 | 18.05 | 61.55 | 0.74 | 2.95 |
| 2700 M | 4.57 | 46.43 | 31.63 | 27.45 | 88.23 | 0.66 | 3.08 |
| 2700 B | 2.48 | 18.24 | 14.24 | 13.66 | 41.26 | 0.50 | 3.02 |
| 3480 M | 26.89 | 62.66 | 75.32 | 65.53 | 223.61 | 1.92 | 3.03 |
| 3480 B | 12.04 | 43.45 | 44.05 | 37.45 | 114.13 | 1.42 | 3.08 |

The second table gives isolated dispatch GPU times. The same terms share rays and setup in the full dispatch, so the columns do not add. CPU recording for an isolated term was 0.01–0.03 ms. Per-term CPU, whole-view times, capture, disc probe, scene preparation and resolve are in the receipt. Isolated terms were measured on `c0d9557d` at unity gain. The final executable supplied the eight-warm-up totals. [Budget by view and term](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_e/measurements/budget.json)

## Reproduction

Run these from the DXVK root in PowerShell, in order. Use the same fresh prefix for the whole series. The `live` step starts Warcraft and is for the owner. The others use CPU checks or the no-game fixture. The wrappers handle priorities, locks and the pause flag. A validation exit of 2 means a functional run with the layer unavailable in that shell.

```powershell
$check = '.\AutoTest\rt_stage_e_check.ps1'
$prefix = 'cv5-owner-'
& $check -Step build    -Prefix $prefix
& $check -Step tests    -Prefix $prefix
& $check -Step off      -Prefix $prefix
& $check -Step live     -Prefix $prefix
& $check -Step direct   -Prefix $prefix
& $check -Step pictures -Prefix $prefix
& $check -Step terms    -Prefix $prefix
& $check -Step repeat   -Prefix $prefix
& $check -Step windows  -Prefix $prefix
& $check -Step budget   -Prefix $prefix
& $check -Step results  -Prefix $prefix
```

Expect `no work to do` and the frozen SHA, 11 passing Meson tests, census agreement, zero fixture-off pixel differences, and the direct migration and zero-source checks. `pictures` writes the four production frames, all six isolated terms, skies, reference frames, error JSON and sheets. `repeat` checks the raw arrays and PNG identity. `windows` writes 24 fps videos and the author’s motion scores. Results are in `AutoTest/artifacts/rt_stage_e/<prefix>measurements/`. The following command runs the same dense operator on frame 2620 with diagnostic export.

```powershell
$lock = 'D:\tmp\AppData\Administrator\Local\Temp\claude\a66d1abe2490ff62\0261171f-6707-49c0-8309-6ba7b932d19e\scratchpad\locks\lock.py'
python -B AutoTest/rt_stage_e.py --lock $lock shot cv5-ref-2620 --frame 2620 --view A --samples 2048 --warmup 0 --raw --host AutoTest/artifacts/rt_stage_e/host/warvk-d3d9-host-dev.exe
```

The file inventory lists all 47 touched production, shader and test files with their final line counts and SHA-256. The host adapter includes `direct_query.h`, which includes `triangle_scene.h`. That header pulls in indexed geometry and structures. The device contract ends at `vulkan_loader.h`. The production environment capture and transport dispatch sit inside `if (gltf.direct)` in `nextgen_runtime.cpp`. All production changes are confined to the host and RT shader variants. There are no changes under `src/`, in the frozen front or wire, in stock shader sources, or in the film. Stage E artifacts occupy 1.60 GiB and the build tree occupies 85.7 MiB. [File inventory](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/artifacts/rt_stage_e/files.json) · [Check script](E:/Mycode/Source/Repos/War3MapReforge/Core/Base/Graphics/dxvk/AutoTest/rt_stage_e_check.ps1)

## What carries forward

Tier 1 can reuse the compacted triangle scene, material and closest-hit contracts, cutout traversal, finite emitters, directional sky distribution and sample-count parameter. It still needs persistent producer and instance IDs, insertion/removal with GPU retirement, the static world from the map parser, material and normal information for game pixels, and low-sample temporal reconstruction with disocclusion handling. A single summit sky reference also needs reconsideration on a map with distinct lighting regions. For the film, the unresolved decision is sharpness under motion. The 7×7 filter, the measured error around the hearth, and the 8-bit grading bridge are the limits I would address before tuning the look further.
