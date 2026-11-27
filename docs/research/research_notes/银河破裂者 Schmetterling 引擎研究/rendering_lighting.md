# The Riftbreaker (银河破裂者) / Schmetterling engine: real-time rendering and lighting

Research date: 2026-11-24. Primary sources are EXOR Studios' own writing (exorstudios.com blog, Piotr Bomak's Game Developer blog posts, GPUOpen co-authored article) and developer interviews (Paweł Lekki, COO, via Wccftech). Secondary: Wccftech, player.one, gamespress (press release), Intel support KB, ProtonDB/SteamDeckHQ (community).

---

## 1. Engine lineage and graphics APIs per platform

### Takeaway
Schmetterling is EXOR's in-house engine built around the OGRE renderer behind an "EXOR Abstraction Layer"; "Schmetterling 2.0" is the PBR-era rewrite made for The Riftbreaker. On PC it ships a DirectX 12 path (DXR for ray tracing) plus a DirectX 11 path selectable in config; EXOR explicitly chose DX12 over Vulkan in 2020. There is no evidence of a native Vulkan or native Linux renderer; Linux/Steam Deck players run the Windows build through Proton.

### Cited Findings
- Origin: in 2009 (Zombie Driver) EXOR adopted the MIT-licensed OGRE engine and used only its renderer; everything else (gameplay, tools, platform code) is EXOR's own. As cross-platform needs grew, EXOR built the "EXOR Abstraction Layer" to decouple the engine from any single rendering backend. The engine was used for Zombie Driver and X-Morph: Defense (2017) before The Riftbreaker. "Schmetterling" is German for butterfly, chosen as a joke. — [EXOR Studios, "The Riftbreaker Graphics Over The Years", Piotr Bomak, 2026-07-23](https://www.exorstudios.com/blog/rb-graphics-story)
- "Schmetterling 2.0" was started to add what The Riftbreaker needed, mainly the switch to physically based rendering (2018), replacing Schmetterling 1.0's Phong diffuse/specular model. — [EXOR retrospective, 2026-07-23](https://www.exorstudios.com/blog/rb-graphics-story)
- The Riftbreaker runs on "The Schmetterling Engine 2.0"; ray tracing uses DXR on DirectX 12 Ultimate. EXOR chose DX12 over Vulkan because Vulkan was not available on Xbox or PlayStation and (in Nov 2020, for ray tracing) "only Nvidia hardware supports it on the PC". Before RT the engine used fully real-time shadow mapping with no precomputed shadow maps. — [Game Developer, "Raytraced shadows implementation in The Riftbreaker", Piotr Bomak, 2020-11-30](https://gamedeveloper.com/design/raytraced-shadows-implementation-in-the-riftbreaker)
- Schmetterling 2.0 assumes at least 4 CPU cores and is "highly parallelized"; 8-core next-gen consoles leave room for physics and RT support work; memory is the main limit on world size and simultaneous activity. — [Wccftech interview with Paweł Lekki, 2021-01-30](https://wccftech.com/the-riftbreaker-interview-talking-about-ray-tracing-next-gen-and-more/amp/)
- Platforms at launch (2021-10-14): PC, PS5, Xbox Series X and Series S (console RT details in section 2). Lekki in Jan 2021 called PS4/Xbox One versions optional/post-next-gen and a Switch port unrealistic. — [Wccftech Q&A, 2021-10-13](https://wccftech.com/https-wccftech-com-the-riftbreaker-interview-talking-about-ray-tracing-next-gen-and-more/); [Wccftech interview, 2021-01-30](https://wccftech.com/the-riftbreaker-interview-talking-about-ray-tracing-next-gen-and-more/amp/)
- DX11 path (community-confirmed): ProtonDB users report switching `render_system` from `dx12` to `dx11` in `steamapps/common/Riftbreaker/conf/initial_config_win.cfg`, or choosing DirectX 11 in the game launcher (a `--dx11` flag did not work; `--skip-launcher` afterwards started in DX11). One report cites a DX12-only bug (missing build overlays around ore deposits). — [ProtonDB user report](https://protondb.com/users/1549380906); [ProtonDB user report](https://protondb.com/users/1053846520)
- Steam Deck: SteamDeckHQ rated the game "Playable" (small text), not Verified; EXOR shipped a Steam Deck default preset and a later update set newly added graphics options correctly for Deck. — [SteamDeckHQ, Riftbreaker Steam Deck default settings](https://steamdeckhq.com/news/the-riftbreaker-steam-deck-default-settings/)
- Update 2.0 (4-player co-op, expanded campaign), 2025-08-25: "a few optimization improvements"; PC (Steam, Epic, GOG) first, Windows Store and consoles "at a later date". No rendering features named. — [Wccftech, 2025-08-25](https://wccftech.com/the-riftbreaker-update-2-0-co-op-expanded-campaign/)

### Inferences
- The EXOR Abstraction Layer plus OGRE-derived renderer explains how one code base targets DX11, DX12 and console APIs; consoles presumably use their native APIs (Xbox: D3D12; PS5: Sony's API), but EXOR does not name the PS5 API publicly.
- Because RT is tied to `d3d12_raytracing_support`, the DX11 path can never have RT; DX11 is likely a compatibility fallback (it is what Proton/Steam Deck users fall back to when DX12 misbehaves).

### Gaps
- No primary source names the PS5 graphics API or confirms Xbox uses DXR inline vs pipeline in the console build.
- No primary statement on an official native Linux or Vulkan build; one Wccftech/Proton list search snippet implied Riftbreaker is a "Vulkan title", which contradicts EXOR's own statement and is treated as unreliable.
- Whether last-gen (PS4/Xbox One) versions ever shipped was not confirmed in this pass.

---

## 2. Ray-traced effects: what shipped, implementation, cost, AMD partnership, and later removal

### Takeaway
The Riftbreaker shipped two DXR effects: ray-traced shadows (sun + up to ~4 shadow-casting point lights) and ray-traced ambient occlusion (PC only), built with AMD (GPUOpen RT shadow library and FidelityFX denoiser, RDNA 2 marketing). No RT reflections or RT GI shipped. Implementation is a hybrid raster+DXR design using DispatchRays with shader tables and AnyHit alpha testing, with every animated/dynamic object re-baked into a fresh BLAS each frame. RT roughly halves FPS with both effects. By 2026 EXOR had hidden the RT options entirely because of unresolved driver crashes; they can only be re-enabled via a config key.

### Cited Findings
**Announcement and partnership**
- 2020-11-18 press release (Alpha 4 preview update): "DirectX 12 Ultimate" support with DirectX Raytraced Shadows (DXR, "available on all GPUs that support DXR"), Raytraced Ambient Occlusion (described as a GI approximation; "enabled on AMD Radeon 6000 series" at the time), AMD FidelityFX Variable Shading (VRS) and FidelityFX CAS; made "in partnership with AMD" with "AMD RDNA 2 optimized graphical improvements". Also added a Benchmark mode with a CPU test (base siege, thousands of monsters) and a GPU test for raster and RT. Notes the game uses no baked light maps, so shadows update every frame (example: a comet's moving shadow). — [Gamespress press release, 2020-11-18](https://www.gamespress.com/The-Riftbreaker-adds-support-for-DirectX-12-Ultimate-with-an-impressiv)
- AMD provided the GPUOpen RT shadows library (raycasting solution + denoiser); development hardware was Radeon RX 6000 series (pre-release RX 6800 XT + Ryzen 9 3900X). — [Game Developer RT shadows, 2020-11-30](https://gamedeveloper.com/design/raytraced-shadows-implementation-in-the-riftbreaker)

**RT shadows implementation (Nov 2020)**
- Pass 1 reconstructs world position from the depth buffer and casts rays toward lights; rays from pixels whose normal-mapped normal faces away from the light are discarded. DXR selects hit shaders through the shader table; alpha testing is done in an AnyHit shader that fetches UVs via index buffer + vertex buffer + barycentrics and continues the ray if alpha is below threshold. — [Game Developer RT shadows](https://gamedeveloper.com/design/raytraced-shadows-implementation-in-the-riftbreaker)
- The article describes the DXR ray-tracing pipeline (shader table, AnyHit/Miss shaders), not DXR 1.1 inline RayQuery. — [Game Developer RT shadows](https://gamedeveloper.com/design/raytraced-shadows-implementation-in-the-riftbreaker); [Game Developer RTAO, 2021-02-12](https://www.gamedeveloper.com/design/implementing-raytraced-ambient-occlusion-in-the-riftbreaker) (mentions MissShader)
- Acceleration structures: since the TLAS only accepts pre-baked BLASes, "Every dynamic object on the scene is individually baked into a completely new, static model" each frame (skinned creatures, dynamic vegetation), including off-screen entities because their shadows can fall into view. CPU work is heavily parallelized; in the ~6,000-creature base-attack benchmark CPU-side render time was cut "from 60ms to 17ms". — [Game Developer RT shadows](https://gamedeveloper.com/design/raytraced-shadows-implementation-in-the-riftbreaker)
- Light count: "we can calculate up to 4 shadow casting lights at the same time without a big performance hit"; examples are a burning boss carrying a shadow-casting point light and a passing comet. — [Game Developer RT shadows](https://gamedeveloper.com/design/raytraced-shadows-implementation-in-the-riftbreaker)
- Denoising: limited ray budget per frame, temporal AMD FidelityFX Denoiser; sampling uses white noise animated with the golden ratio. — [Game Developer RT shadows](https://gamedeveloper.com/design/raytraced-shadows-implementation-in-the-riftbreaker)
- Costs: alpha-tested hits cost about 20% more per dispatched ray than opaque hits (jungle); EXOR limited transparent surface area and sometimes raised polycount to make materials opaque. "The FPS values with all raytracing effects enabled can be halved" vs raster. — [Game Developer RT shadows](https://gamedeveloper.com/design/raytraced-shadows-implementation-in-the-riftbreaker)
- Benefits claimed: per-pixel ("infinite") shadow resolution, variable penumbra tied to weather, lower marginal cost per extra shadow-casting light than shadow maps, and no cascaded shadow maps needed ("Raytraced shadows also allow us to skip calculating cascaded shadow maps"). — [Game Developer RT shadows](https://gamedeveloper.com/design/raytraced-shadows-implementation-in-the-riftbreaker); [Wccftech interview, 2021-01-30](https://wccftech.com/the-riftbreaker-interview-talking-about-ray-tracing-next-gen-and-more/amp/)

**RT ambient occlusion (Feb 2021)**
- Replaced HBAO because HBAO (screen space) "does not have the necessary radius of interest" for dense forest. One ray per pixel per frame ("we need to make do with only one ray per surface per frame") with temporal denoising; ray length fixed at exactly 4 m; RTAO reuses the shadow TLAS but needs all objects in the camera frustum plus a 4 m margin. — [Game Developer RTAO, Piotr Bomak, 2021-02-12](https://www.gamedeveloper.com/design/implementing-raytraced-ambient-occlusion-in-the-riftbreaker)
- Ray divergence named as "the biggest problem" for RTAO; mitigation is lower trace resolution: "we could get away with reducing its resolution by up to 50%", cutting ray count 4x with "barely noticeable" difference. Upward rays usually miss, so the MissShader ends them immediately. AMD supplied "a brand-new version of the denoiser, optimized for our game", exploiting 1 ray/frame and binary hit/miss results. — [Game Developer RTAO](https://www.gamedeveloper.com/design/implementing-raytraced-ambient-occlusion-in-the-riftbreaker)
- Numbers: raster baseline "HBAO + PCSS | 349 FPS | 209 FPS | 194 FPS | 157 FPS" across test scenes; enabling RTAO or RT shadows alone costs roughly 30–40% FPS; enabling both costs a further 10–25%; AO radius test 183 FPS at 0.5 m vs 175 FPS at 4.0 m. No ms figures or GPU named in the article. — [Game Developer RTAO](https://www.gamedeveloper.com/design/implementing-raytraced-ambient-occlusion-in-the-riftbreaker)
- Isometric shortcut (Lekki): "we know that in 99% of cases the sky is clear so there's no point to shoot rays at it"; EXOR knew of no other isometric RT game, so built perspective-specific solutions; reflections and fluid caustics mentioned as future research only. — [Wccftech interview, 2021-01-30](https://wccftech.com/the-riftbreaker-interview-talking-about-ray-tracing-next-gen-and-more/amp/)

**Per-platform RT at launch (Oct 2021)**
- PC: RT shadows (several quality presets) + RTAO. PS5 and Xbox Series X: RT shadows only, at the "Medium" preset; Xbox Series S: no RT, shadow-mapped shadows. RTAO was cut on consoles because it cost "a few additional milliseconds that were making the difference between going above or below 60FPS". (In Jan 2021 Lekki had said all RT effects were the aim on Series X.) — [Wccftech Q&A with Lekki, 2021-10-13](https://wccftech.com/https-wccftech-com-the-riftbreaker-interview-talking-about-ray-tracing-next-gen-and-more/); [Wccftech interview, 2021-01-30](https://wccftech.com/the-riftbreaker-interview-talking-about-ray-tracing-next-gen-and-more/amp/)

**Stability problems and removal**
- Intel KB: Riftbreaker crashes when RT is enabled at 1440p or higher; RT shadows flicker on Arc (tracked as bug ID 18024541323, no fix date). — [Intel support article 000093734](https://www.intel.com/content/www/us/en/support/articles/000093734.html); [Intel community thread](https://community.intel.com/t5/Graphics/The-Riftbreaker-issue-on-A770-GPU-when-RT-is-enabled-the-game/m-p/1450644)
- 2025-03-20 stability patch for crashes on NVIDIA RTX GPUs: "We found out that the problem lay with our acceleration structure"; crashes occurred "when using fast rebuild on the new driver version", and disabling that optimization "reduces the risk of failure by quite some margin"; EXOR was "not 100% certain whether it is the final fix". — [EXOR blog, stability update, 2025-03-20](https://exorstudios.com/blog/stability-update-20-03-2025)
- By July 2026, EXOR says driver updates caused crashes on some systems, fixes never arrived, and the RT options were removed from the settings menu. RT (and RTAO, listed as "later removed") can be re-enabled by setting `d3d12_raytracing_support` from 0 to 1 in `conf/initial_config_win.cfg`, untested for a long time and possibly unstable, especially in co-op. Comparison videos recorded 2026-07-16 show the RT vs non-RT shadow difference as minimal. — [EXOR retrospective, 2026-07-23](https://www.exorstudios.com/blog/rb-graphics-story)

### Inferences
- The shipped design is classic 2020-era hybrid RT: raster G-buffer/depth, then DXR 1.0 DispatchRays for shadow and AO visibility, then denoise. It is not path-traced and never added RT reflections or RT GI.
- The minimal 2026 visual difference is largely because the raster path improved after 2020 (tiled deferred allowed several shadow-mapped lights and higher shadow-map resolution, section 3), shrinking RT's advantage.
- The 2025 "fast rebuild" crash suggests the per-frame BLAS rebuilds of animated objects used `PREFER_FAST_BUILD`-style flags; the exact D3D12 flag is not named.
- RTAO's 4 m ray, frustum+4 m TLAS margin, and 1 spp at half resolution are the clearest transferable numbers for a top-down RTS camera.

### Gaps
- Exact date the RT options were hidden from the menu (between 2025-03 and 2026-07 by the sources found) is not established.
- No ms-level GPU timings per RT pass were published; only FPS ratios.
- Whether consoles ever received RTAO later (Lekki said it "may" come) is not confirmed.
- Whether AMD's later public "FidelityFX Hybrid Shadows" sample derives from the Riftbreaker work is plausible but not confirmed by a source read here.

---

## 3. Many dynamic lights: deferred to tiled deferred, shadows, volumetrics, day/night, weather

### Takeaway
Riftbreaker launched on standard deferred shading (inherited from X-Morph) and in 2023 moved to tiled deferred shading with 16x16-pixel tiles and per-tile light lists (opaque and transparent), giving up to ~100% gains at ~200 lights. Shadow-mapped lights (PCSS soft shadows) remained the default non-RT path and got higher resolution and several shadow-casting lights after the tiled rework. A froxel-style volumetric lighting/fog system arrived in 2023 with the Into the Dark expansion; the whole lighting setup is dynamic with a day/night cycle and no baked light maps.

### Cited Findings
- History: Zombie Driver (2012) used forward rendering limited to a single dynamic light; X-Morph: Defense and The Riftbreaker moved to standard deferred shading, which scaled poorly with many dynamic lights and could not hold transparent objects in the G-buffer. — [Wccftech, "Riftbreaker to get free performance boost thanks to tiled deferred shading", 2023-04-08](https://wccftech.com/the-riftbreaker-to-get-free-performance-boost-thanks-to-tiled-deferred-shading/amp/)
- Tiled Deferred Shading: screen split into "16x16 pixels tiles"; per-tile frustums built from the tile's min/max depth; a culling pass tests each light against each tile and writes its index into a light index list; the G-buffer is read once for all lights; transparent objects are drawn individually and shaded per pixel using only lights in their tile. Gains "up to a near 100% performance gain with 202 lights"; in a CPU-focused benchmark 17% on RTX 3080 and 11.6% on RX 6800 XT. Shipped in the free World Expansion 2 update. — [Wccftech, 2023-04-08](https://wccftech.com/the-riftbreaker-to-get-free-performance-boost-thanks-to-tiled-deferred-shading/amp/)
- EXOR dates tiled deferred to early 2023 and says it allowed higher shadow-map resolution and several shadow-casting lights without ray tracing, "at a small cost in accuracy". — [EXOR retrospective, 2026-07-23](https://www.exorstudios.com/blog/rb-graphics-story)
- Raster shadow baseline: the RTAO article's comparison baseline is "HBAO + PCSS", i.e. shadow maps with percentage-closer soft shadows. — [Game Developer RTAO, 2021-02-12](https://www.gamedeveloper.com/design/implementing-raytraced-ambient-occlusion-in-the-riftbreaker)
- Volumetric lighting (Game Developer, 2023-09-25): scene divided into camera-frustum cells stored in a 3D texture regenerated every frame, built around exponential height fog; cell count = rendering resolution / 8 (at 1440p: 320 x 240) with 64 depth slices covering "roughly 300 meters"; per-frame jitter of the sample point within each cell plus temporal averaging to remove banding (trade-off: "slight ghosting"); scattering accumulated front to back with transmittance. Built for the Into the Dark expansion (Crystal Caverns biome). Tested on Ryzen 5 5600X + RTX 3080 at 4K max at in-game times 0:00/8:00/16:00/21:00 (figures only in images). — [Game Developer, "Volumetric Lighting Explained", Piotr Bomak, 2023-09-25](https://www.gamedeveloper.com/programming/volumetric-lighting-explained-)
- Experimental branch 2023-05-23 first exposed volumetric lighting (on by default there; most visible in caverns); patch notes moved the lights attached to the player's mech "to work better with the new volumetric lighting model" and added light-mask materials spanning multiple tiles (Crystal Caverns). — [player.one, 2023-05-23](https://player.one/riftbreaker-players-can-now-test-new-volumetric-lighting-system-latest-experimental-update-155986)
- EXOR: volumetric lighting (late 2023, with Into the Dark / World Expansion 2) is fully dynamic, so weather and fog can change at runtime and fog can be tuned per area; e.g. light shafts through cavern ceilings. The PBR-era lighting system added a day/night cycle. — [EXOR retrospective, 2026-07-23](https://www.exorstudios.com/blog/rb-graphics-story)
- Weather affects RT shadow penumbra ("variable penumbra tied to weather"); boss creatures and comets carry shadow-casting point lights. — [Game Developer RT shadows, 2020-11-30](https://gamedeveloper.com/design/raytraced-shadows-implementation-in-the-riftbreaker)
- GPUOpen describes a top-down camera, a day/night cycle and a "realistic lighting model"; VRS gains are largest at night when there is less detail. — [GPUOpen, "Integrating VRS in The Riftbreaker", 2022-05-13](https://gpuopen.com/learn/integrating-vrs-in-the-riftbreaker/)

### Inferences
- "Hundreds of lights" (weapon fire, explosions, buildings, glowing flora) are handled as unshadowed point lights through deferred/tiled-deferred accumulation; only a handful (about 4 with RT, "several" with shadow maps after 2023) cast shadows.
- The ~100% gain at 202 lights implies the pre-2023 deferred path did per-light screen passes (re-reading the G-buffer per light).
- Transparent per-tile lighting (2023) is the foundation for the 2024 "real transparency" (see section 5).

### Gaps
- No source found on lightning-strike lighting during storms, bioluminescent-flora emissive handling, or a maximum light count cap.
- World Expansion 2 / Into the Dark release date was not pinned down in this pass (sources imply 2023).
- No information on whether the volumetric fog receives shadows from shadow maps.

---

## 4. Global illumination and ambient lighting without baking

### Takeaway
There is no dynamic GI solution in The Riftbreaker. Ambient lighting is unbaked and fully dynamic, with occlusion provided by screen-space AO (SSAO, then HBAO) and, on PC 2020 to about 2026, optional RTAO that EXOR itself framed as a GI approximation. The procedural, destructible world rules out light maps.

### Cited Findings
- No baked light maps for static objects; shadows update every frame. RTAO is presented as "an approximation of global illumination" darkening areas under dense vegetation or rock formations. — [Gamespress press release, 2020-11-18](https://www.gamespress.com/The-Riftbreaker-adds-support-for-DirectX-12-Ultimate-with-an-impressiv)
- AO progression: SSAO replaced by Horizon-Based AO (2018–2020), which handles complex shapes better and "supports more realistic indirect lighting"; RTAO added 2020 with DXR, later removed. The retrospective describes no full GI solution. — [EXOR retrospective, 2026-07-23](https://www.exorstudios.com/blog/rb-graphics-story)
- RTAO: 4 m ray radius, 1 spp, half-resolution option, frustum + 4 m TLAS margin. — [Game Developer RTAO, 2021-02-12](https://www.gamedeveloper.com/design/implementing-raytraced-ambient-occlusion-in-the-riftbreaker)
- Procedural maps (systematic procedural generation) are documented separately by EXOR. — [Game Developer, "Systematic Chaos - Procedural Map Generation in The Riftbreaker", 2020-09-10](https://www.gamedeveloper.com/design/systematic-chaos-procedural-map-generation-in-the-riftbreaker) (listed on the author page; content not read in this pass)

### Inferences
- With RTAO hidden in 2026, the shipping default is HBAO plus a dynamic ambient/sky term (likely time-of-day driven) and SSSR for specular (section 5). This is a "no-GI" look kept plausible by AO, PBR and volumetrics.
- The isometric camera with mostly open sky (Lekki: sky clear 99% of the time) makes short-range AO the dominant indirect cue, which is why EXOR invested in AO rather than GI.

### Gaps
- No source describes the ambient/sky lighting model (SH probes, hemispheric ambient, IBL cubemaps) or how it changes with time of day.
- No evidence of probe-based, voxel (e.g. AMD Brixelizer) or screen-space GI being added through 2026.

---

## 5. Materials, reflections, post-processing, VRS, upscalers, HDR, transparency

### Takeaway
PBR metal/roughness since 2018; AMD FidelityFX SSSR for reflections since late 2022; real transparency and liquid effects since 2024. AMD FidelityFX VRS (Tier 2, luminance-variance shading-rate image) and CAS shipped from late 2020 but were removed in October 2022 when FSR 2 and XeSS arrived. Upscalers: FSR 1 at launch, then FSR 2.1, then Intel XeSS (2022-10-05). There is no confirmed NVIDIA DLSS support. HDR output is unconfirmed.

### Cited Findings
**Materials and reflections**
- PBR (2018) with roughness and metalness and energy conservation; early materials were too glossy or inaccurate and were reworked over time. — [EXOR retrospective, 2026-07-23](https://www.exorstudios.com/blog/rb-graphics-story)
- AMD FidelityFX Stochastic Screen Space Reflections (SSSR), late 2022: reflects the live scene on metals, liquids and wet surfaces instead of only the skybox. — [EXOR retrospective](https://www.exorstudios.com/blog/rb-graphics-story)
- Liquid rendering (2024, Heart of the Swamp expansion) enabled "real transparency" (e.g. building windows) plus ripples and wakes. — [EXOR retrospective](https://www.exorstudios.com/blog/rb-graphics-story)

**VRS**
- FidelityFX Variable Shading requires `D3D12_VARIABLE_SHADING_RATE_TIER_2`. The shading-rate image is computed from the previous frame per tile (tile size from `ShadingRateImageTileSize`) by max luminance variation against a threshold, merging horizontal and vertical tests into 1x1/1x2/2x1/2x2 and bound with `RSSetShadingRateImage`; the velocity buffer can optionally force coarser rates for fast-moving pixels. Variance cutoffs: 0.025 (≤1080p), 0.035 (≤1440p), 0.040 (>1440p). VRS on bloom produced "square artifacts", so passes are selected carefully. — [GPUOpen, Bomak/Czajkowski/Lekki (EXOR) + Wiewel (AMD), 2022-05-13, updated 2024-10-08](https://gpuopen.com/learn/integrating-vrs-in-the-riftbreaker/)
- AMD Labs (RX 6800 XT, Ryzen 3900X, Adrenalin 22.2.3): raster only 202.13 → 224.67 FPS (up to 11%); RT shadows + AO 94.55 → 99.33 FPS (up to 5%). Future work: use the shading-rate image to vary ray counts; use UI-covered areas as VRS input. — [GPUOpen VRS article](https://gpuopen.com/learn/integrating-vrs-in-the-riftbreaker/)
- VRS worked on NVIDIA (Jan 2021) and Intel GPUs as well. — [Wccftech interview, 2021-01-30](https://wccftech.com/the-riftbreaker-interview-talking-about-ray-tracing-next-gen-and-more/amp/)
- Removed: the 2022-10-05 XeSS update dropped FidelityFX VRS and CAS as "redundant given the availability of superior technologies like FSR 2.0 and Intel XeSS". — [Wccftech, 2022-10-06](https://wccftech.com/intel-xess-support-now-available-in-the-riftbreaker/)

**Upscalers and anti-aliasing**
- FSR 1 support (and TAA) in the closed beta/Prologue era (2021). — [SteamDB patch notes (snippet)](https://steamdb.info/patchnotes/6877901); [Wccftech, release date + FSR on PS5](https://wccftech.com/the-riftbreaker-release-date-fidelityfx-super-resolution-fsr-ps5/)
- Consoles: FSR used on PS5/Xbox Series; Lekki: FSR "can easily make the difference of playing at 30FPS vs 60FPS"; FSR quality below 1080p "could be improved". No plans for DLSS (preferring tech "that can be accessed by all of our players"). — [Wccftech Q&A, 2021-10-13](https://wccftech.com/https-wccftech-com-the-riftbreaker-interview-talking-about-ray-tracing-next-gen-and-more/)
- FSR 2.1: a patch "Added support for AMD FidelityFX Super Resolution 2.1" (date not shown; AMD released FSR 2.1 on 2022-09-06, so the patch is September 2022 or later). — [SteamDB patch notes (snippet)](https://steamdb.info/patchnotes/9958174)
- Intel XeSS added 2022-10-05; XeSS and FSR are mutually exclusive. — [Wccftech, 2022-10-06](https://wccftech.com/intel-xess-support-now-available-in-the-riftbreaker/); [player.one](https://player.one/riftbreaker-oct-5-patch-brings-intel-xess-patch-notes-here-151162)
- FSR 3: a PCGH overview of FSR games reportedly lists The Riftbreaker (seen only in a search snippet; page returned 403, version not verifiable). — [PCGH FSR overview](https://www.pcgameshardware.de/FidelityFX-Super-Resolution-Software-277617/Specials/FSR-Features-und-Spiele-1489587/) (unverified)
- DLSS: only a player feature request ("surprised DLSS hasn't been added") was found; no official DLSS or frame generation patch. — [Riftbreaker feature upvote board](https://riftbreaker.featureupvote.com/suggestions/335086/comment/577120)

### Inferences
- Removing VRS and CAS when temporal upscalers arrived fits a pipeline where FSR 2 and XeSS take over sharpening and the cost savings at low internal resolution.
- The GPUOpen VRS article (May 2022) predates the removal by about 5 months; its 2024 "update" date is a site refresh, not evidence that VRS returned.

### Gaps
- HDR output support: no source found.
- Terrain rendering (texturing/blending, displacement, tessellation) and large-scale vegetation rendering (instancing, wind, destruction) were not described in sources read. A lead is "Creating a vegetation system that reacts to the environment 2" (Bomak, 2019-07-30, Game Developer; X-Morph-era), not read.
- Whether FSR 3/4, frame generation, or DLSS were officially added after 2022 remains unconfirmed.
- Tonemapping, bloom, color grading, TAA details: not described beyond the VRS-on-bloom artifact note.

---

## 6. Performance targets and ray tracing under an isometric RTS camera

### Takeaway
EXOR's hard target on PS5/Series X was 4K60 with RT shadows on (using FSR); Series S traded RT for shadow maps. The isometric/top-down camera shaped RT design in three ways: a known mostly-empty sky, a bounded frustum plus margin for the TLAS, and short-range (4 m) AO. Huge creature counts made CPU-side per-frame BLAS rebuilding, not GPU traversal, the first bottleneck.

### Cited Findings
- "It was a must for us to reach 60FPS at 4K with raytracing enabled" (PS5/XSX, Medium RT shadow preset); Series S reaches its target with FSR and no RT. — [Wccftech Q&A, 2021-10-13](https://wccftech.com/https-wccftech-com-the-riftbreaker-interview-talking-about-ray-tracing-next-gen-and-more/)
- Lekki on consoles: FSR not strictly required but "very useful"; console players sit far from big screens, so smoothness beats pixel-perfect output. — [Wccftech Q&A, 2021-10-13](https://wccftech.com/https-wccftech-com-the-riftbreaker-interview-talking-about-ray-tracing-next-gen-and-more/)
- Isometric/top-down advantages: sky clear in "99% of cases"; RT removes cascaded shadow maps; no known prior isometric RT game. — [Wccftech interview, 2021-01-30](https://wccftech.com/the-riftbreaker-interview-talking-about-ray-tracing-next-gen-and-more/amp/)
- Off-screen casters must still be in the BLAS/TLAS set (shadows enter the frame from outside); RTAO needs frustum + 4 m margin. — [Game Developer RT shadows](https://gamedeveloper.com/design/raytraced-shadows-implementation-in-the-riftbreaker); [Game Developer RTAO](https://www.gamedeveloper.com/design/implementing-raytraced-ambient-occlusion-in-the-riftbreaker)
- CPU scale: ~6,000 attacking creatures; render-side CPU time cut from 60 ms to 17 ms by parallelizing per-frame BLAS baking and sharing work with the GPU. — [Game Developer RT shadows](https://gamedeveloper.com/design/raytraced-shadows-implementation-in-the-riftbreaker)
- RT cost on PC: all RT effects can halve FPS; RT shadows + AO at 94.55 FPS vs 202.13 raster on RX 6800 XT (VRS off, AMD Labs). — [Game Developer RT shadows](https://gamedeveloper.com/design/raytraced-shadows-implementation-in-the-riftbreaker); [GPUOpen VRS](https://gpuopen.com/learn/integrating-vrs-in-the-riftbreaker/)
- Final verdict (2026): the RT vs non-RT difference is minimal, and RT is hidden because of driver-crash risk. — [EXOR retrospective, 2026-07-23](https://www.exorstudios.com/blog/rb-graphics-story)

### Inferences
- For a top-down RTS, RT shadows gave a fidelity gain mainly for many moving shadow casters (units, foliage), but the CPU cost of rebuilding thousands of skinned BLASes per frame and driver fragility in fast-build paths outweighed the visual gain once the raster path matured. Relevant to any similar project: plan BLAS refit/rebuild budgets and a robust non-RT fallback from day one.
- The 1 spp, half-resolution, 4 m RTAO with a dedicated denoiser is the cheapest RT configuration EXOR found acceptable. Its 30–40% FPS cost (alone) on RDNA 2 shows that even "cheap" RT was expensive relative to a very fast raster baseline (200–350 FPS).

### Gaps
- No published PC performance target (e.g. 1080p60 on a given GPU) or official GPU timing breakdown.
- No Digital Foundry analysis was found in this pass; DSOGaming and Shacknews RT benchmark articles were seen in search results but not read.
