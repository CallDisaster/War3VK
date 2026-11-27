# The Riftbreaker (银河破裂者) / Schmetterling engine: performance architecture

Research date: 2026-11-24. Sources: EXOR Studios' own blog (most posts by Piotr Bomak, 2020–2026), interviews (GamingBolt 2019, Wccftech 2021), the official modding wiki (exorstudios.github.io), press coverage of patches, and hardware sites.

Some pages blocked automated fetching: DSOGaming (403), PCGH (403), the Riftbreaker Fandom AmA page (402), steamdb (403), eTeknix (browser check), Overclock3D (socket error). Facts from those pages come from search-result snippets only and are marked "[snippet]".

**Overall caveat:** EXOR has published no deep technical talk on the engine's internals that I could find. I found no GDC or Digital Dragons talk, no GPUOpen article, and no job ad describing the job system. So the threading model, the job/fiber/task-graph design, worker-thread counts and command-list recording are **not publicly documented**. Most of the hard numbers below concern the simulation tick, AI zoning, networking, memory and map size.

---

## 1. Threading model and CPU scaling with core count

### Takeaway
EXOR says the Schmetterling engine is "very heavily multi threaded" for both logic and rendering. Beyond that one statement, the job system design and worker-thread count are not public. Independent tests (DSOGaming 2021, PCGH 2021/22) find that the game needs at least 4 modern cores, scales up to about 6–8 cores, and on 8-core CPUs can run better with SMT/Hyper-Threading off. EXOR recommends an 8-thread CPU to host 4-player co-op. The 2.0 update (Aug 2025) "required us to rework the entirety of the engine", which EXOR says made it faster on all CPUs.

### Cited Findings
- **Developer statement (AmA on the official wiki).** Asked whether the engine is multithreaded, EXOR answered: "Yes, it is very heavily multi threaded. Be it from logic or rendering perspective multi-core CPU utilization is only valid road for the future" — [Riftbreaker Wiki AmA](https://riftbreaker.fandom.com/wiki/AmA) [snippet; the page returned 402 to fetch, so the AmA date and venue are unconfirmed]
- **CPU-bound workload.** EXOR co-founder Paweł Lekki (GamingBolt, 8 May 2019): "Our games are usually CPU bound and memory bound, so we'd favor more CPU power over GPU power" for next-gen consoles — [GamingBolt interview](https://gamingbolt.com/the-riftbreaker-interview-an-amalgamation-of-multiple-genres)
- **Owning the engine.** Lekki in the same interview: "We know the engine inside out," which "gives us more planning freedom" — [GamingBolt](https://gamingbolt.com/the-riftbreaker-interview-an-amalgamation-of-multiple-genres)
- **Official hosting guidance (co-op open beta, 17 Jun 2025).** "Eight-thread CPU or higher is recommended when hosting a four-player game." Clients can use the minimum spec — [EXOR blog: Co-Op Campaign is now in Open Beta](https://www.exorstudios.com/blog/co-op-open-beta)
- **Same post: engine rework.** The engine was reworked to handle "truly massive bases and enemy numbers", and single-player now runs faster on all CPUs. The PC outpost limit rose from 12 to 15, while other platforms are unchanged "due to hardware limitations" — [EXOR blog](https://www.exorstudios.com/blog/co-op-open-beta)
- **2.0 launch posts (PC 25 Aug 2025; consoles 5 Nov 2025).** "Since this update required us to rework the entirety of the engine…" and "We have refactored almost the entirety of the game's codebase to make online play possible." EXOR claims gains with large hordes and map-wide bases but gives no CPU or frame-time numbers — [EXOR blog: Co-op update launch](https://www.exorstudios.com/blog/co-op-update-launch); [EXOR blog: 2.0 on consoles](https://www.exorstudios.com/blog/20-update-consoles)
- **Optimization post (29 May 2026).** "Most of the codebase was revisited and adapted for online play," which "was usually synonymous with heavy optimization." The post does not mention threading, job systems or worker threads — [EXOR blog: Optimization in The Riftbreaker](https://www.exorstudios.com/blog/rb-optimization)
- **DSOGaming core-scaling test (2021, launch build).** The reviewers simulated dual-, quad- and hexa-core CPUs using the built-in CPU benchmark. A simulated dual-core with Hyper-Threading "was dropping below 45fps at times" and also crashed. A quad-core ran smoothly but dipped to about 56 fps. They also saw "a slight performance hit on our octa-core system when we enabled Hyper-Threading". Conclusion: the game "requires at least a modern-day quad-core CPU in order to run smoothly" — [DSOGaming PC Performance Analysis](https://www.dsogaming.com/pc-performance-analyses/the-riftbreaker-pc-performance-analysis/) [snippet; the page returned 403]
- **PCGH core-scaling article (10 games, Ryzen 9 5950X-based).** Paraphrased translation: SMT sometimes slows games down, as in The Riftbreaker, and sometimes adds a lot of performance, as in Total War Troy. An 8-core owner who disables SMT in Riftbreaker gets about 20% better frametimes. The article's general conclusion is that more than 4 cores / 8 threads helps but is not essential when clock speed and cache are high enough — [PCGH: Kernskalierung in 10 Spielen](https://www.pcgameshardware.de/Ryzen-9-5950X-CPU-276916/Specials/Wie-viele-Kerne-Review-Test-Benchmark-1392535/) [snippet; the page returned 403]
- **PCGH follow-up.** A 2-to-16-core test of 14 games, including The Riftbreaker, sits behind PCGH-Plus (paywall) — [PCGH: Zwei bis 16 CPU-Kerne](https://www.pcgameshardware.de/CPU-CPU-154106/Specials/Kernskalierung-2022-1395060/) [snippet]
- **Community observation (Prologue demo, not developer).** One user saw all 12 threads of a 4970K-class CPU at about equal load. Another user argued that some work, such as physics, cannot be split across threads — [Steam: How many cpu cores does it support?](https://steamcommunity.com/app/1293860/discussions/0/4276687120034046680/) [snippet; anecdotal]

### Inferences
- The "logic or rendering" wording suggests both simulation and render submission are parallelized. Whether this uses a job system, fibers or dedicated threads cannot be determined from public sources.
- PCGH's SMT penalty and DSOGaming's slight HT loss on an 8-core both point to the same picture. At launch (2021) the engine did not scale usefully beyond about 8 physical cores. It was probably limited by a serial critical path (main or render thread) or by cache/memory, not by available worker threads. This fits Lekki's "CPU bound and memory bound" remark.
- The host recommendation means the host simulates authoritatively: hosting 4 players needs about 8 hardware threads, while a client can run on the minimum spec. Most heavy simulation therefore runs on the server side (see section 4).
- All scaling data predates the 2.0 engine rework (2025). Scaling after 2.0 is unmeasured in public sources.

### Gaps
- No public description of the job, fiber or task-graph system, the worker-thread count, or how threads map to cores (SMT, hybrid P/E cores, CCD/NUMA).
- No published per-core scaling at 16 or 32+ cores. AnandTech, Tom's Hardware, Phoronix and TechPowerUp turned up no Riftbreaker core-scaling article in my searches. ComputerBase likewise.
- Whether physics (EXOR has not named a physics middleware publicly; the wiki lists engine classes such as PhysicsBoxShape and PhysicsMeshShape) and pathfinding run in parallel is unknown.

---

## 2. ECS or component-based? Entity, component and system definitions; entity counts

### Takeaway
The engine is data-driven and entity/component based. Entities are defined in moddable `.ent` text files made of `*Desc` component blocks. The official "Game Reflection" docs list runtime `*Component` classes, a set of `*System` classes, and Lua services. An EXOR blog post names a `NavMeshNetworkTransformSystem` with server and client components. This matches an entity-component-system naming scheme. Whether the data layout is archetype/SoA (struct-of-arrays) style is not public, and EXOR has never published entity counts.

### Cited Findings
- **Official modding wiki navigation.** It lists entity classes "EntityTemplate", "Entity", "EntityMod", "EntityPatchVersion" and "EntityManagerV1". A Game Reflection "Component" section has entries such as AIUnitComponent, ActionComponent and ActivableComponent. Class entries include DamageSystem, EffectSystem and DestroySystem. Lua services include Entity Service, Item Service and Unit Service, plus a LuaEntityObject class. Physics shape classes include PhysicsBoxShape and PhysicsMeshShape — [Riftbreaker wiki (EXOR): Using equipment component slots](https://exorstudios.github.io/riftbreaker-wiki/docs/modding-files/entity-files/using-equipment-component-slots)
- **`.ent` component blocks.** A `GridCullerDesc` tells the game the mesh size so it fits the building grid. A `LuaDesc` block points to a script and holds a database of values, such as cone effect strings. The skeleton reference tells an entity which skeleton file to use — [Riftbreaker wiki: Edit entity files to use custom meshes](https://exorstudios.github.io/riftbreaker-wiki/docs/modding-files/mesh-files/edit-entity-files-to-use-cutom-meshes) [snippet; the page body could not be extracted]
- **A named system with server and client components.** EXOR's navigation post describes a "NavMeshNetworkTransformSystem" that "closely monitors a unit's velocity and movement state". It caps velocity at the unit's maximum speed taken from its `.ent` file — [EXOR blog: Creature Navigation in Multiplayer, 8 Aug 2025](https://www.exorstudios.com/blog/navmesh)
- **Lua as a game-logic layer with its own system.** The Optimization and Maintenance update (Sep 2022) brought "extensive LuaSystem optimizations" that "can increase both stability and CPU performance". It also added "Target Finder Throttling" for bases with many drones — [player.one on the Optimization & Maintenance update](https://player.one/riftbreaker-now-runs-lot-smoother-thanks-latest-update-150553)
- **Moddable data packaging.** The game data ships in a zipped pack ("00_win_data"). Mods override it with a loose `data/` folder or with ZIPs in `packs/` — [Riftbreaker Fandom wiki: Modding](https://riftbreaker.fandom.com/wiki/Modding) [snippet]
- **Scale of the content.** EXOR calls the game "a collection of thousands of such features" — [EXOR blog: Optimization](https://www.exorstudios.com/blog/rb-optimization). The 2.0 update added 73 Omega-strain creature variants (a count of types, not of entities) — [EXOR blog: Co-op update launch](https://www.exorstudios.com/blog/co-op-update-launch)
- **Hordes in numbers.** DSOGaming describes the CPU benchmark as showing "hundreds of enemies on screen with lots of explosions" — [DSOGaming](https://www.dsogaming.com/pc-performance-analyses/the-riftbreaker-pc-performance-analysis/) [snippet]. EXOR's navigation post computes bandwidth for "1000 enemies" (at 96 bits each), but that is a hypothetical worked example, not a measured count — [EXOR blog: navmesh](https://www.exorstudios.com/blog/navmesh)

### Inferences
- The split between `*Desc` blocks (authoring data), `*Component` runtime classes, `*System` classes, an `EntityManagerV1` and Lua services points to a component-based architecture with system-style processing, i.e. a classic data-driven ECS-like design. The "V1" suffix hints that the entity manager was versioned or replaced, possibly during the 2.0 rework. That is unconfirmed.
- Lua runs game logic for many entities (buildings, towers, missions). It was a measurable CPU cost large enough to get a dedicated optimization pass in 2022.

### Gaps
- No public statement on memory layout (archetype chunks, SoA vs AoS), cache-friendliness, or how systems are scheduled across threads.
- No official entity count for a late-game base or a peak wave. "Hundreds" on screen comes from a reviewer, and "1000" is a hypothetical.
- I could not read the full `.ent` syntax example and the complete component list, because wiki page bodies were truncated in fetch. The source is at exorstudios.github.io/riftbreaker-wiki under /docs/game-reflection/components/.

---

## 3. The built-in benchmark (GPU and CPU tests) and its use by reviewers

### Takeaway
The Riftbreaker ships two built-in benchmarks, a GPU one and a CPU one. The CPU test is a scripted worst-case horde: hundreds of enemies with heavy explosions. It loads the CPU heavily and the GPU too, and it is repeatable, so CPU reviewers adopted it. PCGH (CPU-Parcours 2022), DSOGaming, eTeknix and Overclock3D have used it. I found no confirmed use by AnandTech, Tom's Hardware, Phoronix or TechPowerUp.

### Cited Findings
- "The Riftbreaker features two built-in benchmark tools (a GPU and a CPU)." DSOGaming used the CPU one because "this benchmark stresses both the CPU and the GPU, and is way better than the GPU benchmark (which is less demanding)". It shows "hundreds of enemies on screen with lots of explosions", which DSOGaming calls a "worst-case scenario" — [DSOGaming](https://www.dsogaming.com/pc-performance-analyses/the-riftbreaker-pc-performance-analysis/) [snippet]
- DSOGaming GPU notes from the same test: even in the CPU-bound benchmark, an RX 6900 XT ran about 10 fps faster than an RTX 3080, and the RTX 2080 Ti and 3080 appeared to hit a CPU wall at 1080p. The RTX 3080 held 60 fps at 1080p/Ultra. Test platform: Windows 10 with 2021 drivers — [DSOGaming](https://www.dsogaming.com/pc-performance-analyses/the-riftbreaker-pc-performance-analysis/) [snippet]
- PCGH added Riftbreaker to its "CPU-Parcours 2022" alongside Forza Horizon 5, Halo Infinite and Total War Troy — [PCGH Benchmark-FAQ / CPU-Parcours 2022](https://www.pcgameshardware.de/CPU-CPU-154106/Specials/Benchmark-FAQ-Anleitung-1356386/4/) [snippet; the page returned 403, so the scene and settings are unverified]
- eTeknix used it in CPU reviews, such as the Core Ultra 9 285K review, calling it "admittedly one of the most CPU intensive games", and in the 14th-gen review — [eTeknix Core Ultra 9 285K review](https://eteknix.com/intel-core-ultra-9-285k-cpu-review/16) [snippet]; [eTeknix 14th gen review](https://eteknix.com/intel-14600k-14700k-14900k-cpu-review/19)
- Overclock3D lists a "Riftbreaker CPU Benchmark" section in its CPU and motherboard reviews (Core Ultra 200S, 14th gen, Ryzen 9000, 7500X3D) — [Overclock3D Core Ultra 200S review p.14](https://overclock3d.net/reviews/cpu_mainboard/intel-core-ultra-200s-cpu-review/14/) [snippet; the page fetch failed]
- PCGH's SMT finding (about 20% better frametimes with SMT off on an 8-core) also comes from Riftbreaker benchmark runs — [PCGH](https://www.pcgameshardware.de/Ryzen-9-5950X-CPU-276916/Specials/Wie-viele-Kerne-Review-Test-Benchmark-1392535/) [snippet]

### Inferences
- Reviewers likely favour the CPU test for three reasons. It is built in and deterministic, so no manual savegame runs are needed. It is CPU-heavy at modest resolutions. And it separates CPUs by cache and memory latency as well as core count. The last point fits Lekki's "CPU bound and memory bound" statement and the observation that X3D/large-cache parts do well in Overclock3D/eTeknix charts. That last link is my inference; I did not read the charts.
- The test predates the 2.0 engine rework. Results from before and after August 2025 may not be comparable.

### Gaps
- I found no official EXOR description of what the CPU benchmark script spawns: entity counts, duration, or the output metric (average fps vs frame time). Neither did I find any published patch history for the benchmark.
- AnandTech (closed in 2024), Tom's Hardware, Phoronix and TechPowerUp: I found no Riftbreaker CPU-scaling results. Phoronix appears not to test it; the game has no native Linux build.
- I could not extract actual fps tables, because the pages blocked fetching.

---

## 4. Simulation vs render decoupling: tick rate, interpolation, frame pacing, AI and pathfinding budgets

### Takeaway
Gameplay logic runs on a fixed **33 ms tick (about 30 Hz)** regardless of render rate. Rendering runs "several times faster". If logic overruns its 33 ms budget, the game slows game time rather than dropping frames. AI is budgeted spatially: the map is split into 64×64 m zones, and creatures in inactive zones (fog of war or outside radar) are "packed" out of the simulation entirely. Remote outposts run a simplified snapshot economy. Since 2.0 the simulation can run headless as a dedicated server. Clients use dead reckoning and smooth correction for creatures, with transform replication every 200 ms.

### Cited Findings
- **Fixed tick.** "Game logic updates every 33 ms, regardless of render frame rate" — [EXOR blog: navmesh, 8 Aug 2025](https://www.exorstudios.com/blog/navmesh)
- **Budget and overrun policy.** Gameplay state updates get a 33 ms budget. When economy calculations exceed it, game time slows so logic can catch up with rendering, which runs several times faster. EXOR chose this over dropping frames — [EXOR blog: Optimization, 29 May 2026](https://www.exorstudios.com/blog/rb-optimization)
- **Pathfinding frequency.** Enemy paths are recalculated several times per second, and destroyed props can change routes — [EXOR blog: Optimization](https://www.exorstudios.com/blog/rb-optimization)
- **Zone-based AI and simulation culling.** The map is divided into 64×64 m zones, each active or inactive. Zones outside fog of war or inside radar coverage are active, and creatures there run full navigation. In inactive zones creatures are "packed": removed from the simulation and unpacked when the player approaches. In an early multiplayer beta, packed creatures showed up as "empty husks with stuck animations" — [EXOR blog: Optimization](https://www.exorstudios.com/blog/rb-optimization)
- **Remote outposts.** When the player leaves an outpost, the game snapshots its economy and runs a simplified simulation there. Factories keep consuming deposits until they run out, but power is not simulated and the full economy is not updated every frame. Enemy attacks on remote outposts were cut to keep this cheap — [EXOR blog: Optimization](https://www.exorstudios.com/blog/rb-optimization)
- **Throttling.** "Target Finder Throttling" (Sep 2022) speeds up bases with many drones — [player.one](https://player.one/riftbreaker-now-runs-lot-smoother-thanks-latest-update-150553)
- **Client-server, network smoothing.** The game uses a client-server architecture. Creature transforms replicate every 200 ms (about 5 Hz). Positions are X/Z only, quantized to 16 bits (about 0.1 unit precision). Rotation uses 8 bits (about 1.4°), and speed is halved into one byte (max 51.0 units/s). Clients extrapolate by dead reckoning, then correct gradually instead of snapping. Clients compute height from a local terrain copy ("saves a third of precious bandwidth") and animation speed locally. Navigation traffic fell from over 200 KB per update to about 7–20 KB. The target is about 25 kB/s total, against 8 kB/s for well-optimized online games — [EXOR blog: navmesh](https://www.exorstudios.com/blog/navmesh)
- **Headless simulation.** The standalone dedicated server (blog of 21 Nov 2025) runs "in 'headless mode'"; "its only purpose is to handle all gameplay calculations for players". The Schmetterling Engine "can run rendering and simulation pipelines separately". Before that, the 2.0 Dedicated Server mode let a PC host without rendering the scene — [EXOR blog: Dedicated server](https://www.exorstudios.com/blog/rb-dedicated-server); [EXOR blog: Co-op update launch](https://www.exorstudios.com/blog/co-op-update-launch)

### Inferences
- The design is a fixed-step logic loop decoupled from a variable-rate renderer. Overruns trade time dilation for frame rate (as in Factorio and other factory games). Since logic runs at 30 Hz and render faster, render-side interpolation or extrapolation of transforms is implied. EXOR documents it explicitly only for network clients.
- Packing 64×64 m zones is the main lever for "very many entities". Only creatures near the player or under radar pay full AI and navigation cost. A late-game base's radar coverage therefore directly raises the simulation load.

### Gaps
- There is no public description of local (non-network) interpolation, frame pacing, or frame-limiter behaviour.
- The per-frame AI/pathfinding budget in ms, the navmesh/pathfinding algorithm (flow field vs A*), and whether it runs off the main thread are not public.
- Whether the 33 ms tick existed before 2.0 or was introduced with the multiplayer rework is not stated.

---

## 5. Memory, asset streaming, load times, map size; DX12/Vulkan usage

### Takeaway
EXOR has shipped several memory passes: about −500 MB plus streamed sound in Sep 2022, and a new memory allocator in Oct/Nov 2022 that also raised late-game CPU performance. Its asset-metadata cache cut the dedicated server from 11 GB to 600 MB. Maps are generated at runtime from hand-built tiles placed by solving a Wang-tile problem, from 1×1 up to 12×12 tiles. Official sources disagree on tile size: 128 m (2020) vs 256 m (2025) per side. The renderer is Ogre wrapped in EXOR's own abstraction layer, with DX12 ray tracing that was later disabled. EXOR has published nothing about multi-threaded command-list recording or a Vulkan backend.

### Cited Findings
- **Optimization & Maintenance update (Sep 2022).** Memory footprint fell by about 500 MB. Map generation steps were optimized to handle memory better. "Sound samples are now streamed instead of loaded fully into memory". Instance limits on monster idle sounds cut memory further. Optimized framebuffer memory formats gave up to 10% GPU gain — [player.one](https://player.one/riftbreaker-now-runs-lot-smoother-thanks-latest-update-150553)
- **Experimental update (late Oct 2022).** A "New memory allocator that results in more efficient memory use" also improves CPU performance, "especially in late-game scenarios with large bases". The same update brought "a lot of game engine changes" as groundwork for multiplayer — [player.one](https://player.one/riftbreaker-latest-experimental-update-brings-ton-technical-changes-and-151750)
- **Dedicated-server asset cache.** "the size of the server app has shrunk from 11 gigabytes to just 600 megabytes" (over 90% smaller), by caching asset metadata instead of shipping real assets. The cache also shortens load times and lowers memory use, and is regenerated each build — [EXOR blog: Dedicated server, 21 Nov 2025](https://www.exorstudios.com/blog/rb-dedicated-server)
- **Map generation (2020).** Tiles are the smallest hand-built chunks, minimum "128x128 meters" (64×64 grids of 2×2 m). Sizes run "from single-tile ones to behemoths of 12x12 tiles"; Survival used 5×5 at the time. Layout is solved as a Wang-tile variant with 0/90/180/270° rotations. Handcrafted prefabs fill masked gaps, and resources are rolled per mission. Generation "is carried out before each new Survival Mode playthrough" — [Game Developer: Systematic Chaos, Piotr Bomak, 10 Sep 2020](https://www.gamedeveloper.com/design/systematic-chaos-procedural-map-generation-in-the-riftbreaker)
- **Map size (2025), conflicting.** "The most basic tile size is 128x128 grids, which translates to 256x256 meters." "MAP SIZE (Survival Mode) - from 3x3 up to 12x12" — [EXOR blog: Custom difficulty settings, 25 Jul 2025](https://www.exorstudios.com/blog/custom-difficulty-settings). This conflicts with the 2020 article (128 m / 64 grids). Either tile size changed since 2020 or one source is wrong. At 256 m a 12×12 map is about 3.07 km per side; at 128 m it is about 1.54 km.
- **Renderer stack.** Ogre (MIT licence) was used only as the renderer; it "handled drawing pixels on screen - it didn't touch gameplay systems, tools, platform code". EXOR built the "EXOR Abstraction Layer" to decouple the engine from any single rendering backend. Everything else is EXOR's own code, called "The Schmetterling Engine" — [EXOR blog: Graphics over the years, 23 Jul 2026](https://www.exorstudios.com/blog/rb-graphics-story)
- **Rendering milestones from the same post.** Schmetterling 2.0 (2018) adopted PBR. HBAO arrived with the June 2020 demo. DX12 DXR shadows and AO came in late 2020 and were later removed after driver updates caused crashes; players can re-enable them with `d3d12_raytracing_support` set to 1 in `initial_config_win.cfg`. FidelityFX SSSR arrived in late 2022. Tiled Deferred Shading with 16×16-pixel tiles came in early 2023 ("a bit less accuracy, but performance is much better"). Volumetric lighting followed in late 2023 and transparent liquids in 2024 — [EXOR blog: Graphics over the years](https://www.exorstudios.com/blog/rb-graphics-story)
- **Engine lineage.** The game runs on Schmetterling 2.0, which also powered Zombie Driver and X-Morph: Defense — [ModDB: Schmetterling engine](https://www.moddb.com/engines/schmetterling); [Game Developer](https://www.gamedeveloper.com/design/systematic-chaos-procedural-map-generation-in-the-riftbreaker)
- **Renderer selection.** Under Proton, some users had to switch the configuration tool to DX11 to start the game, which implies DX11 and DX12 backends on PC — [ProtonDB](https://www.protondb.com/app/780310) [snippet, Proton 6.x era, user report]

### Inferences
- The memory work (allocator, streamed audio, metadata cache) and the "memory bound" remark suggest memory footprint and allocation behaviour have been as important as raw threading for late-game performance.
- Maps are generated once per session and appear to stay fully resident. The documented resident-set savings concern audio streaming and the server cache, not world streaming. Combined with zone packing, this suggests the "open world" is a bounded map up to about 3 km with no tile streaming. Unconfirmed.

### Gaps
- No public information on multi-threaded command-list recording in DX12, number of render threads, or a Vulkan backend. I found no evidence that Riftbreaker ships a Vulkan renderer at all, and no native Linux build.
- No public load-time figures for the client, and no RAM/VRAM breakdown.
- The tile-size conflict (128 m vs 256 m) is unresolved.

---

## 6. Developer statements on optimization and platforms (consoles, Steam Deck, Linux)

### Takeaway
EXOR treats optimization as continuous, "never an afterthought". It cuts polygon counts using the fixed ~25 m camera height, simplifies off-screen simulation, and accepts time dilation over frame drops. On consoles it relies on AMD FSR for 4K60 and kept console multiplayer off, keeping lower outpost limits "due to hardware limitations". Steam Deck is "Playable" with a dedicated preset. Linux/SteamOS was explicitly not guaranteed for the co-op beta.

### Cited Findings
- **Philosophy.** "optimization is never an afterthought but an integral part of the development process." High-poly sculpts (millions of polygons) are reduced to game models in the thousands, with normal maps restoring detail. The camera sits about 25 m above the ground — [EXOR blog: Optimization, 29 May 2026](https://www.exorstudios.com/blog/rb-optimization)
- **Consoles and FSR (Paweł Lekki, COO, Wccftech, 13 Oct 2021).** "It was a must for us to reach 60FPS at 4K with raytracing enabled on the Xbox Series X and the PS5." "We also use it to reach 4K at 60FPS on the Xbox Series S." "Ray traced ambient occlusion was costing us a few additional milliseconds." Both consoles use the Medium RT-shadow preset, and Series S uses standard shadow maps — [Wccftech Tech Q&A](https://wccftech.com/https-wccftech-com-the-riftbreaker-interview-talking-about-ray-tracing-next-gen-and-more/)
- **Consoles after 2.0.** "the console version of The Riftbreaker will not receive multiplayer support" (5 Nov 2025). The rework brings "much smoother performance" there too — [EXOR blog: 2.0 on consoles](https://www.exorstudios.com/blog/20-update-consoles). The outpost limit rose to 15 on PC only; other platforms are unchanged "due to hardware limitations" — [EXOR blog: Co-op open beta](https://www.exorstudios.com/blog/co-op-open-beta)
- **Steam Deck (5 Jul 2024).** Rated "Playable" (small text), with a Steam Deck preset. An update fixed new Heart of the Swamp graphics options that were not covered by the preset — [SteamDeckHQ](https://steamdeckhq.com/news/the-riftbreaker-steam-deck-default-settings/)
- **Linux.** The co-op open beta focused on Windows; Linux and SteamOS were "not guaranteed" — [EXOR blog: Co-op open beta](https://www.exorstudios.com/blog/co-op-open-beta). Older ProtonDB reports mention DLL load failures and needing DX11 — [ProtonDB](https://www.protondb.com/app/780310) [snippet]
- **Tiled deferred shading as a performance feature (early 2023).** Press called it a "free performance boost" — [Wccftech](https://wccftech.com/the-riftbreaker-to-get-free-performance-boost-thanks-to-tiled-deferred-shading/) [title only]; EXOR's own description is in [Graphics over the years](https://www.exorstudios.com/blog/rb-graphics-story)
- **Vendor ties.** AMD FidelityFX (FSR, SSSR) was integrated — [Wccftech](https://wccftech.com/https-wccftech-com-the-riftbreaker-interview-talking-about-ray-tracing-next-gen-and-more/); [EXOR blog](https://www.exorstudios.com/blog/rb-graphics-story). Intel used The Riftbreaker to demonstrate XeSS — [VideoCardz](https://videocardz.com/newz/intel-demonstrates-xess-super-resolution-technology-in-hitman-3-and-the-riftbreaker) [title/snippet only]
- **Tools independence (24 Jan 2025).** "never let any part of your project be entirely dependent on external software." EXOR moved from 3ds Max to Blender, and an animation state machine is owned by a programmer — [EXOR blog: Importance of software independence](https://www.exorstudios.com/blog/the-importance-of-software-independence)

### Inferences
- Console multiplayer is withheld and console outpost limits are lower. Together with the 8-thread hosting advice, this suggests the 2.0 authoritative simulation with 4 players and 15 outposts exceeds the console CPU or memory budget. EXOR has not stated this.
- The public "lessons learned" are mostly simulation-scope reduction rather than low-level engine engineering: zone packing, simplified outposts, removed remote attacks, throttled target finding, Lua optimization, and the allocator swap.

### Gaps
- I found no conference talk (GDC Vault, Digital Dragons) or GPUOpen/Intel developer article on Schmetterling's CPU architecture.
- I found no EXOR job posting describing the engine tech stack.
- I found no developer statement on profiling tools, Steam Deck CPU tuning, or native Linux/Vulkan plans.
- Chinese-language searches (银河破裂者 CPU/多核/引擎) returned nothing relevant.
