# WarVK Next-Gen 64-Bit Render Stack Specification (*Gurre-Lieder* Artistic Showcase)

- **Date**: 2026-11-22
- **Author / Director**: 夏衍思 (with 祈澪)
- **Assigned Backend Engineer**: Codex Astra 6.2 (`gpt-6.2-astra`)
- **Target Branch / Workspace**: `e:\Mycode\Source\Repos\War3MapReforge\Core\Base\Graphics\dxvk` (current dirty state: `subprojects/StormBreaker`, `docs/promo/`; HEAD `aebc14b`)
- **Artistic Goal**: Power an artwork-grade cinematic showcase built in WarVK + Warcraft III 1.27a set to Arnold Schoenberg's *Gurre-Lieder* (Sir Simon Rattle / Berliner Philharmoniker, `1:48:46`–`1:56:08`), featuring a starlit mirror lake, waking pine forests & cliffs, a mountaintop summit mist with volumetric god-rays, and a breathtaking multi-layered sunrise over a sea of clouds (*"Seht die Sonne!"* at `t = 102s`) whose billows glow layer-by-layer in warm crimson-red diffuse light — plus modern glTF 2.0 / normal-mapped PBR assets and clean cinema capture.

---

## 0. Hard Guardrails & Invariants (MUST OBEY)

1. **NEVER touch the frozen x86 front-end (`warvk-d3d9-front.dll` / `f8`) or wire protocol** unless strictly necessary and explicitly backwards-compatible. **All new rendering modules live natively in the 64-bit render host (`tools/render_host/dxvk_core/`) and shaders (`subprojects/war3fx/shaders/`)** — zero 32-bit `War3.exe` virtual memory cost!
2. **NEVER run `git reset`, `git checkout`, `git clean`, `git commit`, or `git push`**. Do not modify `subprojects/StormBreaker`, `docs/promo/`, or `E:\Work\Warcraft III`. Do NOT overwrite `E:\Work\War3\WarVK\x64\warvk-d3d9-host.exe` (test against `build64_render_host_f16_20261119_a/tools/render_host/dxvk_core/warvk-d3d9-host-dev.exe` and isolated sandbox probes only).
3. **Default-OFF / Zero-Regression**: When no cinematic config is present and no `WARVK_CINEMATIC_*` / `WARVK_NEXTGEN_*` env var is enabled, normal gameplay MUST take the exact existing WarVK 1.30.00 code path with zero GPU/CPU overhead, zero extra VRAM allocations, and 100% pass rate on all existing static & proxy tests (preserving FOW/Black-Mask fixes, particle emitter fix, and Water v4).
4. **Cooperative Locks & Build Discipline**:
   - Build lock: `python "D:\tmp\AppData\Administrator\Local\Temp\claude\a66d1abe2490ff62\0261171f-6707-49c0-8309-6ba7b932d19e\scratchpad\locks\lock.py" acquire build --holder "astra-gurre" --timeout 600` (always `release` in `finally`).
   - Game lock (if launching War3 sandbox probe): same script with `game`.
   - Build command (with `PATH` prepending `E:\Dev\Toolchains\warvk-rh0-llvm-mingw-20260616\portable\llvm-mingw-20260616-ucrt-x86_64\bin` and `E:\Dev\Vulkan SDK\Bin`):
     `ninja -C build64_render_host_f16_20261119_a -j2 tools/render_host/dxvk_core/warvk-d3d9-host-dev.exe` (use BelowNormal priority where practical, verify `ninja -n` has no work remaining).
5. **WarVK Coordinate & Matrix Conventions (Verified from Existing Codebase)**:
   - World Up is **`+Z` (`vec3(0, 0, 1)`)**.
   - `dxvk::Matrix4` and all WarVK GLSL shaders use **D3D9 row-vector multiplication**:
     `vec4 clip = vec4(worldPos, 1.0) * viewProj;`
     `vec4 worldH = vec4(ndc.xy, depth, 1.0) * invViewProj; vec3 worldPos = worldH.xyz / worldH.w;`
   - Targets in `D3D9Backend`: `owner.color` is `VK_FORMAT_B8G8R8A8_UNORM`, `owner.depth` is `VK_FORMAT_D32_SFLOAT`.
   - Standard depth runs near=`minZ` (~0.0) to far/sky=`maxZ` (~1.0), cleared to `1.0`; handle depth direction robustly using projection inspection (matching `water_in_place.cpp`).
   - Convert `B8G8R8A8_UNORM` sRGB <-> linear properly in lighting/scattering/tonemapping passes so colors don't crush or wash out.
6. **Zero External Network Dependencies**:
   - Prefer self-contained C++17 code + standard Windows SDK libraries already available in LLVM-MinGW (`wincodec.h` / `ole32` for WIC PNG/JPEG decode & lossless PNG encode; `bcrypt`/`advapi32` already linked). Do NOT rely on `meson wrap` internet downloads.
7. **Look-Dev Friendly Separation of Concerns**:
   - 夏衍思 & 祈澪 will co-stylize the final look after you finish the backend! Keep every shader clean, well-commented, physically grounded, and expose intuitive, live-tunable parameters via JSON config + GLSL hot-reload.

---

## 1. Frame Execution Order (64-Bit Render Host)

When Next-Gen / Cinematic Mode is enabled, the exact per-frame rendering sequence inside `tools/render_host/dxvk_core/` is:

```
1. Frame Begin / Cinematic Director Tick
   - Hot-reload JSON config / scene manifest / timeline / modified GLSL shaders (if enabled).
   - Advance timeline clock (real-time, scrub-locked, or deterministic fixed dt = 1/fps).
   - Compute resolved frame state: sunElevation/Azimuth -> sunDir, sunColor, moonDir,
     atmosphere params, cloud params, volumetric overrides, post-FX params, optional
     6-DOF cinematic camera (view, proj, invViewProj, cameraPos).
   - Update Physical Atmosphere LUTs (Transmittance 256x64, MultiScattering 32x32,
     SkyView 192x108) via compute shaders when sun/atmosphere params change.

2. War3 World Opaque Draws (D3D9Backend::drawFixedBatch)
   - If cinematic camera override is active, replace D3DTS_VIEW / D3DTS_PROJECTION for
     world-space (non-PositionT) draws consistently.
   - Renders War3 terrain, cliffs, doodads, units into owner.color + owner.depth.

3. Native 64-Bit glTF 2.0 / PBR + Normal-Mapped Scene Pass (PRE-WATER!)
   - Triggered right BEFORE WaterInPlace takes its first pre-water snapshot
     (or at the start of runBeforeUi if the frame had no water draws).
   - Renders opaque & alpha-masked glTF meshes (with GPU instancing, Tangent-Space
     Normal Mapping, Metallic-Roughness PBR, Sky IBL, Sun+Point direct lighting,
     optional foliage backlit SSS) directly into owner.color + owner.depth (depth write ON!).
   - Result: War3 terrain/doodads & glTF assets mutually occlude via real depth, AND
     glTF assets appear automatically in WaterInPlace's pre-water snapshot for SSR!

4. War3 Water Draws (WaterInPlace)
   - Snapshots owner.color + owner.depth (now containing both War3 world AND glTF assets!).
   - If Next-Gen Sky is active, WaterInPlace binds SkyViewLUT + atmosphere params (optional
     binding slots, strictly fallback-safe when disabled) so water reflects the real
     physical sky dome, dawn horizon, sun/moon glint, and stars!

5. BeforeUi Passes (D3D9Backend::runBeforeUi, BEFORE War3 2D UI draws)
   5a. ShadowBeforeUi (War3ShadowReceiverPass):
       - Also invokes GltfScenePass::renderShadowCasters(...) inside CSM cascade passes
         so glTF trees/ruins/rocks cast crisp shadows onto War3 terrain!
       - Also applies timeline sunDirection/sunColor/timeOfDay overrides when active.
   5b. SkyAtmospherePass (Sky Dome + Sun Disc + Moon + Stars + Distant Aerial Perspective):
       - Paints physical Rayleigh+Mie+Ozone sky, solar disc & corona, shaded moon, and
         starfield wherever depth == far/clear sky (depth >= skyThreshold).
       - Applies distance-based atmospheric aerial perspective to distant terrain/meshes
         (depth < skyThreshold, fading smoothly with world distance).
   5c. VolumetricCloudsPass (Multi-Layer Volumetric Sea of Clouds):
       - Ray-marches world-space 3D Perlin-Worley cloud layer [cloudBaseZ, cloudTopZ]
         with depth-aware soft fade against mountain slopes (owner.depth).
       - Multi-octave Henyey-Greenstein + Beer-Powder + Hillaire Transmittance LUT
         yielding rich layer-by-layer warm-crimson -> orange -> gold sunrise diffuse glow.
   5d. War3VolumetricLightPass (Existing Froxel Volumetric God-Rays & Summit Mist):
       - Runs over the composed world + sky + clouds, using timeline fog/volumetric
         overrides so mountain summit mist catches crisp sun god-rays!
   5e. BeforeUiEffects (SSAO -> Snow -> AA -> Bloom + Filmic ACES/AgX Tonemap & Letterbox)
   5f. Cinematic Before-UI Clean Capture Hook (Deterministic Offline Frame Dumper):
       - When offline capture is active, copies owner.color (AFTER all 3D + PostFX,
         BEFORE War3 draws HUD/minimap/portraits!) to host readback buffer, waits for GPU
         completion, and writes lossless PNG via WIC (`frame_000001.png`...) + manifest!

6. War3 2D UI Draws (optionally suppressed during live cinema preview if hideUiOverlay=true)
7. Present
```

---

## 2. Detailed Module Specifications

Place all new C++ modules in `tools/render_host/dxvk_core/nextgen/` and register them cleanly in `tools/render_host/dxvk_core/meson.build`. Place all new GLSL shaders in `subprojects/war3fx/shaders/` and register them in `subprojects/war3fx/meson.build` (`war3fx_nextgen_shaders`).

### Module A: Live Config, Minimal JSON, & GLSL Shader Hot-Reload
Files:
- `tools/render_host/dxvk_core/nextgen/nextgen_json.h` / `.cpp` (clean, strict recursive-descent JSON parser supporting objects, arrays, numbers, bools, strings, null, and line/column error reporting — zero external deps)
- `tools/render_host/dxvk_core/nextgen/nextgen_config.h` / `.cpp`
- `tools/render_host/dxvk_core/nextgen/shader_hot_reload.h` / `.cpp`

Requirements:
- Config discovery order:
  1. Env var `WARVK_CINEMATIC_CONFIG` (absolute path to JSON file).
  2. `<gameExeDir>\WarVK\cinematic_config.json` (if present and `"enabled": true`).
  3. If neither exists (or `"enabled": false`), `NextGenRuntime::enabled()` returns `false` and **zero GPU objects are created**.
- Live reload: poll config/scene/timeline file `LastWriteTime` every ~250ms on CPU; parse safely into a staging struct and swap only if valid (fail-closed with clear stderr diagnostic on parse error).
- GLSL Shader Hot-Reload (`shaderHotReload: true` or `WARVK_SHADER_HOT_RELOAD=1`):
  - Watches configured `shaderSourceDir` (defaults to repo `subprojects/war3fx/shaders/` if provided in config).
  - When a `.vert`/`.frag`/`.comp` file mtime changes, spawns `glslangValidator -V --target-env vulkan1.3 -I<includeDir> <src> -o <tmp.spv>` (locating `glslangValidator.exe` from config, `VULKAN_SDK\Bin`, or `PATH`).
  - Reads valid SPIR-V words (`magic == 0x07230203`), recreates the `DxvkSpirvShader`, registers with `device->registerShader(...)`, and swaps cleanly (old pipeline/shader stays alive via `Rc` until retired by DXVK!).
  - On compile error, keeps previous working shader and prints glslang diagnostics to stderr.

---

### Module B: Physical Atmospheric Sky Dome + Celestials + Aerial Perspective
Files:
- `tools/render_host/dxvk_core/nextgen/sky_atmosphere_pass.h` / `.cpp`
- `subprojects/war3fx/shaders/war3_sky_common.glsl` (shared planet radii, Rayleigh/Mie/Ozone phase & density functions, coordinate helpers for Z-up world!)
- `subprojects/war3fx/shaders/war3_sky_transmittance.comp` (`256×64`, `RGBA16F`)
- `subprojects/war3fx/shaders/war3_sky_multiscatter.comp` (`32×32`, `RGBA16F`)
- `subprojects/war3fx/shaders/war3_sky_view.comp` (`192×108`, `RGBA16F`)
- `subprojects/war3fx/shaders/war3_sky_composite.frag` (fullscreen pass using `war3_fullscreen_vert.vert`)

Technical Details:
- **Planet Model (Hillaire 2020, Z-up)**:
  - Ground radius `R_g = 6360 km`, Atmosphere top `R_a = 6460 km`.
  - Camera altitude mapped cleanly from War3 world Z (`cameraAltitudeKm = max(0.05, baseAltitudeKm + (cameraPos.z - seaLevelZ) * worldToKmScale)`), so climbing from the lake (`Z ~ 0`) to our alpine summit (`Z ~ 800`) visibly shifts the horizon depression & upper sky clarity!
  - Rayleigh scattering coefficients (`5.802e-3, 13.558e-3, 33.1e-3` km^-1, scale height `8.0 km`), Mie scattering (`3.996e-3` km^-1, absorption `4.40e-3`, scale height `1.2 km`, adjustable `mieAnisotropy` ~0.8), Ozone absorption (`0.650e-3, 1.881e-3, 0.085e-3` km^-1, tent profile centered at `25 km`, width `15 km`) — Ozone is CRUCIAL for the deep sapphire-indigo twilight zenith contrasting against the fiery warm-red sunrise horizon!
- **Celestials & Night Sky**:
  - Sun disc with soft limb darkening + Mie forward-scattering solar aureole + atmospheric transmittance tinting (so at `-1° .. +4°` elevation the sun is naturally blazing molten crimson-gold!).
  - Moon disc (configurable azimuth/elevation/phase/size/albedo, procedural maria shading + subtle silver lunar halo).
  - Starfield (anti-aliased 3D spherical cell hash with realistic blackbody star color temperatures + faint Milky Way galactic band, smoothly extinguished by sky brightness so stars shine over the mirror lake at `0:00` and dissolve cleanly as dawn breaks around `1:00`–`1:42`!).
- **Aerial Perspective on Terrain & Geometry**:
  - For non-sky pixels (`depth < skyThreshold`), computes view distance from camera to reconstructed `worldPos` and blends smooth physical atmospheric in-scattering + transmittance (`aerialPerspectiveStrength`, `aerialPerspectiveHeightFalloff`), making distant mountain ridges recede in dreamy layered atmospheric depth!
- **Water Integration**:
  - Expose `skyViewLutView()`, `transmittanceLutView()`, and a compact `SkyWaterUniform` / optional bindings to `WaterInPlace`. Update `war3_water_in_place.frag.in` ONLY with an opt-in uniform flag (`nextGenSkyActive > 0.5`) so when disabled the existing Water v4 math is 100% bit-for-bit identical, and when enabled the water reflects the live physical sky dome, glowing sunrise horizon, and starfield!

---

### Module C: Multi-Layer Volumetric Sea of Clouds
Files:
- `tools/render_host/dxvk_core/nextgen/volumetric_clouds_pass.h` / `.cpp`
- `subprojects/war3fx/shaders/war3_cloud_noise_gen.comp` (one-time startup GPU generation of 3D Base Perlin-Worley `128³` + 3D Detail Worley `32³` + 2D Weather/Coverage `512²`)
- `subprojects/war3fx/shaders/war3_volumetric_clouds.comp` (or `.frag`, raymarch pass)
- `subprojects/war3fx/shaders/war3_volumetric_clouds_temporal.comp` (optional half-res bilateral temporal reprojection)
- `subprojects/war3fx/shaders/war3_volumetric_clouds_composite.frag` (depth-aware upsample & transmittance/in-scatter composite into `owner.color`)

Technical Details:
- **World-Space Sea of Clouds Slab (Z-up)**:
  - Positioned in War3 world space `[cloudBaseZ, cloudTopZ]` (e.g. `Z = 140 .. 520`), with optional world-space valley/coverage shaping (`valleyCenterXY`, `valleyRadius`, `summitClearRadius` or procedural weather map) so thick billowing clouds pool dramatically in the valley basin beneath the summit while leaving the summit foreground clear for the viewer!
  - Also supports an **optional upper cirrus / high-altitude wispy veil layer** (`cirrusAltitudeZ`, `cirrusCoverage`, `cirrusIntensity`) that catches the very first rose-gold sunrise rays even while the sun is still below the horizon (`-3° .. 0°`)!
- **Warm-Red Layer-by-Layer Sunrise Multi-Scattering**:
  - Dual-lobe Henyey-Greenstein phase (`gForward ~ 0.75`, `gBack ~ -0.25`) + **4-octave multi-scattering approximation** (`attenuation = 0.5`, `contribution = 0.5`, `eccentricityAttenuation = 0.55`).
  - Sun irradiance sampled directly from Module B's **Transmittance LUT** at the cloud sample's elevation & sun angle, modulated by an artist-tunable **depth-dependent warm-scattering shift** (`warmScatterTint`, `warmScatterDepthStrength`, `deepShadowTint`, `silverLiningIntensity`, `ambientSkyBounce`) so light penetrating deep through successive cloud strata shifts organically from blinding gold on sunlit rims -> luminous vermilion/warm-red across layered mid-billows -> cool slate-indigo in cloud troughs!
- **Terrain Soft Depth Integration**:
  - Samples `owner.depth`, converts to exact world ray distance `tMax`, clamps raymarch `[tStart, min(tEnd, tMax)]`, and applies smooth density fade over the final `terrainSoftFadeDist` (e.g., `120`–`240` War3 units) where clouds embrace mountain slopes — ZERO hard polygon intersections!
- **Interactive vs Cinema Quality**:
  - Config toggle `fullRes` (`false` = half-res with blue-noise/IGN jitter + temporal reprojection; `true` = full-res `64..128` primary steps + `6..8` light-march steps for offline film frames).

---

### Module D: Native 64-Bit glTF 2.0 / GLB Scene Loader + Tangent-Space Normal Mapping & Modern PBR
Files:
- `tools/render_host/dxvk_core/nextgen/gltf_loader.h` / `.cpp` (self-contained C++17 `.glb` / `.gltf` 2.0 loader + WIC PNG/JPEG texture decoder + tangent frame generator + built-in procedural normal-mapped test asset generator)
- `tools/render_host/dxvk_core/nextgen/gltf_scene_pass.h` / `.cpp` (GPU buffers, textures, instancing, main forward PBR pass + CSM shadow caster pass)
- `subprojects/war3fx/shaders/war3_gltf_pbr.vert`
- `subprojects/war3fx/shaders/war3_gltf_pbr.frag`
- `subprojects/war3fx/shaders/war3_gltf_shadow.vert`
- `subprojects/war3fx/shaders/war3_gltf_shadow.frag` (alpha-masked shadow caster support)

Technical Details:
- **glTF 2.0 / GLB 2.0 Coverage**:
  - Binary `.glb` (JSON chunk `0x4E4F534A` + BIN chunk `0x004E4942`) and `.gltf` (external `.bin` + data URI / external `.png`/`.jpg` textures via Windows WIC `IWICImagingFactory`).
  - Accessors: `SCALAR`/`VEC2`/`VEC3`/`VEC4`, component types `UNSIGNED_BYTE`, `UNSIGNED_SHORT`, `UNSIGNED_INT`, `FLOAT`, interleaved `byteStride`, normalized attributes, indexed & non-indexed meshes.
  - Full node transform hierarchy (`matrix` or `TRS` quaternion), automatic `Y-up -> Z-up` conversion (configurable per asset `upAxis: "Y" | "Z"`).
  - Vertex layout (packed, deterministic, `static_assert` verified):
    - `vec3 position`, `vec3 normal`, `vec4 tangent` (xyz + handedness `w`), `vec2 uv0`, `vec4 color0`.
    - If `NORMAL` missing -> compute smooth area-weighted vertex normals.
    - If `TANGENT` missing -> compute Lengyel tangent + bitangent handedness per triangle and orthonormalize (Gram-Schmidt), so **tangent-space normal mapping works out-of-the-box on any downloaded model!**
  - **GPU Instancing**:
    - Per-instance SSBO / vertex buffer (`mat4 modelMatrix`, `vec4 tintAndWind` where `.rgb` = tint multiplier, `.a` = wind sway amplitude/phase). Supports thousands of trees/rocks/flowers in 1 draw call per mesh primitive!
- **Modern PBR + Normal Mapping Shader (`war3_gltf_pbr.frag`)**:
  - Unpacks tangent-space normal map (`normal.xy = (tex.rg * 2 - 1) * normalScale`, `normal.z = sqrt(max(0, 1 - dot(xy, xy)))`), transforms via normalized `TBN` (`B = cross(N, T) * tangent.w`).
  - Cook-Torrance GGX specular (`D_GGX`, `G_SmithGGXCorrelated`, `F_Schlick`) + energy-conserving diffuse (`(1 - F) * (1 - metallic)`).
  - Supports `baseColorTexture` (sRGB), `normalTexture` (linear), `metallicRoughnessTexture` (linear G=roughness, B=metallic), `occlusionTexture` (R), `emissiveTexture` (sRGB), `alphaMode` (`OPAQUE`, `MASK` with `alphaCutoff`, `BLEND`), `doubleSided`.
  - **Foliage Backlit Subsurface Scattering** (`subsurfaceStrength`, `subsurfaceColor`): view-dependent wrap + backlit transmission along `-sunDir` so pine needles and wildflowers glow warmly against the rising sun!
  - **Lighting Sources**:
    - Direct sunlight (from Module B transmittance-tinted sun color & direction) + **CSM shadow map sampling** (if CSM available, or clean screen-space/depth shadow integration!).
    - **Sky IBL** sampled from Module B's `SkyViewLUT` (hemisphere diffuse ambient + roughness-biased sky specular reflection!).
    - Up to 8 nearest War3 active point lights (matching `War3LightManager` data already present in `ShadowBeforeUi`).
  - **Pre-Water Execution + CSM Shadow Casting**:
    - `D3D9Backend` invokes `gltfScene->renderOpaque(...)` into `owner.color` + `owner.depth` right BEFORE the first water draw (or at start of `runBeforeUi` if no water draw occurred).
    - `ShadowBeforeUi` / `War3ShadowReceiverPass` exposes a clean callback or hook `extraShadowCasters` so glTF meshes render directly into each CSM cascade depth pass -> real glTF shadows on War3 terrain!
- **Scene Manifest (`WarVK/cinematic_scene.json`)**:
  - Defines `assets` (path to `.glb`/`.gltf`, `upAxis`, `normalStrength`, `subsurfaceStrength`, `windSway`, `castShadow`) and `instances` (`asset`, `pos: [x,y,z]`, `rotDeg: [rx,ry,rz]`, `scale: [sx,sy,sz]`, `tint: [r,g,b]`), plus optional `proceduralTestScene: true` that spawns a normal-mapped stone pillar + golden sphere + backlit foliage cluster at configurable world coordinates for zero-asset-download testing!

---

### Module E: Cinematic Director, Camera Override, Timeline Sequencer & Clean Before-UI Frame Dumper
Files:
- `tools/render_host/dxvk_core/nextgen/cinematic_director.h` / `.cpp`
- `tools/render_host/dxvk_core/nextgen/wic_image_io.h` / `.cpp` (Windows WIC PNG/JPEG decode + lossless BGRA->PNG encode, COM init safely managed on owner thread)
- `subprojects/war3fx/shaders/war3_cinematic_grade.frag` (optional final Before-UI cinema pass: AgX / ACES filmic tonemapping, subtle color grade lift/gamma/gain, vignette, optional 2.39:1 / 16:9 letterbox bars)

Technical Details:
- **Timeline (`WarVK/cinematic_timeline.json`)**:
  - Array of keyframes sorted by `t` (seconds), interpolated with smooth **Catmull-Rom** (for vectors/camera positions/targets) and **Cubic Hermite / Smoothstep** (for scalars & angles with shortest-arc azimuth wrap!).
  - Supports overriding:
    - `camera`: `{ enabled, eye: [x,y,z], target: [x,y,z], up: [0,0,1], fovDeg, nearZ, farZ, rollDeg }`
    - `sun`: `{ elevationDeg, azimuthDeg, intensity, warmthTint: [r,g,b], angularRadiusDeg }`
    - `moon`: `{ elevationDeg, azimuthDeg, phase, intensity }`
    - `stars`: `{ intensity }`
    - `atmosphere`: `{ rayleighScale, mieScale, mieAnisotropy, ozoneScale, horizonWarmGlow, aerialPerspectiveStrength }`
    - `clouds`: `{ enabled, coverage, density, baseZ, topZ, warmScatterTint: [r,g,b], warmScatterStrength, silverLining, windSpeedXY: [vx,vy], cirrusCoverage }`
    - `volumetric`: `{ overrideEnabled, intensity, density, anisotropy, tint: [r,g,b] }`
    - `grade`: `{ exposure, bloomIntensity, tonemap: "aces"|"agx"|"none", saturation, contrast, vignette, letterboxAspect }`
- **Camera Override Propagation**:
  - When `camera.enabled == true`, builds D3D9-compatible row-major `view` and `projection` matrices (matching War3's Z-up right-handed/left-handed convention — verify exact handedness against `WaterInPlace::fillUniform` and `War3ShadowReceiverPass`!) and injects them consistently into:
    1. `D3D9Backend` fixed-function world draws (non-`PositionT` vertices).
    2. `WaterInPlace` uniform (`view`, `viewProj`, `invViewProj`, `camera`).
    3. `ShadowBeforeUi` (`packet.camera`), `SkyAtmospherePass`, `VolumetricCloudsPass`, `War3VolumetricLightPass`, and `GltfScenePass`!
  - Note: Keep `camera.enabled = false` supported too so JASS-driven cameras work seamlessly while Timeline controls atmosphere/clouds/sun/grade!
- **Deterministic Offline Frame Dumper**:
  - Enabled when `capture.enabled == true` (or env `WARVK_CINEMATIC_CAPTURE_DIR` set).
  - Parameters: `outputDir`, `fps` (default 60), `startTime`, `endTime`, `maxFrames`, `beforeUi` (default `true` — captures `owner.color` right at the end of `BeforeUi`, post-AA/Bloom/Grade, BEFORE War3 UI draws -> 100% pure HUD-free cinema frames!), `warmupFrames` (default 4, lets temporal buffers settle before frame 0).
  - Advances timeline by exact `1.0 / fps` per captured frame, issues GPU copy + timeline wait on owner thread, encodes lossless PNG via WIC (`frame_000001.png` ...), and writes `capture_manifest.json` on completion or shutdown.
  - Also supports `hideUiOverlay: true` in config so live preview suppresses post-`BeforeUi` 2D HUD draws cleanly.

---

## 3. Phased Execution & Mandatory Verification Gates

Execute cleanly in staged checkpoints, verifying compilation and tests after each stage:

1. **Stage 1 (Foundation + Sky Atmosphere + Water Sky Reflection Hook)**:
   - Implement Module A (JSON, live config, GLSL hot-reload) + Module B (Hillaire 2020 Transmittance/MultiScatter/SkyView LUTs + Sky/Sun/Moon/Stars/Aerial Perspective composite + opt-in WaterInPlace sky reflection binding) + `wic_image_io`.
   - Build `warvk-d3d9-host-dev.exe` (`ninja -n` clean).
2. **Stage 2 (Volumetric Sea of Clouds + Cinema Grade)**:
   - Implement Module C (3D Perlin-Worley noise gen + multi-octave warm-red sunrise cloud raymarch + depth soft-fade + half-res temporal / full-res cinema mode + cirrus layer) + `war3_cinematic_grade.frag` (ACES/AgX).
   - Build `warvk-d3d9-host-dev.exe` (`ninja -n` clean).
3. **Stage 3 (64-Bit glTF 2.0 / GLB + Tangent-Space Normal Mapping PBR + Instancing + CSM Integration)**:
   - Implement Module D (`.glb`/`.gltf` loader, WIC texture decode, tangent frame generator, GPU instancing, PBR + Normal Map + Sky IBL + Foliage SSS shader, pre-water draw hook, CSM shadow caster hook, procedural normal-mapped test scene fixture).
   - Build `warvk-d3d9-host-dev.exe` (`ninja -n` clean).
4. **Stage 4 (Cinematic Director, Camera Override, Timeline Sequencer & Before-UI Offline Frame Dumper)**:
   - Implement Module E (`cinematic_director`, Catmull-Rom timeline interpolation, consistent camera override, deterministic Before-UI PNG frame dumper, optional UI suppression).
   - Build `warvk-d3d9-host-dev.exe` (`ninja -n` clean).
5. **Stage 5 (Comprehensive Verification & Real-Game Sandbox Proof)**:
   - **Static & Unit Tests**:
     - Run existing static tests: `AutoTest/test_water_inplace_static.py`, `AutoTest/test_water_shadow_static.py`, `AutoTest/test_water_surface_static.py`, `AutoTest/test_proxy_mode_lifecycle_static.py`, `AutoTest/test_proxy_overlay_static.py` -> ALL MUST PASS.
     - Add & run `AutoTest/test_nextgen_render_stack_static.py` (verifies all new shaders compile with `glslangValidator`, UBO/binding parity, default-OFF guardrails) AND a runnable C++ unit test target in `tools/render_host/dxvk_core/meson.build` (`warvk-nextgen-unit-test`) covering:
       - JSON parser edge cases + config load/defaults.
       - Timeline Catmull-Rom / angle wrap interpolation.
       - In-memory synthetic `.glb` binary build -> parse -> tangent generation -> WIC PNG encode/decode roundtrip!
   - **Real-Game Isolated Sandbox Visual Verification** (acquire `game` lock via `lock.py`!):
     - Run `AutoTest/run_x64_game_proxy_probe.py` (or a small wrapper using it with `build64_render_host_f16_20261119_a/tools/render_host/dxvk_core/warvk-d3d9-host-dev.exe`):
       - **Case 1 (Default OFF)**: Confirm zero regression on normal gameplay.
       - **Case 2 (Next-Gen Showcase ON)**: Use a temporary test `cinematic_config.json` with sunrise elevation (`+2.5°`), volumetric sea of clouds enabled, `proceduralTestScene: true` (normal-mapped stone pillar + golden PBR sphere), and `offline_capture` writing 2–3 Before-UI clean PNG frames to `AutoTest/artifacts/nextgen_smoke/`.
       - Confirm non-black, non-NaN, visually distinct sky + sun + clouds + normal-mapped PBR asset + clean HUD-free PNG output!
   - **Handoff Report**:
     - Write `docs/agent-history/2026-11-22-gurre-lieder-backend-handoff.md` documenting:
       - Every file added/modified, exact build SHA-256 of `warvk-d3d9-host-dev.exe`, `ninja -n` status.
       - Complete JSON schema examples for `cinematic_config.json`, `cinematic_scene.json`, and `cinematic_timeline.json` so 夏衍思 can immediately wire up the *Gurre-Lieder* scene & stylize the shaders!
       - Exact test results, sandbox capture paths, and any remaining limitations or caveats.
