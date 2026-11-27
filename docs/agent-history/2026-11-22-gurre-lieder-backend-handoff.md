# Gurre-Lieder cinematic backend handoff

**2026-11-22 · Xia Yansi (夏衍思) and Qiling (祈澪) · Warcraft III 1.27a · x64 development host**

The local candidate is `build64_render_host_f16_20261119_a/tools/render_host/dxvk_core/warvk-d3d9-host-dev.exe`, **8,970,240 bytes**, SHA-256 **`42D13396373205086D2FDF3BBDC2FA414EDE7229A9DAC6042511B69653362503`**. The first showcase frame is at [frame_000001.png](../../AutoTest/artifacts/nextgen_smoke/on-05/frames/frame_000001.png). The [capture manifest](../../AutoTest/artifacts/nextgen_smoke/on-05/frames/capture_manifest.json) associates all three images with the host frame serials, times, dimensions and floating-point checks.

Base commit `aebc14beed33772d0e4e0ca48d24e0f473412d8b`. The changes are in the working tree. The [director's specification](../plan/2026-11-22-gurre-lieder-nextgen-render-stack.md) defines the artistic target. This handoff covers the rendering backend and its procedural sunrise fixture. The lake, forest, mountain set, lighting choreography, and final film take remain artistic work.

## Start a look-development session

Editor-readable JSON Schemas accompany the three examples. The timeline references the look groups in the config schema. The host also checks cross-field constraints such as ordered near/far planes, positive cloud thickness, unique asset IDs, resolvable instance references, and distinct key times. [Config schema](../../tools/render_host/dxvk_core/nextgen/cinematic_config.schema.json) · [Scene schema](../../tools/render_host/dxvk_core/nextgen/cinematic_scene.schema.json) · [Timeline schema](../../tools/render_host/dxvk_core/nextgen/cinematic_timeline.schema.json)

The x64 host reads the absolute filename in `WARVK_CINEMATIC_CONFIG` first. The fallback is `WarVK/cinematic_config.json` relative to the **game executable**. A missing or initially disabled config skips construction of the cinematic runtime. Enable the file before launching a look-development session. In an already-enabled session, save the config, scene, or timeline to update the running look. The owner thread checks timestamps every 250 ms and retains the last valid state after a rejected edit. Asset paths are relative to the scene manifest. Config paths are relative to the config file.

The three JSON examples below work together, require no downloaded model, and capture the sunrise at 102 seconds. Choose a fresh capture directory for each take. Existing frame names and manifests are protected. For interactive scrubbing, disable capture and set `scrubTime` to the desired second. A negative scrub time plays the timeline in real time. Disabling the camera override lets the game's camera or a JASS camera drive these same effects.

### cinematic_config.json

```json
{
  "enabled": true,
  "scene": "cinematic_scene.json",
  "timeline": "cinematic_timeline.json",
  "shaderHotReload": true,
  "hideUiOverlay": false,
  "scrubTime": -1,
  "camera": {
    "enabled": true, "eye": [0, -1050, 825], "target": [0, 800, 760],
    "up": [0, 0, 1], "fovDeg": 54, "nearZ": 4, "farZ": 25000, "rollDeg": 0
  },
  "sun": {
    "elevationDeg": 2.5, "azimuthDeg": 90, "intensity": 10,
    "warmthTint": [1, 0.96, 0.91], "angularRadiusDeg": 0.27, "timeOfDay": 6.17
  },
  "moon": {
    "elevationDeg": 30, "azimuthDeg": -80, "angularRadiusDeg": 0.29,
    "phase": 0.8, "intensity": 0.8, "albedo": 0.65
  },
  "stars": {"intensity": 1},
  "atmosphere": {
    "enabled": true, "rayleighScale": 1, "mieScale": 1, "mieAnisotropy": 0.8,
    "ozoneScale": 1, "baseAltitudeKm": 0.1, "seaLevelZ": 0, "worldToKmScale": 0.001,
    "aerialPerspectiveStrength": 1, "aerialPerspectiveHeightFalloff": 8,
    "horizonWarmGlow": 1, "skyThreshold": 0.999995
  },
  "clouds": {
    "enabled": true, "fullRes": false, "baseZ": 260, "topZ": 580,
    "coverage": 0.71, "density": 1.15, "noiseScale": 0.0011, "windSpeedXY": [3, 1],
    "primarySteps": 56, "lightSteps": 6, "terrainSoftFadeDist": 160,
    "warmScatterTint": [1, 0.21, 0.07], "warmScatterDepthStrength": 1,
    "deepShadowTint": [0.11, 0.14, 0.25], "ambientSkyBounce": 0.25,
    "gForward": 0.75, "gBack": -0.25, "silverLiningIntensity": 0.8,
    "valleyCenterXY": [0, 0], "valleyRadius": 0, "summitClearRadius": 0,
    "cirrusAltitudeZ": 1800, "cirrusCoverage": 0.42, "cirrusIntensity": 0.25
  },
  "volumetric": {
    "overrideEnabled": false, "intensity": 1, "density": 0.25,
    "anisotropy": 0.08, "tint": [1, 1, 1]
  },
  "grade": {
    "exposure": 0, "bloomIntensity": 0, "tonemap": "aces", "saturation": 1, "contrast": 1,
    "vignette": 0, "letterboxAspect": 2.39, "lift": [0, 0, 0],
    "gamma": [1, 1, 1], "gain": [1, 1, 1]
  },
  "capture": {
    "enabled": true, "outputDir": "take-001", "fps": 60, "startTime": 102,
    "endTime": 0, "maxFrames": 3, "beforeUi": true, "warmupFrames": 4, "verifyFinite": true
  }
}
```

- Optional strings `shaderSourceDir` and `glslangValidator` override the checkout shader directory and compiler. The built-in compiler search uses the Vulkan SDK and then PATH. `WARVK_SHADER_HOT_RELOAD=1` also enables source watching. The live water variant composes its editable template with the original fixed-function fragment source from the development checkout.
- `WARVK_CINEMATIC_CAPTURE_DIR` selects an output directory and enables capture in an active configuration. It also supports capture using defaults when the config file is absent. A config explicitly set to `"enabled": false` takes precedence.
- World positions, distances, cloud heights and wind speeds use game world units and units per second. Angles use degrees. Azimuth zero points along +X, 90 along +Y. `camera.fovDeg` is vertical. `sun.timeOfDay` is an optional hour in [0,24], defaulting to `6 + elevationDeg / 15`. `grade.exposure` uses stops. Tone-map values are `aces`, `agx`, and `none`. Set `letterboxAspect` to zero for the full target.
- Cloud half-resolution defaults to 32 primary/4 light samples. Full resolution defaults to 96/7 and accepts 64–128/6–8. Omit the example's explicit step counts when switching quality, or change both counts to suit. The aliases `warmScatterStrength` and `silverLining` are accepted. Zero valley or summit radius disables the corresponding mask. Cloud phase uses separate forward and back lobes. The existing WarVK Froxel executor accepts directional anisotropy from 0 to 0.22. The config validates that range.
- Capture defaults are 60 fps, four warmup world frames, start time zero, and zero for both stop limits. `maxFrames: 0` and `endTime: 0` each disable their respective limit. The end time is inclusive. `beforeUi` must be true. `verifyFinite` is an optional capture diagnostic, default false. It copies and scans the atmosphere LUTs and active cloud noise, weather, radiance, distance and resolved history. The manifest records the number of checked float components per frame.
- `hideUiOverlay` controls live post-BeforeUi draws. Offline captures are taken before those draws even when live HUD preview is enabled. Setting `camera.enabled` false, `clouds.enabled` false, or `volumetric.overrideEnabled` false selects each subsystem independently within a cinematic session.

### cinematic_scene.json

```json
{
  "assets": [],
  "instances": [],
  "proceduralTestScene": true,
  "proceduralOrigin": [0, -265, 645],
  "proceduralScale": [1, 1, 1],
  "proceduralNormalStrength": 1
}
```

To add an artist-supplied model, populate the two arrays with entries like the following. The example path refers to an asset supplied by the scene author. An instance references its asset ID. Relative external buffers and images resolve from the model directory.

```json
{
  "assets": [
    {
      "id": "pine", "path": "models/pine.glb", "upAxis": "Y", "normalStrength": 1,
      "subsurfaceStrength": 0.55, "subsurfaceColor": [1, 0.5, 0.2],
      "windSway": 0.35, "castShadow": true
    }
  ],
  "instances": [
    {"asset": "pine", "pos": [360, -250, 630], "rotDeg": [0, 0, 27],
     "scale": [1, 1, 1], "tint": [0.94, 1, 0.88]}
  ]
}
```

`name` is also accepted for an asset ID. Axis values are `Y` (default) and `Z`. Mesh instances share vertex/index storage and are batched by primitive and winding. Scale must produce a nonsingular transform. Base/emissive colors are decoded from sRGB, normal/MR/occlusion texture channels are linear. The loader supports static triangle primitives, UV set 0, vertex color, matrix/TRS hierarchies, interleaved/normalized accessors, external buffers, local files, base64 data URIs and WIC images. Sparse accessors and required glTF extensions are rejected. glTF animation, skeletal skinning, morph playback, additional UV sets, and compressed extensions have no playback implementation in this delivery.

### cinematic_timeline.json

```json
[
  {"t": 0,
   "camera": {"enabled": true, "eye": [0,-1050,320], "target": [0,800,330]},
   "sun": {"elevationDeg": -15, "azimuthDeg": 78, "intensity": 5},
   "stars": {"intensity": 1.5}, "moon": {"phase": 0.85},
   "clouds": {"coverage": 0.26, "cirrusCoverage": 0.12},
   "grade": {"exposure": 0.35}},
  {"t": 60,
   "camera": {"eye": [0,-1050,620], "target": [0,800,610]},
   "sun": {"elevationDeg": -3, "azimuthDeg": 84},
   "clouds": {"coverage": 0.51}},
  {"t": 102,
   "camera": {"eye": [0,-1050,825], "target": [0,800,760]},
   "sun": {"elevationDeg": 2.5, "azimuthDeg": 90, "intensity": 10},
   "stars": {"intensity": 1}, "clouds": {"coverage": 0.71, "cirrusCoverage": 0.42},
   "grade": {"exposure": 0}}
]
```

Each field is a sparse track. Its first/last value holds outside the keyed interval. Scalar transitions use cubic Hermite easing, with shortest-arc azimuth and roll. Vectors use Catmull–Rom tangents weighted by actual key times. Boolean and string values step at keys. Duplicate timestamps and incompatible field types reject the staged revision. The same look-field names shown in the config work under `camera`, `sun`, `moon`, `stars`, `atmosphere`, `clouds`, `volumetric`, and `grade`. Capture, asset lists and compiler locations are session settings.

## Renderer and integration boundaries

| Owner | Integration and lifetime |
|---|---|
| Director and config | The world-entry marker advances the clock. The host consumes the first usable fixed-function world camera on its open command list. It updates LUTs ahead of that world draw and falls back at water/BeforeUi when camera data arrives later. Source projection handedness selects the cinematic camera basis and mesh winding. PositionT and post-world UI stay in their original coordinate system. |
| Atmosphere and water | Transmittance 256×64, multiple scattering 32×32, and sky view 192×108 use RGBA16F. Medium changes invalidate optical LUTs. Sun, altitude and glow changes invalidate the sky view. The stock water program and the opt-in sky program are separate. Physical water binds sky view at 35, the row-major frame block at 36, and transmittance at 37. |
| Cloud pass | A periodic noise generator creates 128³ base, 32³ detail and 512² weather fields. The slab march stops at reconstructed scene depth and integrates four scattering octaves plus cirrus. Half resolution reprojects the prior image using the first moment of cloud distance and clamps to the current neighborhood. Map changes and config revisions invalidate history. Full resolution bypasses temporal reuse. |
| glTF | Main draws write host color/depth before the first water snapshot, with a no-water fallback at BeforeUi. The renderer admits up to eight nearest point lights from records already available for this frame. Opaque and masked geometry, committed instance transforms and alpha UVs enter the existing CSM replay validator before the frame scene is sealed. It renders the game's cascades. The dedicated glTF shadow shaders also provide the masked camera-depth prepass. The existing screen-space receiver shadows glTF pixels. |
| BeforeUi | The order is shadow receiver, sky and aerial perspective, clouds, existing volumetric light, existing screen effects, grade, then GPU copy. WIC encodes BGRA after the owning submission completes. The host writes numbered PNGs and atomically replaces the manifest. An interrupted sequence retains its completed frames. |
| Live shaders | Each shader keeps its registered DXVK object until a compile and structural interface check succeed. Shared GLSL edits invalidate loaded stages. The sampler uses DXVK's pushed sampler-heap index (set 1/binding 15). Replacement water shaders inherit the stock fixed-function layout. Vulkan/DXVK retain resources referenced by outstanding work. |

The frame block is 560 bytes (three row-major matrices followed by 23 vec4 fields). glTF vertices are 64 bytes, instance records 80 bytes, and the material block 336 bytes. D3D reconstruction uses row vectors, Z-up, the actual viewport and its near/far direction. The film grade runs on the host's BGRA8 UNORM target. Optical LUTs and cloud history retain half-float precision. A bright highlight already clipped in the game target cannot be recovered by increasing final grade exposure.

## Source inventory

All paths below are relative to the project root. Brace groups enumerate paired files.

The inventory includes the three `cinematic_{config,scene,timeline}.schema.json` files beside the C++ modules. File-level SHA-256 identities cover all 58 implementation, shader, schema and test files, plus both built executables. [File identities](../../AutoTest/artifacts/nextgen_smoke/source-identities.json)

| Location | Files |
|---|---|
| `tools/render_host/dxvk_core/nextgen/` | `nextgen_json.{h,cpp}`, `nextgen_config.{h,cpp}`, `shader_hot_reload.{h,cpp}`, `cinema_gpu.{h,cpp}`, `sky_atmosphere_pass.{h,cpp}`, `volumetric_clouds_pass.{h,cpp}`, `gltf_loader.{h,cpp}`, `procedural_scene.cpp`, `gltf_scene_pass.{h,cpp}`, `cinematic_director.{h,cpp}`, `wic_image_io.{h,cpp}`, `nextgen_runtime.{h,cpp}` |
| `tools/render_host/dxvk_core/` | `d3d9_backend.{h,cpp}`, `d3d9_host_main.cpp`, `shadow_before_ui.{h,cpp}`, `water_in_place.{h,cpp}`, `meson.build` |
| `subprojects/war3fx/` | `meson.build` |
| `subprojects/war3fx/shaders/` | `war3_cinematic_frame.glsl`, `war3_cinematic_sampler.glsl`, `war3_sky_common.glsl`, `war3_sky_transmittance.comp`, `war3_sky_multiscatter.comp`, `war3_sky_view.comp`, `war3_sky_composite.frag`, `war3_water_in_place.frag.in`, `war3_cloud_noise_gen.comp`, `war3_volumetric_clouds.comp`, `war3_volumetric_clouds_temporal.comp`, `war3_volumetric_clouds_composite.frag`, `war3_cinematic_grade.frag`, `war3_gltf_vertex.glsl`, `war3_gltf_material.glsl`, `war3_gltf_pbr.{vert,frag}`, `war3_gltf_shadow.{vert,frag}` |
| `AutoTest/` | `test_nextgen_unit.cpp`, `test_nextgen_render_stack_static.py`, `run_nextgen_smoke.py`, `run_nextgen_off_parity.py` |
| `docs/agent-history/` | This handoff. |

## Build and executable test receipts

LLVM-MinGW x86_64 and Vulkan SDK Bin were prepended to PATH. Builds used BelowNormal priority, `ninja -j2`, and the provided cooperative build lease. Private game runs acquired the game lease. The installed lock script takes positional arguments, e.g. `acquire build astra-gurre 600`, with a matching release in `finally`.

| Checkpoint | Host SHA-256 | Result |
|---|---|---|
| 1 · config, sky, water | `7A120A900476B99BE0097FE64CBDF62704A4A4890D6D983DC229989D2270DE54` | Built. [Dry run](../../AutoTest/artifacts/nextgen_smoke/dry-1.log) |
| 2 · clouds and grade | `257697A0D6CE4F9C7302F5B9D31C5DA93ABF5CDEB06518519A4A59F3AF2735DD` | Built. [Dry run](../../AutoTest/artifacts/nextgen_smoke/dry-2.log) |
| 3 · glTF and CSM | `804D2C1BFA75F96217B68A61E142A030912524A54CE304699ED46E3D12068610` | Built. [Dry run](../../AutoTest/artifacts/nextgen_smoke/dry-3.log) |
| 4 · director and capture | `2DB7382C154B6A5E53026057BE1E586EB50548A577BEBE35262A38CAA33092EF` | Built. [Dry run](../../AutoTest/artifacts/nextgen_smoke/dry-4d.log) |
| 5 · integrated candidate | `42D13396373205086D2FDF3BBDC2FA414EDE7229A9DAC6042511B69653362503` | Host and unit target built, `ninja: no work to do.` [Build](../../AutoTest/artifacts/nextgen_smoke/build-verified.log) · [Dry run](../../AutoTest/artifacts/nextgen_smoke/dry-verified.log) |

- All **300 existing static scripts plus the new script passed**. The run reported **1,736 unittest cases** across 301 scripts. The named Water in-place, water-shadow, water-surface, proxy lifecycle and proxy overlay suites passed **15 + 16 + 7 + 15 + 13 = 66** cases. The new three-test suite compiles and validates all 13 new stages, inspects compiled bindings, matrix stride/major order, UBO offsets, both water descriptor sets and the default-off/BeforeUi source ordering. [Full machine-readable output](../../AutoTest/artifacts/nextgen_smoke/final-static.json)
- `warvk-nextgen-unit-test: 40 checks passed`. Meson reported both configured x64 tests passed, zero failures. The unit exercises strict JSON, last-good and sidecar recovery, sparse interpolation and angle wrap, both projection handednesses with forward and reversed depth, a synthetic interleaved GLB with generated tangents, a byte-exact WIC PNG round trip, and incomplete capture recovery. [Unit output](../../AutoTest/artifacts/nextgen_smoke/unit-final.log) · [Meson](../../AutoTest/artifacts/nextgen_smoke/unit-final-meson.log)
- Compiling the HEAD and working-tree stock Water v4 fragment templates against the identical fixed-function shader yielded the same SPIR-V SHA-256, `ECDF7B2277B111DAEEBE822D6BE117E4122D4C897522938F9C7FC164B51DDA55`. [Comparison](../../AutoTest/artifacts/nextgen_smoke/stock-water-parity.json)

## Isolated game and capture evidence

The untargeted dry run for the entire x64 build directory also reported `ninja: no work to do.` The executable unit target is 1,810,432 bytes, SHA-256 `24082ED509CBAE0AE612D5BDCF0ACBACBEBA94D242A678AFEE608836B10F341C`. The existing static scripts that run frozen x86 CPU fixtures used `WARVK_CPU_TEST_BUILD_DIR=E:/WarVK-Builds/v1.30.00-release-20261121/build32-tests`. [Full-directory dry run](../../AutoTest/artifacts/nextgen_smoke/dry-verified-all.log)

All game cases use the frozen f8 front end `14E995B67B7435ABB5535F0019E855077D5F50EEBD602885CA0D0C0600609AB4`, product DLL `EC87666CD689EA3F6C58185F44BED7D385601FD84A8596ADA9B90C33B0EFE778`, and Lost Temple `E305AC0B9360B36A052A27F9BA4538EDDF0C3F7EC5BB3C20D4B01416733BFFA4`. The runner creates a private game copy and private desktop and checks protected identities after exit. It did not deploy to the player install.

| Final host, Lost Temple | Gameplay draws | Retired presents | Shadow maps / receiver draws | Refused commands / rejected replays / live resources on exit |
|---|---:|---:|---:|---:|
| [Default OFF](../../AutoTest/artifacts/nextgen_smoke/off-03/probe/receipt.json) | 4,978,138 | 18,934 | 17,825 / 17,825 | 0 / 0 / 0 |
| [Showcase ON](../../AutoTest/artifacts/nextgen_smoke/on-05/probe/receipt.json) | 4,380,807 | 16,659 | 15,705 / 15,705 | 0 / 0 / 0 |

Both game and host exited normally. The OFF run made 124,775 in-place water draws with zero fallbacks. ON made 109,935 with zero fallbacks. The ON CSM hook admitted all three fixture casters, including one masked caster. After capture the running host rejected malformed JSON, accepted the restored revision, retained the working grade after an intentional GLSL compiler error, and live-replaced both grade and cinematic water after valid edits. The adapter was an NVIDIA GeForce RTX 4060 Ti. [Host diagnostic log](../../AutoTest/artifacts/nextgen_smoke/on-05/probe/host.log.2) · [Reload receipt](../../AutoTest/artifacts/nextgen_smoke/on-05/reload-proof.txt)

| BeforeUi lossless BGRA → PNG, 1902×963 | Timeline (s) | Source frame | SHA-256 |
|---|---:|---:|---|
| [Frame 000001](../../AutoTest/artifacts/nextgen_smoke/on-05/frames/frame_000001.png) | 102 | 5 | `DA11C712A000D17FF199822068AC48E5027BF03D06AD0206767DFE3DD33653E5` |
| [Frame 000002](../../AutoTest/artifacts/nextgen_smoke/on-05/frames/frame_000002.png) | 102.01666666666667 | 6 | `3B05CAB104F30FA6762D96276070D3C3F5D86B370A1C7A0D56F4B6D7FFFD814A` |
| [Frame 000003](../../AutoTest/artifacts/nextgen_smoke/on-05/frames/frame_000003.png) | 102.03333333333333 | 7 | `1AF61169BD88F6582E59B6115C52FA0755D21EA7B8F4C8201D93FC55E14FDC61` |

Each frame passed a GPU readback scan of **13,846,270 FP16/FP32 components**, with zero infinity or NaN detections. The original PNG, manifest and config are together inside `on-05`. The frozen x86 front end still chooses the War3 world draw list. The host can reposition only the War3 geometry the game submits. Native glTF assets have their own host scene. BLEND materials use sorted instances within each primitive batch and batch depth ordering across primitives. Overlapping transparent geometry across batches can require artistic ordering.

The first short probes (`off-01` and `on-01`) closed before game-ready. A longer early ON probe (`on-02`) exposed a DXVK sampler-layout error. `on-03` verified the sampler fix. Its first frame showed an overly flat cloud deck. The revised shader varies the cloud ceiling with growth noise and extends its sunward light march. Inspection of `on-04` confirmed separated lit billows and shaded troughs. The final `on-05` overview shows the near-horizon sun disc and a backlit sphere, column and masked foliage. It has clean letterbox bars and a HUD-free foreground. The independent normal-map crop is the material check for this strongly backlit shot. [Final overview](../../AutoTest/artifacts/nextgen_smoke/on-05/review.png)

The OFF architecture performs a startup config discovery and nullable-owner dispatch checks. It allocates zero next-gen GPU resources and issues zero next-gen passes when the mode is absent. The fixture comparisons establish pixel parity on this adapter and workload. They do not establish a universally zero CPU-cycle delta or player acceptance.

Eight additional paired runs alternated which host ran first. All 504 comparisons (8 × 63 complete BGRA frames) were identical. The table gives the median of the eight per-arm frame times reported by the frozen x86 fixtures, in microseconds. No tested arm had a higher candidate median. The observations were noisy, including a 5,773.1 µs world-only release outlier. These measurements support a bounded default-OFF regression check. [Raw rounds, ranges and paired deltas](../../AutoTest/artifacts/nextgen_smoke/timing/summary.json)

| Frozen fixture workload | Released host, µs | Final candidate, µs |
|---|---:|---:|
| Effects fixture, world only | 506.85 | 497.50 |
| Effects fixture, effects enabled | 697.55 | 610.30 |
| Shadow fixture, world only | 538.75 | 524.65 |
| Shadow fixture, shadows enabled | 700.65 | 593.30 |

## Independent controls and visual review

| Question | Observation on the final host |
|---|---|
| Does ordinary gameplay still draw the same pixels? | The frozen f8 front end drove both the released x64 host (`5C0645B808819076A82784A01E4232CBAC18093BBFDCBF6380492FF565A80C51`) and the final candidate. All 11 screen-effects and 52 shadow fixture frames matched byte for byte across the complete BGRA images. The OFF game screenshot shows the Lost Temple buildings, units, trees, minimap and HUD. [All 63 image hashes](../../AutoTest/artifacts/nextgen_smoke/off-parity-02/receipt.json) · [Default gameplay](../../AutoTest/artifacts/nextgen_smoke/off-03/review.png) |
| Is the cloud deck rendered? | Holding camera and time fixed and disabling clouds removes the warm billows. All pixels in the foreground rectangle (38,558)–(570,818), with the upper endpoints exclusive, changed. Mean absolute RGB difference was 77.65 on an 8-bit scale. [Clouds disabled](../../AutoTest/artifacts/nextgen_smoke/clear-02/frames/frame_000001.png) |
| Does the tangent normal change the material? | With only `proceduralNormalStrength` changed from 1 to 0, 82.07% of pixels changed in the interior column crop (1034,346)–(1080,515). Its mean absolute RGB change was 1.173 and its maximum channel difference was 18. The surrounding cloud control region was identical. The sphere received no normal-map change and its mean difference was 0.027. The full-density crops show relief on the normal-mapped column and a smooth surface in the control. [Paired crops](../../AutoTest/artifacts/nextgen_smoke/visual-controls.png) · [Numeric measurements](../../AutoTest/artifacts/nextgen_smoke/visual-control-metrics.json) |
| Do native Froxels, full-resolution clouds and the game camera work together? | With camera override disabled and AgX grading, the game reported Froxel backend 2 and a recorded volumetric composite. The full-resolution 64/6 cloud run checked 18,878,962 finite components per captured frame. Its 5,384 presents retired normally. Post-Present frame 3,584 shows a terrain scene in dense mist with the live HUD suppressed. The original game viewport still determines the portion of the target containing submitted terrain. [Game receipt](../../AutoTest/artifacts/nextgen_smoke/froxel-02/probe/receipt.json) · [Capture](../../AutoTest/artifacts/nextgen_smoke/froxel-02/frames/frame_000001.png) · [Live present](../../AutoTest/artifacts/nextgen_smoke/froxel-02/review-present.png) |
| Do real file assets reach the shaders and shared shadow scene? | The side-lit material fixture loads an external `.gltf` with a separate BIN/PNG and a `.glb` with a WIC-decoded embedded PNG. Two placements share the GLB primitive. The host logged five primitive batches and six admitted casters, one masked, zero refusals. The image shows two repeated panels and a separate third panel, the gold sphere's specular highlight, the column relief, and the masked leaves. [Scene manifest](../../AutoTest/artifacts/nextgen_smoke/material-01/cinematic_scene.json) · [Material image](../../AutoTest/artifacts/nextgen_smoke/material-01/frames/frame_000001.png) · [Host log](../../AutoTest/artifacts/nextgen_smoke/material-01/probe/host.log.2) |

The renderer's warmup and 60 fps clock are deterministic for cinematic state. Warcraft's own simulation and scheduling continue independently. Intake of point lights obeys frame-record arrival order. During editing, shader compilation and WIC capture run synchronously on the owner thread. Float auditing adds GPU transfers and a CPU scan only on requested captured frames. Night-sky art, artist-authored GLBs, and verification across other adapters remain outside the reviewed shots.

### Reproducing the checks

From this checkout, the commands below validate the preserved raw results. Substitute an unused run number and omit `--verify-only` for a fresh isolated game run. The wrapper acquires and releases the game lease. Its `--exercise-reload` mode edits private fixture copies after the capture. The enhanced verifier reads the full shadow record from the host log because the generic probe receipt shortens long JSON lines for display.

```powershell
python AutoTest/run_nextgen_smoke.py off 3 --verify-only
python AutoTest/run_nextgen_smoke.py on 5 --verify-only
python AutoTest/run_nextgen_smoke.py no-clouds 2 --verify-only
python AutoTest/run_nextgen_smoke.py flat-normal 2 --verify-only
python AutoTest/run_nextgen_smoke.py froxel 2 --verify-only
python AutoTest/run_nextgen_smoke.py material 1 --verify-only
meson test -C build64_render_host_f16_20261119_a --no-rebuild --print-errorlogs
```

The three local JSON Schemas passed Draft 2020-12 validation. Their four handoff examples and 15 final fixture JSON files also validated with local reference resolution. The host itself has no JSON Schema runtime dependency. [Schema validation](../../AutoTest/artifacts/nextgen_smoke/schema-validation.json) · [Verified world-frame receipts](../../AutoTest/artifacts/nextgen_smoke/verified-cases.json)
