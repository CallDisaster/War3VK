# EXOR Studios' Schmetterling engine and The Riftbreaker (银河破裂者): history, tooling, modding, networking, platforms

Research date: 2026-11-24. Most primary material comes from the EXOR Studios blog (most posts by community manager Piotr Bomak), EXOR's official modding wiki and GitHub, and interviews with co-founder and COO Paweł Lekki. Dates are given for each item because the plan changed several times from 2025 to 2026.

## 1. Engine origin, versions, why in-house, and team size

### Takeaway
Schmetterling ("butterfly" in German) began around 2009 with Zombie Driver. EXOR chose it because commercial engine licences were far beyond the studio's budget. EXOR used the free MIT-licensed OGRE only as its renderer and wrote everything else itself, including an "EXOR Abstraction Layer" that made cross-platform ports possible. Version 2.0 (PBR, new lighting, DX12/DXR) was built for The Riftbreaker. In September 2026 EXOR confirmed that Schmetterling 3.0 is in development for its next game. The whole Riftbreaker team was 14 people in 2020. The size of the engine team itself has never been published.

### Cited Findings
- **Name:** "Schmetterling" is German for butterfly. EXOR says "we mostly just thought it was a funny word" — [EXOR blog, "The Riftbreaker Graphics Over The Years", 2026-07-23](https://www.exorstudios.com/blog/rb-graphics-story)
- **Why in-house:** Development started around 2009 with Zombie Driver. Commercial engine licences cost "hundreds of thousands of dollars", which did not fit the studio's zero-budget approach. EXOR took the free, MIT-licensed OGRE engine and used only its renderer. Gameplay systems, tools and platform code were all written in-house — [EXOR blog, 2026-07-23](https://www.exorstudios.com/blog/rb-graphics-story)
- **EXOR Abstraction Layer:** OGRE was not designed for the cross-platform work EXOR needed. EXOR therefore built the EXOR Abstraction Layer, which separates the engine from any single rendering backend and later made ports to other platforms possible — [EXOR blog, 2026-07-23](https://www.exorstudios.com/blog/rb-graphics-story)
- A Polish Q&A gives the same reason: no big budget for ready-made engines, but good programmers, so the team built its own — [PPE.pl Q&A with EXOR (Polish)](https://www.ppe.pl/blog/37612/280951/Q-amp-A-do-Exor-Studios-odpowiedzi-na-wasze-pytania.html) (seen only as a search snippet, not read in full)
- **Lineage:** The same engine runs Zombie Driver (2009), X-Morph: Defense (2017) and The Riftbreaker (2021). Work on version 2.0 began in order to support The Riftbreaker — [EXOR blog, 2026-07-23](https://www.exorstudios.com/blog/rb-graphics-story). The launch press release says the game uses the in-house "Schmetterling 2.0" engine, "previously used to create X-Morph: Defense and Zombie Driver" — [launch press release, 2021-10-14](https://thegg.net/press-releases/the-sci-fi-hack-and-slash-survival-game-the-riftbreaker-is-now-available-for-pc-playstation-and-xbox/); [AMD featured-game page](https://www.amd.com/en/gaming/featured-games/riftbreaker.html)
- **Studio background:** EXOR began as a modding group in 2003 and was incorporated in 2007 in Szczecin, Poland. Its first project was D.I.P.R.I.P., a Source Engine total conversion ("Warm Up" on Steam, October 2008). Zombie Driver followed on Steam in December 2009. Console versions: Zombie Driver HD on Xbox 360 and PS3 (2012), Ultimate Edition on Xbox One (June 2014). X-Morph: Defense: development began in 2013; released on PC, Xbox One, PS4 and Switch. The Riftbreaker: development began in 2017 — [exorstudios.com](https://exorstudios.com/)
- **1.0 vs 2.0:** 1.0 used empirical Phong diffuse/specular shading. 2.0 moved to physically based rendering (roughness and metalness, energy-conserving), with a new lighting system, a day/night cycle, and HBAO in place of SSAO. The first 2.0 demo shipped in June 2020 — [EXOR blog, 2026-07-23](https://www.exorstudios.com/blog/rb-graphics-story)
- **2.0 rendering timeline:**
  - End of 2020: DX12 ray tracing (DXR shadows from multiple lights, RTAO).
  - Late 2022: AMD FidelityFX SSSR reflections.
  - Early 2023: tiled deferred shading with 16×16-pixel tiles, which allows more lights and multiple shadow-casting lights without ray tracing.
  - Late 2023: volumetric lighting, with Into the Dark.
  - 2024: transparent liquids and water interaction, with Heart of the Swamp, made possible by the tiled deferred shading.
  - Source: [EXOR blog, 2026-07-23](https://www.exorstudios.com/blog/rb-graphics-story)
- **Ray tracing removed:** The DXR features were later taken out of the settings menu because driver updates caused crashes. Players can turn them back on with a value in `initial_config_win.cfg`, but EXOR says this is untested and may be unstable, especially in co-op — [EXOR blog, 2026-07-23](https://www.exorstudios.com/blog/rb-graphics-story)
- **Lekki on the engine (January 2021 interview):**
  - Schmetterling 2.0 is "very parallelized to support the living world" and tuned for at least 4 CPU cores.
  - DX12 Ultimate features are supported: DXR and Variable Rate Shading (FidelityFX VRS, in partnership with AMD).
  - Ray tracing is tuned for the isometric view. Rays are not cast at the sky, since "in 99% of cases the sky is clear". RT shadows replace cascaded shadow maps.
  - Source: [Wccftech interview with COO Paweł Lekki, 2021-01-30](https://wccftech.com/the-riftbreaker-interview-talking-about-ray-tracing-next-gen-and-more/)
- **Rendering APIs:** A DX11 render path also exists. Linux users switch `render_system "dx12"` to `"dx11"` in `conf/initial_config_win.cfg` — [ProtonDB user reports](https://protondb.com/app/780310). I found no evidence of a Vulkan backend in the shipped game.
- **Team size:** The development team was 14 people (September 2020), of whom at least two worked full time on marketing — [Game Developer / GameDiscoverCo Q&A with Paweł Lekki, 2020-09-23](https://www.gamedeveloper.com/business/how-to-get-nearly-250k-steam-wishlists-the-riftbreaker-way)
- **Engine repository activity:**
  - 2025: the Schmetterling repository had 1,291 commits and 17,578 file changes; the Riftbreaker game repository had 6,244 commits — [EXOR blog, "2025 In Review", 2025-12-19](https://www.exorstudios.com/blog/rb-2025-summary)
  - Since launch: more than 12,000 changes in the engine repository. The game repository went from revision 25,821 to 62,264 — [EXOR blog, "5 Years On Galatea 37", 2026-10-14](https://www.exorstudios.com/blog/rb-5-years)
- **2.0 update and the engine:** EXOR says the 2.0 update "required reworking the entire engine", with performance gains for large hordes and large bases — [EXOR blog, "2.0 Update now live on consoles", 2025-11-05](https://www.exorstudios.com/blog/20-update-consoles)
- **Schmetterling 3.0:** After 2.0 and World Expansion IV, EXOR decided to start "a new game and a new version of our engine". Most of the focus is now on the new game and on upgrading to Schmetterling 3.0. Improvements can be brought back into 2.0 for The Riftbreaker — [EXOR blog, "What's Next for EXOR Studios?", 2026-09-11](https://www.exorstudios.com/blog/rb-what-next)

### Inferences
- "Built from scratch" is slightly overstated. The engine is EXOR's own code wrapped around an OGRE-derived renderer, at least at its origin. The 2026 post does not say whether OGRE code still remains in 2.0.
- The EXOR Abstraction Layer probably enabled X-Morph: Defense's ports to PS4, Xbox One and Switch. EXOR credits it with enabling ports in general but does not name specific games.
- The engine team was likely only a few programmers inside a team of about 14–20. This is not confirmed.

### Gaps
- No published headcount for the engine or programming team. No headcount for the whole studio after 2020.
- No exact year for when 2.0 began, beyond "to support The Riftbreaker" (the game itself began in 2017).
- No public technical description of the job system, threading model or memory architecture beyond "very parallelized, at least 4 cores".
- The Tencent GWB Medium interview ("EXOR Studios and The Riftbreaker") returned HTTP 403. Its content was seen only through search snippets (modding group 2003, incorporated 2007, D.I.P.R.I.P. 2008).

## 2. Editors, content tools, scripting, data formats, and modding

### Takeaway
EXOR released its own in-house editors as the free "Riftbreaker World Editor Suite" in 2022. The suite includes level, mission (graph-based), model, workspace and "Riftbreaker" editors. Mods are distributed through Steam Workshop, mod.io and an in-game mod browser. Game logic is scripted in Lua against about 29 engine "services". Entities are text `.ent` files made of components. Mods override data either through a loose `data/` folder or through zip packs. Scope is broad (levels, campaigns, entities, weapons, towers), but engine C++ is not exposed.

### Cited Findings
- **2022 modding release:** EXOR released the World Editor Suite and added Steam Workshop, mod.io and an in-game mod browser. By October 2026 there were 1,125 mods on Steam Workshop and 505 on mod.io — [EXOR blog, 2026-10-14](https://www.exorstudios.com/blog/rb-5-years)
- **mod.io integration:** Came with the 2022-12-13 update. The World Editor Suite was updated to upload to both Steam and mod.io — [SteamDB patch notes](https://steamdb.info/patchnotes/10136362) (seen only as a search snippet). There was also a modding contest run with mod.io — [ModDB feature](https://www.moddb.com/features/the-riftbreaker-kicking-off-modding-contest-powered-by-modio)
- **Official modding wiki** ([exorstudios.github.io/riftbreaker-wiki](https://exorstudios.github.io/riftbreaker-wiki/docs/misc)) has these sections:
  - Tools: installation; Level editor; Mission editor, including "Using the graph database"; Model editor; Riftbreaker editor, including "Using injection files"; Workspace editor.
  - Lua services: about 29 services, including Building, Animation, AcidRain, Camera, Campaign, Console, Difficulty, Earthquake, Effect, Entity, Environment, Find, GameStreaming, Gui, Health, Item, Lamp, Log, Meteor, Mission, Move, Objective, Player, Resource, Sound, Tornado, Unit, UnitSpawner and Weapon.
  - Game Reflection: indexes of several hundred engine classes (for example Entity, StateMachine, TerrainGrid, LuaObject) and components (for example AIUnitComponent).
- **Entity files:** The wiki documents `.ent` components such as `MeshDesc`, `GridCullerDesc` (fits a mesh to the building grid) and `SkeletonDesc`. Towers are modded the same way as mech weapons, through equipment component slots — [wiki: custom meshes](https://exorstudios.github.io/riftbreaker-wiki/docs/modding-files/mesh-files/edit-entity-files-to-use-cutom-meshes); [wiki: equipment slots](https://exorstudios.github.io/riftbreaker-wiki/docs/modding-files/entity-files/using-equipment-component-slots)
- **The `.ent` file drives networking:** Creature speed spikes in multiplayer are clamped to the maximum speed set in the unit's `.ent` file — [EXOR blog, navmesh, 2025-08-08](https://www.exorstudios.com/blog/navmesh)
- **EXOR's GitHub** ([github.com/exorstudios](https://github.com/exorstudios)) has three public repositories:
  - `riftbreaker-tools`: "Modding and content creation tools… Extract the contents of the archive to the root folder of the game". Listed as Python, 183 open issues, last updated 2026-03-06.
  - `riftbreaker-lua-utils`: Lua helper functions, MIT licence, last updated 2023-11.
  - `riftbreaker-wiki`: a Just-the-Docs site.
- **Tools distribution:** The tools are available as "The Riftbreaker – Tools" on Steam, or as a zip from GitHub unpacked into the game folder — search summary of [wiki: tools installation](https://exorstudios.github.io/riftbreaker-wiki/docs/tools/tools-installation). The page itself would not render its steps when fetched.
- **Override mechanism:**
  - Create `data/` in the game folder, mirroring the structure of the original zip (for example `data/entities/player/character.ent`).
  - Or drop zips into `packs/`. They load in order and override the original data.
  - Works on the Steam and Game Pass PC versions.
  - Source: [Riftbreaker fandom wiki, Modding](https://riftbreaker.fandom.com/wiki/Modding)
- **Later expansions:** With World Expansion III, the new assets were added to the editor suite for custom maps and campaigns — search summary of [SteamDB patch notes](https://steamdb.info/patchnotes/14781672)
- **Mods EXOR has featured:** Killtech's "Rift Exploration Defense Industry", revisited 2026-08-31 — [EXOR blog](https://www.exorstudios.com/blog/rb-killtech-mod). The 5-year post credits modders WirawanMYT, Frognik, Killtech and ponomaryow.dmitry — [EXOR blog, 2026-10-14](https://www.exorstudios.com/blog/rb-5-years)
- **Mods on consoles:** No source says mods are supported on console versions. The fandom wiki names only Steam and Game Pass PC — [fandom wiki](https://riftbreaker.fandom.com/wiki/Modding)

### Inferences
- The editors in the suite appear to be EXOR's internal production tools, judging by their names ("Workspace editor", "graph database" missions, "injection files"), rather than a cut-down kit. This is likely but not stated outright.
- Lua is clearly the gameplay scripting layer. The service names and the lua-utils repository make this certain in practice. The engine core is C++, which is inferred and not stated.
- The reflection docs expose engine classes and components to modders. This suggests the data and script layer reaches deep, while new native systems cannot be added.

### Gaps
- I did not find which material, VFX or particle editor designers use, or the full list of file formats (`.mat`, `.particles`, `.gui`, `.logic` and so on). The wiki pages that would hold this were truncated when fetched.
- I did not find whether mods work in co-op (for example, whether all players must have the same mods). The co-op launch post does not address it.
- I could not confirm the exact release date of the first World Editor Suite (2022 per EXOR). One snippet links it to the first post-launch "Modding & Campaign Update".

## 3. Co-op multiplayer: networking model and how it was retrofitted

### Takeaway
Online co-op for up to 4 players shipped free in the 2.0 update on 2025-08-25 (PC only), after about four years of work. It retrofits a game that was single-player only for most of its development. The model is client-server, with the host (or a headless dedicated server) authoritative. Clients run prediction and dead reckoning plus local cosmetic simulation, and data is heavily quantised. It is not lockstep. A free headless Dedicated Server app followed from about late 2025, and EXOR published a setup guide for it on 2026-04-27.

### Cited Findings
- **Launch:**
  - Free 2.0 update, 2025-08-25, up to 4 players.
  - Campaign, Survival and Prologue all playable in co-op, with difficulty scaling by player count.
  - Hosting options: host and invite, an in-game Server Browser, "Join through Link/IP" (including LAN with no internet), and a "Dedicated Server" option where the hosting PC does not render the scene and the host cannot play.
  - Link/IP is the only way to play with owners on other PC storefronts.
  - The pre-2.0 build is kept on a legacy branch.
  - Source: [EXOR blog, 2025-08-25](https://www.exorstudios.com/blog/co-op-update-launch); [Game Developer press release](https://www.gamedeveloper.com/press-release/the-riftbreaker-co-op-mode-for-up-to-4-players-will-go-live-on-pc-on-august-25-th-new-cgi-trailer-revealed-); [Wikipedia](https://en.wikipedia.org/wiki/The_Riftbreaker)
- **Development length:** Almost four years, including more than a year of public closed and open beta — [EXOR blog, 2025-09-15](https://www.exorstudios.com/blog/20-console-update)
- **Client-server and creature sync (from the navmesh post):**
  - EXOR "decided that the game would operate using a client-server architecture". One PC hosts and simulates the critical elements. Clients simulate non-critical effects locally.
  - On the server, `NavMeshNetworkTransformServerComponent` samples each unit every 33 ms tick. "The server is always 'in charge' of where enemies are and which way they face."
  - Source: [EXOR blog, "Behind the Scenes: Creature Navigation in Multiplayer", 2025-08-08](https://www.exorstudios.com/blog/navmesh)
- **Quantisation (same post):**
  - Position: only X and Z are sent, scaled by 10 into 16-bit integers (about 0.1 unit precision over ±1638 units).
  - Yaw: 8 bits (256 steps).
  - Speed: halved into 8 bits (maximum 51 units/s).
  - Height (Y) is never sent. Clients keep a local terrain and obstacle height map, which saves about a third of the bandwidth.
  - Updates go out every 200 ms (about 5 Hz).
  - Movement below a speed threshold counts as idle and is not sent.
  - Source: [EXOR blog, 2025-08-08](https://www.exorstudios.com/blog/navmesh)
- **Client prediction (same post):**
  - Dead reckoning from server direction and speed.
  - Corrections are blended over several frames rather than snapped, with a stronger force when the error is large.
  - Animation is driven locally from the predicted movement.
  - Source: [EXOR blog, 2025-08-08](https://www.exorstudios.com/blog/navmesh)
- **Bandwidth (same post):**
  - Target: 25 kB/s (EXOR says the best-optimised games use about 8 kB/s).
  - Before the work: a running Canoptrix pack used more than 130 KB, and creature movement more than 200 KB per update.
  - After: about 7–20 KB, a reduction of more than 10×.
  - Lesigians, Magmoths and Hedroners still teleport.
  - Source: [EXOR blog, 2025-08-08](https://www.exorstudios.com/blog/navmesh)
- **Lag compensation (April 2025):**
  - EXOR added lag compensation through prediction. The client simulates most gameplay, and the server checks world state about twice a second.
  - Predicted elements: creature behaviour, projectiles and player navigation.
  - The game was reported playable at about 200 ms ping.
  - Data-transfer optimisation was "by far the most time-consuming" task.
  - Source: [EXOR blog, "Co-Op Status Update, April 2025", 2025-04-02](https://www.exorstudios.com/blog/coop-when-april-2025)
- **Host cost:** Simulation cost grows with world size, entity count and interactions, and "increases significantly in Co-Op". With client-server, "only the host has to take that performance hit" — [EXOR blog, Dedicated Server progress report, 2025-11-21](https://www.exorstudios.com/blog/rb-dedicated-server)
- **Dedicated server design (November 2025):**
  - A separate headless build that does no rendering.
  - Replacing full asset files with a metadata cache cut its size from 11 GB to 600 MB (more than 90%) and lowered memory use and load time.
  - The server and cache are rebuilt with every game build.
  - With no host, players vote at key moments.
  - Controlled locally through a lobby-mirroring window, or remotely through console commands.
  - A free Steam download. It can be fetched anonymously through SteamCMD, in which case it runs without DRM and accepts direct-IP connections.
  - Source: [EXOR blog, 2025-11-21](https://www.exorstudios.com/blog/rb-dedicated-server)
- **Dedicated server in use (April 2026):**
  - Launched with `cli=1 config=config.cfg`.
  - Settings include `app_mode "server"`, `campaign` (open/open, mp_story/mp_story, mp_survival/mp_survival), mission, difficulty, `server_max_players_count` (1–4), password, broadcast, pause when empty, and `disable_steam` for LAN.
  - RCON through `server_rcon_password`.
  - "Each player above [4] tanks performance considerably."
  - Source: [EXOR blog, "Dedicated Server Setup Guide", 2026-04-27](https://www.exorstudios.com/blog/rb-dedicated-setup)
- **Dedicated server release timing:** It was delayed past 2.0, and its first version was expected on the experimental branch around 2025-12 — [EXOR blog, 2025-12-19](https://www.exorstudios.com/blog/rb-2025-summary). A third-party host says a free standalone server has existed since December 2025 — [RespawnHost](https://respawnhost.com/en/the-riftbreaker-server-hosting/) (secondary). A community Docker image refers to Steam app 4114030 (v0.1.0 beta, 2026-05-28) — [GitLab riftbreaker-docker](https://gitlab.com/J3n5/riftbreaker-docker/-/tags) (community source, unofficial)
- **Problems when retrofitting (January 2026 post):**
  - Single-player shortcuts "merely delayed our payment".
  - A one-off camera hack in the Into the Dark boss arena broke for player two and caused crashes.
  - Shortcuts baked into save files caused incompatibilities.
  - Custom Campaign elements not covered in beta broke under co-op.
  - Mech death explosions became overpowered with four players, which led to Death Skulls.
  - Movement skills were reworked for co-op.
  - Source: [EXOR blog, "What We Learned in 2025", 2026-01-15](https://www.exorstudios.com/blog/rb-2025-lessons); [EXOR blog, 2025-09-29](https://www.exorstudios.com/blog/whats-next-for-the-riftbreaker)
- **Beta scale:**
  - Closed beta began early 2025. 12,075 unique users had keys by the end of April 2025, and more than 25,000 keys were sent in total.
  - About 200,000 players across closed and open beta. Open beta (June 2025) peaked above 2,800 concurrent.
  - After 2.0 the game peaked at 18,775 concurrent on Steam.
  - Source: [EXOR blog, 2025-12-19](https://www.exorstudios.com/blog/rb-2025-summary)
  - The co-op playtest drew 65,000 participants and almost 100,000 downloads — [EXOR blog, 2026-10-14](https://www.exorstudios.com/blog/rb-5-years)
- **Unplanned PvP:** A PvP mode emerged during co-op development in 2023 — [EXOR blog, 2026-10-14](https://www.exorstudios.com/blog/rb-5-years)

### Inferences
- The model is server-authoritative client-server with client-side prediction and extrapolation, not deterministic lockstep. The two EXOR descriptions fit together: authoritative creature transforms are sent at about 5 Hz, and the April 2025 post's "server checks world state about twice a second" is about correcting predicted gameplay. The post never states the exact replication scheme for buildings, projectiles or physics.
- Running server and client on one machine is the main cost, which explains why consoles were dropped (section 4) and why a headless server matters.

### Gaps
- No public description of the transport layer (Steam Networking vs custom UDP) beyond the `disable_steam` option. No description of how buildings, physics debris or projectiles are replicated, or of join-in-progress and state snapshots.
- I did not find whether the dedicated server binary exists for Linux. The setup guide only mentions `DedicatedServer.exe`.
- Mod compatibility in co-op is not documented in the sources I read.

## 4. Platforms: PC APIs, consoles, Linux and Steam Deck, porting challenges

### Takeaway
The game launched on 2021-10-14 on PC (Steam, GOG, Epic, Microsoft Store and Game Pass), PS5 and Xbox Series X|S. Last-generation (PS4 and Xbox One) availability is reported inconsistently. The PC build is DX12, with a DX11 fallback and DXR that is now hidden. There is no native Linux build: Linux and Steam Deck players use Proton, and EXOR counts them. EXOR named memory as the binding constraint on consoles. The Series S needed extra work, and EXOR abandoned online co-op on consoles in September 2025 because hosting and playing on one console uses too much memory.

### Cited Findings
- **Launch platforms:** PC (Steam, GOG, Epic), PS5, PS4, Xbox Series X and Xbox One, with PlayStation Store, Microsoft Store and Xbox Game Pass. Physical editions were available on both consoles — [launch press release, 2021-10-14](https://thegg.net/press-releases/the-sci-fi-hack-and-slash-survival-game-the-riftbreaker-is-now-available-for-pc-playstation-and-xbox/). Wikipedia lists only Windows, PS5 and Xbox Series X|S (2021-10-14) — [Wikipedia](https://en.wikipedia.org/wiki/The_Riftbreaker). In April 2021 EXOR had said PS4 and Xbox One would come "at a later date" — [Gematsu, 2021-04](https://www.gematsu.com/2021/04/the-riftbreaker-launches-this-fall-for-ps5-xbox-series-and-pc-later-for-ps4-and-xbox-one). These sources conflict.
- **Console porting constraints (January 2021):**
  - The Xbox Series X build "just works", with all RT effects targeted.
  - Series S needs extra optimisation: reduced RT, a 1080p target, and memory as the main constraint.
  - PS4 and Xbox One would need fewer simultaneous creatures and lower-resolution textures.
  - A Switch port "would be very close to a full game re-make" because the engine is tuned for at least 4 cores.
  - Source: [Wccftech, 2021-01-30](https://wccftech.com/the-riftbreaker-interview-talking-about-ray-tracing-next-gen-and-more/)
- **Console co-op cancelled (2025-09-15):** EXOR "discontinued Online Co-Op development for console platforms". Hosting and playing on the same machine "puts a significant strain on the system hardware" and "severely increases memory consumption". "It is impossible for us to run the game in multiplayer under such limitations." — [EXOR blog, 2025-09-15](https://www.exorstudios.com/blog/20-console-update)
- **Console 2.0 update (2025-11-05):** Released on PS5 and Xbox Series X|S without multiplayer. It brings the endgame, Omega creatures, loot and mission-generator changes — [EXOR blog, 2025-11-05](https://www.exorstudios.com/blog/20-update-consoles)
- **PC graphics extras:**
  - DX12 Ultimate (DXR, VRS) — [Wccftech](https://wccftech.com/the-riftbreaker-interview-talking-about-ray-tracing-next-gen-and-more/); [Gamespress DX12U press release](https://www.gamespress.com/The-Riftbreaker-adds-support-for-DirectX-12-Ultimate-with-an-impressiv)
  - Intel XeSS — [Intel developer story](https://intel.com/content/www/us/en/content-details/726657/the-developer-journey-how-intel-and-exor-implemented-xess-in-the-riftbreaker.html)
  - FidelityFX SSSR — [EXOR blog, 2026-07-23](https://www.exorstudios.com/blog/rb-graphics-story)
- **Linux:** I found no native Linux build. It runs through Proton (ProtonDB "Works great out of the box"). Users sometimes force DX11 through `initial_config_win.cfg`, and the configuration utility does not launch from Steam — [ProtonDB](https://protondb.com/app/780310); [AddictiveTips](https://www.addictivetips.com/ubuntu-linux-tips/riftbreaker-linux) ("not native to Linux"). EXOR reports that Linux concurrent players, including Steam Deck, grew from about 25 at launch to more than 200 by World Expansion IV — [EXOR blog, 2026-10-14](https://www.exorstudios.com/blog/rb-5-years)
- **Steam Deck:** Rated "Playable" (small text), and an update set suitable default graphics options for the Deck — [Steam Deck HQ](https://steamdeckhq.com/news/the-riftbreaker-steam-deck-default-settings/) (date unclear)
- **Modding platforms:** Steam and Game Pass PC versions can be modded — [fandom wiki](https://riftbreaker.fandom.com/wiki/Modding)

### Inferences
- The cancellation of console co-op (memory pressure from running server and client in one process) and the 11 GB → 600 MB dedicated-server diet point to the same architectural issue. The authoritative simulation keeps a large, full-asset memory footprint.
- Whether PS4 and Xbox One versions actually shipped is unresolved. The 2025 console posts mention only PS5 and Xbox Series, so last-generation versions, if they exist, did not get 2.0.

### Gaps
- No EXOR post-mortem on the PS5 or Xbox ports beyond the memory remarks. No mention of how the console renderers relate to the EXOR Abstraction Layer (for example GNM or AGC backends).
- Steam Deck rating date and current Valve badge not verified. Vulkan: no evidence either way for a Vulkan backend.
- Exact PS4 and Xbox One release status (see the conflict above).

## 5. Post-launch updates, DLCs, roadmap through 2026, next projects, reception

### Takeaway
EXOR has supported the game for five years. It released three paid story DLCs, each paired with a free World Expansion (2022, 2023, 2024), then the free 2.0 co-op and endgame update (2025) and World Expansion IV (2026-03-05). World Expansion V (endless Survival) is the announced last major content update, due in 2027 or later. No further DLC is planned. EXOR is now working on a new non-Riftbreaker game on Schmetterling 3.0, plus a smaller side project.

### Cited Findings
- **2021:** Version 1.0 on 2021-10-14. More than 200,000 players in the first week, a peak of 21,741 concurrent, and 11 main Steam updates that year — [EXOR blog, 2026-10-14](https://www.exorstudios.com/blog/rb-5-years)
- **2022:**
  - World Editor Suite, Workshop, mod.io and in-game mod browser.
  - World Expansion I with the paid Metal Terror DLC (linked to X-Morph: Defense), released 2022-07-18.
  - Source: [EXOR blog, 2026-10-14](https://www.exorstudios.com/blog/rb-5-years); [Wccftech](https://wccftech.com/the-riftbreaker-metal-terror-expansion-out-today); [Epic news](https://store.epicgames.com/news/the-riftbreaker-metal-terror-is-available-now)
- **2023:**
  - World Expansion II with the Into the Dark DLC (Crystal Caverns), May 2023. The Japanese wiki gives 2023-05-30.
  - Free Summer Update with 156 decorative items.
  - Source: [EXOR blog, 2026-10-14](https://www.exorstudios.com/blog/rb-5-years); [wikiwiki.jp](https://wikiwiki.jp/riftbreaker/); [GOG release news](https://gog.com/news/release_the_riftbreaker_into_the_dark_dlc_with_special_discounts)
- **2024:**
  - World Expansion III with the Heart of the Swamp DLC (Fungal Swamp, more than 70 tech items), released 2024-06-21 on PC, with console versions to follow.
  - Closed co-op beta began.
  - Source: [EXOR blog, 2026-10-14](https://www.exorstudios.com/blog/rb-5-years); [SteamDB](https://steamdb.info/app/2506610/subs); [Game Developer press release](https://www.gamedeveloper.com/press-release/the-riftbreaker-receives-the-biggest-gameplay-expansion-up-to-date-and-a-new-portion-of-the-story-campaign-in-the-heart-of-the-swamp-dlc-)
- **2025:**
  - Open beta in June.
  - Free 2.0 update on 2025-08-25 (co-op, Megastructures, Omega creatures, loot system); on consoles 2025-11-05 without co-op.
  - 2.0 had originally been planned as the last update, but player support led EXOR to add more World Expansions.
  - Source: [EXOR blog, 2025-12-19](https://www.exorstudios.com/blog/rb-2025-summary)
- **World Expansion IV (2026-03-05, free):**
  - Open Campaign mode (no story, start in any biome, solo or up to 4 players).
  - Cryo Fields ice biome.
  - Larger storage buildings and new towers, including the Icicle Tower.
  - Source: [EXOR blog](https://www.exorstudios.com/blog/rb-open-campaign); [RPGGamers](https://rpggamers.com/news/open-campaign-mode-now-available-in-the-riftbreaker); [EXOR WE IV blog](https://www.exorstudios.com/blog/rb-we4)
- **World Expansion V:**
  - Free, and "the last major content update for The Riftbreaker".
  - Optional endless Survival (no final wave; the current mode ends at a 90-minute timer).
  - A Survival map generator (size, non-square shapes, resource density, threat level).
  - New Metallic Lakes biome.
  - "It won't be this year", so 2027 or later.
  - Source: [EXOR blog, 2026-11-23](https://www.exorstudios.com/blog/rb-steam-awards-2026); [EXOR blog, 2026-09-11](https://www.exorstudios.com/blog/rb-what-next)
- **No more DLC:** "We are not planning any new DLC for The Riftbreaker." — [EXOR blog, 2026-09-11](https://www.exorstudios.com/blog/rb-what-next)
- **Next projects:**
  - September 2025: part of the team keeps supporting The Riftbreaker. The rest started pre-production on a new game, "not a sequel to The Riftbreaker or any other of our titles" — [EXOR blog, 2025-09-29](https://www.exorstudios.com/blog/whats-next-for-the-riftbreaker)
  - September 2026: the new game is in early concept on Schmetterling 3.0 (the post does not explicitly say the new game uses 3.0). A smaller side project will be revealed between World Expansion V and the next big announcement. A sequel is "probably not happening for a long time" — [EXOR blog, 2026-09-11](https://www.exorstudios.com/blog/rb-what-next)
  - A summary of the 5-year post claimed an unannounced project "set in The Riftbreaker's universe". This contradicts the two posts above and may be a summarisation error — [EXOR blog, 2026-10-14](https://www.exorstudios.com/blog/rb-5-years)
- **Commercial results:**
  - One million copies sold on Steam and two million players across all platforms and subscriptions — [EXOR blog, 2025-12-19](https://www.exorstudios.com/blog/rb-2025-summary)
  - More than 3,000,000 players across all platforms; more than 25,000 Steam reviews, over 90% positive; 1,100+ automated save/load test runs (4,000+ hours) — [EXOR blog, 2026-10-14](https://www.exorstudios.com/blog/rb-5-years)
- **Critics:** Metacritic PC 83, Xbox Series X|S 80; IGN 8/10; PC Games 90 — [Wikipedia](https://en.wikipedia.org/wiki/The_Riftbreaker)
- **Hardware benchmark use:**
  - The built-in CPU benchmark is widely used. PC Games Hardware's 2022 CPU suite uses the "Ultimate Attack" scene and lists the engine as Schmetterling 2.0 — [PCGH](https://www.pcgameshardware.de/CPU-CPU-154106/Specials/Benchmark-FAQ-Anleitung-1356386/4/)
  - DSOGaming used the CPU test (hundreds of enemies) and found a modern quad-core is the minimum for smooth play — [DSOGaming](https://www.dsogaming.com/pc-performance-analyses/the-riftbreaker-pc-performance-analysis/)
  - It appears in CPU reviews by eTeknix and Overclock3D — [eTeknix 14th gen review](https://eteknix.com/intel-14600k-14700k-14900k-cpu-review/19); [Overclock3D Core Ultra 200S review](https://overclock3d.net/reviews/cpu_mainboard/intel-core-ultra-200s-cpu-review/14/)
- **Awards:** EXOR is campaigning for a Steam Awards "Labor of Love" nomination (nominations open 2026-11-23 to 2026-11-30) — [EXOR blog, 2026-11-23](https://www.exorstudios.com/blog/rb-steam-awards-2026). The game is not on the 2026 Digital Dragons Best Polish Game shortlist — [Gamers' Temple](https://www.gamerstemple.com/news/2026/03/25/digital-dragons-announces-game-awards-nominations)

### Inferences
- The Riftbreaker's built-in CPU benchmark gave Schmetterling more visibility as a technical showcase (a CPU-bound, heavily threaded horde simulation) than any award did.
- The new game probably uses Schmetterling 3.0, given the September 2026 wording, but EXOR has not explicitly confirmed it.

### Gaps
- No confirmed awards list. A Tencent GWB awards page appears to list The Riftbreaker with a bronze placement (year and category unclear), but it failed to load.
- No date for World Expansion V beyond "not 2026". No name, genre or date for the new game or the side project.

## 6. Developer talks, technical blog series and interviews

### Takeaway
EXOR has given very few conference talks. The only one I could confirm is an Intel-sponsored GDC 2022 session on XeSS. Its technical explaining happens mainly on its own weekly blog (Piotr Bomak, with "Behind the Scenes" posts) and in interviews with co-founder and COO Paweł Lekki. I found no Digital Dragons talk by EXOR.

### Cited Findings
**Conference talks and videos**
- **GDC 2022, "The Developer Journey: How Intel and EXOR implemented XeSS in Riftbreaker" (Presented by Intel):** Programming track. Speakers: Bartosz Boczula (Intel), Paweł Lekki and Andrzej Czajkowski (EXOR). Covers integrating Intel's XeSS upscaler — [GDC Vault](https://www.gdcvault.com/play/1027820/The-Developer-Journey-How-Intel); [Intel content page](https://intel.com/content/www/us/en/content-details/726657/the-developer-journey-how-intel-and-exor-implemented-xess-in-the-riftbreaker.html)
- **"The Riftbreaker and XeSS: Bringing Xe Tech to Galatea":** Intel video on the XeSS integration — [YouTube](https://www.youtube.com/watch?v=9pk_D55kyVM)
- **"The Riftbreaker – Gameplay with Developer Commentary":** developer-narrated gameplay — [YouTube](https://www.youtube.com/watch?v=qLWgpl1l_Bo)

**Interviews**
- **Wccftech (Paweł Lekki, COO), 2021-01-30:** Schmetterling 2.0, DXR shadows and AO, FidelityFX VRS, Series X and Series S memory, last-generation and Switch limits — [link](https://wccftech.com/the-riftbreaker-interview-talking-about-ray-tracing-next-gen-and-more/)
- **GamingBolt (co-founder Paweł Lekki), May 2019:** genre mix and design — [link](https://gamingbolt.com/the-riftbreaker-interview-an-amalgamation-of-multiple-genres)
- **Game Developer / GameDiscoverCo (Simon Carless with Paweł Lekki), 2020-09-23:** 14-person team, how they built about 250k wishlists, demos, streams twice a week from trunk — [link](https://www.gamedeveloper.com/business/how-to-get-nearly-250k-steam-wishlists-the-riftbreaker-way)
- **Tencent GWB, Medium:** studio history from 2003 and the engine (seen only through snippets; the page returned 403) — [link](https://medium.com/tencentgwb/exor-studios-and-the-riftbreaker-c29f00f3ac8a)
- **Epic Games Store news, "Total Annihilation meets Factorio in The Riftbreaker":** the game came out of an internal design competition (seen only as a snippet) — [link](https://store.epicgames.com/news/total-annihilation-meets-factorio-in-the-riftbreaker)

**EXOR blog technical posts** (exorstudios.com/blog, by Piotr Bomak unless noted)
- [Creature Navigation in Multiplayer](https://www.exorstudios.com/blog/navmesh) (2025-08-08): networked navmesh transforms, quantisation, dead reckoning, bandwidth cut of more than 10×.
- [Co-Op Status Update, April 2025](https://www.exorstudios.com/blog/coop-when-april-2025) (2025-04-02): lag compensation through prediction, lobby rework, data-transfer optimisation.
- [Dedicated Server Progress Report](https://www.exorstudios.com/blog/rb-dedicated-server) (2025-11-21): headless server, asset metadata cache (11 GB → 600 MB), voting, SteamCMD without DRM.
- [Dedicated Server Setup Guide](https://www.exorstudios.com/blog/rb-dedicated-setup) (2026-04-27): CLI and config keys, RCON, four-player limit.
- [2.0 Console Information](https://www.exorstudios.com/blog/20-console-update) (2025-09-15): why console co-op was dropped (memory).
- [2025 In Review](https://www.exorstudios.com/blog/rb-2025-summary) (2025-12-19): beta statistics, engine and game repository commit counts.
- [What We Learned in 2025](https://www.exorstudios.com/blog/rb-2025-lessons) (2026-01-15): post-mortem on retrofitting co-op.
- [Prototype / First Playable](https://www.exorstudios.com/blog/rb-prototype) (2026-01-30): early proof-of-concept scope and reused assets from X-Morph and D.I.P.R.I.P.
- [The Rules Behind the Guns](https://www.exorstudios.com/blog/rb-weapon-design) (2026-07-10): weapon design.
- [The Riftbreaker Graphics Over The Years](https://www.exorstudios.com/blog/rb-graphics-story) (2026-07-23): the engine's origin (OGRE plus the EXOR Abstraction Layer), 1.0 → 2.0 PBR, and the rendering feature timeline.
- [Making trailers](https://www.exorstudios.com/blog/rb-making-trailers) (2026-08-07): the trailer pipeline.
- [What's Next for EXOR Studios?](https://www.exorstudios.com/blog/rb-what-next) (2026-09-11): Schmetterling 3.0 and the new game.
- [5 Years On Galatea 37](https://www.exorstudios.com/blog/rb-5-years) (2026-10-14): statistics retrospective.

### Inferences
- EXOR's GDC appearance was a vendor-sponsored session (Intel), typical for a small studio partnered with GPU vendors (AMD FidelityFX, Intel XeSS). There is no independent engine-architecture talk on record.

### Gaps
- I found no Digital Dragons, Poznań Game Arena, GIC or other Polish conference talks by EXOR. Searches in English and Polish returned nothing. This does not prove none exist, since the Digital Dragons YouTube archive was not checked directly.
- There is no deep-dive post on the core engine architecture (threading, ECS-like component model, renderer internals) apart from the graphics retrospective.
