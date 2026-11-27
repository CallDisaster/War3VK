# The Riftbreaker (银河破裂者) / Schmetterling engine: physics, world interaction and destructibility

Researched 2026-11-24. The game launched 14 Oct 2021, co-op arrived with the 2.0 Update on 25 Aug 2025, and World Expansion IV shipped 5 Mar 2026. Primary sources are EXOR Studios' own dev diaries and patch notes, read in full as the Steam copies served by the public Steam News API (app 780310, 566 posts, Mar 2019 to Nov 2026). The same posts appear on exorstudios.com/blog, but that domain could not be fetched directly. The second primary source is the Riftbreaker Modding Wiki at exorstudios.github.io. It is hosted under the `exorstudios` GitHub organisation, run by community maintainers, and its "game-reflection" pages list the engine's component and class fields. Paraphrases below are mine. Field and class names are copied exactly.

## Q1. Which physics engine does Schmetterling use, and what does it simulate?

### Takeaway
EXOR has never named a physics middleware in anything I found. The data formats, though, point strongly to NVIDIA PhysX (inferred, not confirmed): collision meshes are `.nxs` files, and reflected fields are literally named `physxMesh_id`, `physx_group_id` and `physx_material_id`. Rigid bodies come in static, dynamic and kinematic types, and dynamic rigid bodies are used for debris and gibs. Vegetation bending, wind, shockwaves, fire spread and creature crowd movement are separate in-house systems that do not run through the rigid-body solver. I found no evidence of ragdolls or cloth.

### Cited Findings
- Schmetterling is EXOR's in-house engine. The renderer was taken from the MIT-licensed OGRE engine, and everything else was built in-house. The same 2026 post credits X-Morph: Defense (2017) with "more spectacular physics interactions". — [Steam/EXOR: The Evolution of The Riftbreaker Graphics, 2026-07-23](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/1839041357025973)
- EXOR calls the destructible environment a key feature of X-Morph: Defense and says it doubts that level of destruction would have been achievable in another engine at the time. It names "a new physics model, like in the case of X-Morph: Defense" as an example of a feature it could add because it owns the code. The engine uses a simple Entity Component System with human-readable files and no asset baking. EXOR also says the engine is tuned for single-player isometric games and is poorly suited to anything else. — [Steam/EXOR: The Schmetterling Engine: Pros and Cons, 2023-10-20](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/5218041989046778322)
- Entity physics is declared in a `PhysicsDesc` block holding `PhysicsObjectDesc` objects with `type` (e.g. `static`, `dynamic`, `kinematic`), `group_id` and `physics_material`. `Shapes` can be a `PhysicsMeshShape` pointing to a `.nxs` collision mesh (example: `meshes/props/special/alien_structures/Modding_Tutorial_c1.nxs`), or a `PhysicsCapsuleShape`, `PhysicsBoxShape` or `PhysicsSphereShape`. Documented `group_id` values are building, building_small, loot, vegetation, destructible, world, world_blocker, wreck, grenade, ground_unit and floor. `physics_material` values include default, gibs_light and grenade_light. A separate `GridCullerDesc` uses the same shapes to stamp the building-grid footprint. — [Riftbreaker Modding Wiki: Edit entity files to use custom meshes](https://exorstudios.github.io/riftbreaker-wiki/docs/modding-files/mesh-files/edit-entity-files-to-use-cutom-meshes)
- Reflected `PhysicsObjectDesc` fields: `group_id`, `create_flags`, `physics_material`, `physics_user_flag_mask`, `Shapes`, `initial_force`, `linear_velocity`, `angular_velocity`, `inertia`, `associated_bone`, `density`, `mass`, `contact_offset`, `rest_offset`, `min_velocity_iteration_count`, `min_position_iteration_count`, `sleep_threshold`, `dominance`, `linear_damping`, `angular_damping`. — [Modding Wiki: PhysicsObjectDesc](https://exorstudios.github.io/riftbreaker-wiki/docs/game-reflection/components/physics_object_desc/)
- Debris descriptors carry PhysX-named fields. `CachedPhysicsDebrisDesc` has `mesh_id`, `physxMesh_id`, `material_id`, `offset` and `attachment`. `CachedDestroyPattern` has `physx_group_id`, `physx_material_id`, `part_mass`, `part_sleep_threshold`, `part_rest_offset`, `part_contact_offset`, `part_life_time`, `part_linear_damping`, `is_skeleton`, `cached_dynamic_debris_vec` and `cached_bone_debris_vec`. — [Modding Wiki: CachedPhysicsDebrisDesc](https://exorstudios.github.io/riftbreaker-wiki/docs/game-reflection/components/cached_physics_debris_desc/); [Modding Wiki: CachedDestroyPattern](https://exorstudios.github.io/riftbreaker-wiki/docs/game-reflection/classes/cached_destroy_pattern/)
- Other physics classes in the reflection index:
  - Components: `PhysicsComponent`, `PhysicsStaticComponent`, `PhysicsDynamicComponent`, `PhysicsKinematicComponent`
  - Shapes: `PhysicsHeightFieldShape` (fields `mesh`, `scale`; used for terrain)
  - Events: `PhysicsCollisionEvent`, `PhysicsEnteredTriggerEvent`, `PhysicsLeftTriggerEvent`, `PhysicsJointBreakEvent`, `PhysicsSleepEvent`, `PhysicsWakeupEvent`
  - Requests: `PhysicsAddForceRequest` (fields `Entity`, `Force`, `Mode`), `PhysicsAddForceAtWorldPointRequest`
  - Collision: `AnimatedCollisionDesc`

  — [Modding Wiki class index (menu)](https://exorstudios.github.io/riftbreaker-wiki/docs/modding-files/mesh-files/edit-entity-files-to-use-cutom-meshes); [PhysicsHeightFieldShape](https://exorstudios.github.io/riftbreaker-wiki/docs/game-reflection/classes/physics_height_field_shape/); [PhysicsAddForceRequest](https://exorstudios.github.io/riftbreaker-wiki/docs/game-reflection/events/physics_add_force_request/)
- The official mesh exporter tutorial says collision should be built from simple convex shapes. A concave model must be split into several convex collision hulls, and more hulls and polygons cost more performance. — [Steam/EXOR: EXOR Mesh Exporter tutorial, 2022-09-21](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/4589754330728607548)
- The engine has a `PhysicsSystem`. For co-op lag compensation EXOR planned to let it "travel back in time" by keeping a history of entity positions, which required refactoring and simplifying it so results stay consistent. — [Steam/EXOR: Co-op when? A couple (thousand) words on the subject, 2022-08-05](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/4598757090453851294)
- Patch notes on collision changes:
  - Dec 2024 closed co-op beta: "2D collisions have been turned off", mainly affecting projectiles hitting hitboxes. To compensate, most projectiles got an invisible 1-metre diameter. — [Steam/EXOR: Closed Co-Op Beta Update, 2024-12-10](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/1785321795770922)
  - Jul 2025: added `PhysicsClientDisableCollisionComponent` to handle physics interactions correctly when Vine Walls are cut down. — [Steam/EXOR: Open Beta Update, 2025-07-09](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/1803527891923203)
- The dedicated server still needs 3D asset metadata such as bounding boxes for collisions and "other crucial physics interactions". EXOR built a metadata cache so the server can simulate without the full assets. — [Steam/EXOR: Dedicated Server - Progress Report, 2025-11-21](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/1816849002014303)
- Secondary, not verified: a search snippet of a Wccftech interview says X-Morph: Defense's destruction was powered by NVIDIA PhysX. wccftech.com could not be fetched to check the wording. — [Wccftech: The Riftbreaker Interview](https://wccftech.com/the-riftbreaker-interview-talking-about-ray-tracing-next-gen-and-more)

### Inferences
- PhysX is the probable rigid-body back end, although EXOR has not stated it. The evidence:
  - `.nxs` is the file extension of the NovodeX/PhysX cooked-mesh stream format.
  - The field names `physxMesh_id`, `physx_group_id` and `physx_material_id` appear directly in the reflection data.
  - The rigid-body fields match PhysX API concepts one to one: contact and rest offsets, sleep threshold, min position and velocity solver iteration counts, dominance group, and damping.
  - The convex-hull-only authoring rule matches PhysX's requirement for convex dynamic shapes.
  - X-Morph: Defense, the previous game on the same engine, reportedly used PhysX.

  The PhysX version (3.x, 4.x or 5.x) is unknown.
- Simulation by subsystem:
  - Rigid bodies: static colliders for buildings, rocks and props, kinematic bodies, and dynamic debris and gibs.
  - Triggers and joints: collision and trigger events exist, and `PhysicsJointBreakEvent` suggests breakable joints exist somewhere.
  - Terrain: a heightfield collision shape.
  - Vegetation bending and trees: a custom spring model, not PhysX (see Q2/Q3).
  - Creature crowds: custom flow-field and soft-body forces, not rigid bodies (see Q4).
- "2D collisions have been turned off" (Dec 2024) implies the game used to keep a separate 2D (top-down) collision path for projectile hits, which was retired during co-op work.

### Gaps
- No official statement naming the physics middleware or its version. I found no PCGamingWiki middleware entry (page returned 403), no binary or DLL listing, and no GDC or Digital Dragons talk. The 2019 "Schmetterling Engine AMA on Reddit" is announced in the Steam feed, but its content was not found.
- No evidence either way on ragdolls. Creature deaths use gibs and bone-attached debris (`CachedBoneDebrisDesc`, `is_skeleton`), not documented ragdolls. Nothing on cloth.
- Whether PhysX runs on the CPU only (very likely, given console ports and no GPU-PhysX marketing) is not documented.

## Q2. How does destruction work (vegetation, rocks, buildings, terrain), and does it persist?

### Takeaway
Destruction is pre-authored, not procedural fracture.
- Entities move through HP-threshold "destruction levels" that swap mesh, material and effects and spawn pre-cut parts as short-lived dynamic rigid bodies, which later dissolve.
- Trees are pre-cut into many pieces (leaves included) and leave a stump.
- Buildings leave persistent, Houdini-generated wreck models.
- Crystal Caverns rock is a volume of stacked boulder entities. Only the exposed shell is spawned, and dug cells stay removed. Crystal and vine walls regrow.
- I found no evidence of terrain heightfield deformation or craters.

### Cited Findings
- Destruction levels (2019): most objects in EXOR games can be damaged or destroyed.
  - Small entities such as trees have only two states, intact or destroyed. Entities with more HP get "destruction levels", which are HP thresholds; the HQ looks different at 100%, 75% and 10%.
  - Crossing a threshold swaps the material to show cracks and holes and fires particle effects at hand-placed attachment points.
  - It also spawns physical parts with individual weight, dimensions, buoyancy and friction, textured like the parent. A force from the object's centre pushes them out, with randomised direction and power that always points away from the object.
  - Particle effects can be time-sequenced, for example the multi-explosion HQ collapse.
  - EXOR says the purpose is player feedback, and creatures use the same system to look wounded.

  — [Steam/EXOR: KABOOM-BOOM - explosion sequences, 2019-11-22](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/2468465044720338157)
- Reflection data for the same system:
  - `DestructionLevel` fields: `health`, `destroy_comp_delay`, `destroy_state_change_effect_group`, `destroyed_state_mesh`, `destroyed_state_material`, `destroyed_state_effect_group`, `destroy_comp_remove`, `skip_effects_in_coop`.
  - `DestroyPattern` fields: `explosion_type`, `explosion_min_power`, `explosion_max_power`, `part_prefix`, `part_prefix_center`, `part_material`, `part_physics_material`, `part_mass`, `part_sleep_threshold`, `part_rest_offset`, `part_contact_offset`, `part_lifetime`, `part_linear_damping`, `part_custom_dissolve`.
  - `DestroyDesc` fields: `DestroyPatterns`, `CachedDestroyPattern`, `dissolve_time`.

  — [Modding Wiki: DestructionLevel](https://exorstudios.github.io/riftbreaker-wiki/docs/game-reflection/classes/destruction_level/); [DestroyPattern](https://exorstudios.github.io/riftbreaker-wiki/docs/game-reflection/classes/destroy_pattern/); [DestroyDesc](https://exorstudios.github.io/riftbreaker-wiki/docs/game-reflection/components/destroy_desc/)
- Gibs from destroyed enemies and environment parts are removed with a shader dissolve, not alpha fade: a noise texture plus a threshold that moves over time, with no emissive glow because there are so many of them. — [Steam/EXOR: Dissolving weapons and other small elements, 2019-08-07](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/2412160539850683404)
- Trees and plants:
  - Plant models are pre-cut into many smaller pieces, leaves included, which spawn when the plant is destroyed. Their flight direction partly follows the attack direction, with randomness, and the spawn order varies. Splinter and leaf particles are added, and a stump remains.
  - Burning plants dissolve to a burnt texture while their vertices glow orange.

  — [Steam/EXOR: Dissolving and breaking trees in The Riftbreaker, 2019-07-31](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/2412159905923003131)
- Tree physics is a spring model with a break threshold.
  - `TreeDesc` fields: `tree_collapse`, `fake_tip_mass`, `spring_constant`, `damping_constant`, `falling_force`, `falling_mass`, `bend_break_threshold`, `fall_impulse_scale`, `burned_spring_scaler`, `fall_tree_effect`, `bird_effect`, `bird_emission_probability`.
  - `TreeComponent` fields: `max_tip_displacement`, `tip_displacement`, `tip_velocity`, `impulse_slope`.
  - Events: `TreeFallEvent`, `TreeFallRequest`.

  — [Modding Wiki: TreeDesc](https://exorstudios.github.io/riftbreaker-wiki/docs/game-reflection/components/tree_desc/); [TreeComponent](https://exorstudios.github.io/riftbreaker-wiki/docs/game-reflection/components/tree_component/)
- A tree bends and springs back on a light collision. Too high an approach angle or speed exceeds the maximum bending force and snaps the trunk. Each prop has its own bend amount, recovery speed, pivot and breaking point, and strong wind can break trees too. — [Steam/EXOR: Small Details We're Proud Of, 2026-05-15](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/1832700592792060); [Steam/EXOR: Weather events: Wind, 2020-04-22](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/3112493747263367875)
- Building ruins arrived with World Expansion II / Into the Dark (2023).
  - A fully destroyed building leaves a building-specific wreck that persists with unlimited lifetime. It can be repaired at full price or deconstructed, including with mass tools.
  - Wreck models were generated in Houdini: a large cube with an irregular bottom slides down through the building mesh, deleting polygons and capping the cut with a burnt-metal surface. Weeks of modelling became days.

  — [Steam/EXOR: Procedurally Generated Building Ruins, 2023-04-14](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/6539831519489352826)
- Rock excavation in Crystal Caverns (Into the Dark, May 2023):
  - Rock is either indestructible structural formations or destructible rock.
  - Destructible rock is made of individual boulders densely stacked in "prefabs". To save performance only the outside walls are rendered, and new boulders spawn as you dig.
  - Varied boulder shapes and rotations avoid square-only digging, which a grid of 2x2 wall pieces would force.
  - Players dig with the drill arm (or nukes), and large creatures dig tunnels into bases.

  — [Steam/EXOR: Rock Excavation: First Look, 2023-01-27](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/5035622109513423003)
- Map tiles carry a "destructible rocks volume" logic structure. The engine fills it with rocks automatically, and generator masks cut out caves or ceiling holes. Filling everything would risk creatures spawning inside walls. — [Steam/EXOR: Designing Map Tiles for the Caverns Biome, 2023-03-24](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/5143713753732747505)
- `DestructibleVolumeComponent` fields: `removed_entities`, `culled_cell_entities`, `removed_cell_entities`, `cover_material`, `on_wall_hit_effect`, `navigation_cost_type`, `rebuild_mask`, `rebuild_cover_timer`. A `DestructibleVolumeCullCellsInRadiusRequest` event and `DestructibleCellComponent` / `DestructibleWallComponent` also exist. — [Modding Wiki: DestructibleVolumeComponent](https://exorstudios.github.io/riftbreaker-wiki/docs/game-reflection/components/destructible_volume_component/)
- EXOR said the digging was inspired by voxel games such as Minecraft: walls are divided into chunks, and chunk size and dig speed were iterated for smoothness. Secondary source summarising a Steam post. — [GamesHorizon, 2023-11-27](https://gameshorizon.com/news/the-riftbreaker-devs-open-up/)
- Regrowing or rebuilding terrain features:
  - Crystal Walls regrow 60 s after destruction, at reduced HP that regenerates. — [Steam/EXOR: Into the Dark available now!, 2023-05-29](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/5151600576603186892)
  - Drilled Limestone Walls stay open, while Vine Walls (Swamp biome, 2024) grow back seconds after being cleared. — [Steam/EXOR: Enter the Maze of Vines, 2024-02-15](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/8033928544493210263)
- Vegetation regrowth: plants regrow through `VegetationLifecycleComponent` (fields `chain_update_treshold`, `destroy_on_update`).
  - A Jun 2023 fix stopped trees regrowing several times in one spot. — [Steam/EXOR: WE II Maintenance Update, 2023-06-14](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/5126832680916505142)
  - World Expansion III (2024) added a Fertilizer item and a "Blooming Air" weather event that speed regrowth. — [Steam/EXOR: World Expansion III Open Beta, 2024-05-24](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/5741605105610762727)
  - Since Jun 2025, ambient plants harvested by drones grow back. — [Steam/EXOR: Open Beta Update, 2025-06-27](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/1803527891539293)
  - Dec 2025: "VegetationLifeCycleSystem: disable visibility check for re-growth mode". — [Steam/EXOR: Dedicated Server Experimental Release, 2025-12-11](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/1818752592124181)
- Persistence and saves: a Jul 2021 beta note says world transforms are no longer saved, which cut save size by a lot. — [Steam/EXOR: Beta Stability and QoL Update, 2021-07-08](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/4032392655114296499)
- Limits on debris parts:
  - Dec 2025: "Optimized tornado and gravity hole destructible part limits" for PS5, Xbox and Steam Deck, also fixing a crash in extreme cases. — [Steam/EXOR: Dedicated Server Experimental Release, 2025-12-11](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/1818752592124181)
  - Feb/Mar 2026: "Fixed debris limit calculation - improved performance in high density scenarios" and "Optimized destructible parts limit for the Steam Deck". — [Steam/EXOR: World Expansion IV Free Update, 2026-03-05](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/1826362059921906)
- Grid Culler footprints were removed from many medium trees and props, so players no longer have to cut down trees before building. This first appeared in the 14 Apr 2025 closed co-op beta and is repeated in the open-beta and 2.0 notes. — [Steam/EXOR: Co-Op Campaign is in Open Beta!, 2025-06-17](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/1802354289716643)

### Inferences
- The pipeline is "state swap plus pre-cut chunks". Artists author part meshes named by `part_prefix` / `part_prefix_center`, and the engine spawns them as dynamic PhysX bodies with per-pattern mass, sleep threshold and damping. They live for `part_lifetime`, then dissolve. Nothing suggests runtime Voronoi or procedural fracture.
- Rock "voxels" are not true voxels. They are boulder entities on a cell layer of the destructible volume, with only the exposed shell instantiated (`culled_cell_entities`). Destroying cells changes navigation cost (`navigation_cost_type`), which is how digging opens paths for creatures.
- Persistence is gameplay-level, not physics-level: ruins, regrowth and removed rock cells persist, while debris is transient and capped by platform-specific "destructible part limits".

### Gaps
- No evidence of terrain heightfield deformation, craters or persistent scorch marks. `DecalComponent` / `DecalSystem` exist, but their use for explosion marks and how long decals last are undocumented.
- Exact debris caps per platform are not published.
- Unknown whether walls and towers use multi-level destruction or just ruins.

## Q3. How do weapons, explosions, fire, acid, lightning and weather interact with the environment, and how is it simulated?

### Takeaway
Environmental reactions are entity-and-component systems that run on the 30 Hz logic tick. They are not cellular-automaton grids.
- Fire spreads by a per-tick probability roll among `FlammableComponent` entities within range of a burning source, with the range scaled by size and offset by wind.
- Explosions emit an instant radial shockwave plus a physical expanding ring that bends vegetation and pushes water.
- Weather events (wind, tornadoes, acid rain, hail, monsoon, fire and acid tornadoes, meteors, earthquakes) are scripted services.
- Water has a shader wave simulation driven by contact with physical elements.

### Cited Findings
- Vegetation forces:
  - Two wind kinds exist: local (radius-limited, e.g. a tornado) and global (map-wide sway, varied in direction and strength across the map).
  - Shockwaves come in two forms: an instant one that applies force within a radius scaled by explosion size, and a "physical shockwave", an expanding ring that reaches farther grass afterwards.
  - Bending comes from any entity with a `BendingComponent` (the mech, enemies, rockets), weakening with distance.
  - Each logic update takes a weighted average of all forces. Plants are Idle, Bending or Recovering, and bending is a vertex shader using a parametric square function with a tuned restoring-force curve.

  — [Steam/EXOR: Vegetation system in The Riftbreaker, 2019-07-26](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/3364670677182142184); also reprinted with parameter detail (recovery time, damping, oscillation phases, slope factor) at [Game Developer, Piotr Bomak, 2019-07-30](https://www.gamedeveloper.com/design/creating-a-vegetation-system-that-reacts-to-the-environment-2)
- Reflection data for the same systems:
  - `VegetationComponent` fields: `current_object_force`, `current_wind_force`, `bending_wind_scale`, `bending_object_scale`, `bending_recovery_delay`, `breaking_force_threshold`, `bending_spring_time`, `bending_spring_damping`, `bending_spring_phases`, `bending_spring_slope_factor`.
  - `VegetationBendingComponent` fields: `bending_power`, `bending_radius`.
  - `ShockWaveComponent` fields: `power`, `speed`, `radius`, `unlimited`.
  - `ShockWaveDamageComponent` fields: `damage_factor`, `head`, `tail`, `visited_ents`.
  - Wind classes: `DirectionalWindComponent`, `PointWindComponent`, `WindReceiverComponent` (field `force`).

  — [Modding Wiki: VegetationComponent](https://exorstudios.github.io/riftbreaker-wiki/docs/game-reflection/components/vegetation_component/); [VegetationBendingComponent](https://exorstudios.github.io/riftbreaker-wiki/docs/game-reflection/components/vegetation_bending_component/); [ShockWaveComponent](https://exorstudios.github.io/riftbreaker-wiki/docs/game-reflection/components/shock_wave_component/); [ShockWaveDamageComponent](https://exorstudios.github.io/riftbreaker-wiki/docs/game-reflection/components/shock_wave_damage_component/)
- In 2026 EXOR added that rocket thrusters, bullet air turbulence and meteors passing overhead also bend plants. The system costs little performance and can be turned off in options for players sensitive to screen motion. — [Steam/EXOR: Small Details We're Proud Of, 2026-05-15](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/1832700592792060)
- Fire model:
  - `FlammableComponent` sets an ignition probability and a burn time. Every logic update the game collects the objects within range of open fire and rolls for each.
  - A burning object gets a `BurningComponent` and becomes a fire source, with spread range scaled by size and a burning rate that sets how often spread is attempted. It also gets particles and a mesh dissolve.
  - Wind affects the spread.

  — [Steam/EXOR: Vegetation system in The Riftbreaker, 2019-07-26](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/3364670677182142184)
- Reflected fire fields:
  - `FlammableComponent`: `fire_probability`, `fire_spread_interval`, `fire_spread_radius`, `burning_time`, `burned_ember_time`, `burned_min_glow`, `burned_recovery_time`.
  - `BurningComponent`: `spread_timer`, `spread_offset`, `spread_target_mask`, `spread_radius`, `spread_chance_override`, `burning_interval`, `state`.

  — [Modding Wiki: FlammableComponent](https://exorstudios.github.io/riftbreaker-wiki/docs/game-reflection/components/flammable_component/); [BurningComponent](https://exorstudios.github.io/riftbreaker-wiki/docs/game-reflection/components/burning_component/)
- Fire behaviour changes over time:
  - May 2023: flammable objects now catch fire from incidental sources such as burning debris from explosions ("Even more wildfires!"), and stone- and metal-based lifeforms are no longer flammable. — [Steam/EXOR: Into the Dark available now!, 2023-05-29](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/5151600576603186892)
  - Jun 2024: fire damage can no longer destroy vegetation unless it is a direct melee hit, though vegetation still burns. This stopped the Flame Blade bouncing off grass. The same update changed tornado damage to physical. — [Steam/EXOR: Experimental Update, 2024-06-06](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/5746109972548727030)
  - Nov 2024: flammable gas vents got a smaller fire-spread radius. — [Steam/EXOR: Co-Op Closed Beta Update, 2024-11-06](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/6148070194801561389)
  - Dec 2025: `BurningComponent` gained `damage_type` support, and a `FireUniformAffectorSystem` uses a black burning colour for custom damage types. — [Steam/EXOR: Dedicated Server Experimental Release, 2025-12-11](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/1818752592124181)
- Weather:
  - Rain and thunderstorms raise wind. Tornadoes "shred everything" in their path, including buildings. Wind-driven plants have per-prop breaking points. — [Steam/EXOR: Weather events: Wind, 2020-04-22](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/3112493747263367875)
  - Heart of the Swamp (2024) added Blooming Air, Monsoon, and Fire and Acid Tornadoes. — [Steam/EXOR: Heart of the Swamp DLC is now live!, 2024-06-21](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/5759622039980351598)
  - The modding wiki lists Lua services `AcidRainService`, `EarthquakeService` and `MeteorService`, plus weather damage classes `WeatherGlobalDamage` and `WeatherEntityDamageAccumulator`. Area and timed damage use `AreaDamageComponent` (`global`, `infinite`, `area_timer`) and `TimeDamageComponent`, and terrain hazards use `TerrainDamageInfo` (`interval`, `value`, `stun_value`, `type`). — [Modding Wiki index](https://exorstudios.github.io/riftbreaker-wiki/docs/modding-files/mesh-files/edit-entity-files-to-use-cutom-meshes); [AreaDamageComponent](https://exorstudios.github.io/riftbreaker-wiki/docs/game-reflection/components/area_damage_component/); [TerrainDamageInfo](https://exorstudios.github.io/riftbreaker-wiki/docs/game-reflection/classes/terrain_damage_info/)
- Water (World Expansion III, 2024):
  - Each vertex of a physical element touching the surface creates concentric waves that add and cancel. Each of a six-legged creature's legs makes its own ripple.
  - Explosions and large projectiles carry an invisible collision sphere big enough to touch the water, so the shader makes a wake without direct contact.
  - Water simulation can be switched off for performance.

  — [Steam/EXOR: Improved Liquid Rendering, 2024-04-12](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/6474562312184511965)
- Projectile hits: piercing shots used to skip targets that fell between 33 ms logic ticks. A Nov 2025 rework added a sub-frame sampling or polling system that registers piercing hits independently of tick timing, and added damage dissipation per pierced enemy (Shotgun, High Caliber Rifle). — [Steam/EXOR: Shotgun and High Caliber Rifle - Now Improved!, 2025-11-14](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/1816307528947598)
- In co-op, the server computes where a grenade lands, its damage and the affected entities. Particles, sound, gibs and debris from destructible props are simulated on each client. `DestructionSystem` and `VegetationSystem` (wind and shockwave foliage reactions) were slated to move to client-side simulation. — [Steam/EXOR: Co-op when?, 2022-08-05](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/4598757090453851294)

### Inferences
- Fire spread is an entity-proximity probabilistic contagion (spatial query plus a random roll per tick), not a cellular grid or fluid simulation. Wind only offsets the spread sphere (`spread_offset`). Two expected consequences: dense forests burn as connected clusters, and fire cost scales with the number of burning entities.
- Because debris and gibs are client-side cosmetics in co-op, they are not gameplay-relevant physics. Clients likely do not agree on debris positions, which is acceptable because debris never affects gameplay.
- `ShockWaveDamageComponent` `head`/`tail` plus `visited_ents` suggests damage applied by an expanding ring that hits each entity once. This is inference from field names.

### Gaps
- No documentation on lightning as an environmental mechanic (beyond Omega skills such as "Lightning Cascade") or on acid permanently altering terrain.
- Push or impulse knockback on creatures is not explicitly documented. `PhysicsAddForceRequest` and gravity-hole or tornado skills exist, but their effect on creature bodies, as opposed to debris, is unclear.

## Q4. How are thousands of creatures moved and collided?

### Takeaway
Creatures do not use rigid-body physics for crowd collision.
- A navmesh gives long-range paths. Flow fields, plus separation and cohesion forces and a per-creature "gravity" with a simple soft-body model, handle local packing and avoidance (`NavMeshMovementSystem`).
- Paths refresh several times per second because props get destroyed.
- Off-screen units in inactive 64 x 64 m zones are "packed" out of simulation.
- In co-op the server is authoritative and streams quantised transforms every 200 ms. Clients extrapolate, take height from their local terrain copy, and drive animation from predicted motion.

### Cited Findings
- 2019 AI diary, part 1: the first prototype reused Zombie Driver's creature collision, with three ray traces ahead of each body. It was replaced with separation and cohesion forces so creatures could funnel through passages and spread out again. Tests mixed species of different sizes and speeds, with attack priorities (player, energy, defences, buildings) and destruction of anything in the way. — [Steam/EXOR: The Puppet Master - AI system part 1, 2019-06-13](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/2408777766637328596)
- 2019 AI diary, part 2:
  - The goal was "thousands of enemies attacking at a time" (Starship Troopers).
  - Flow fields push units apart, described as a very quick way to solve collision problems. Groups from different spawns blend without blocking each other and "wiggle" at bottlenecks.
  - StarCraft-like tight packing came from giving each creature its own "gravity" force combined with a very simple soft-body simulation, an idea taken from balls settling in a shaken bucket.
  - Creatures crowd around the target and fill gaps, like a hive mind.

  — [Steam/EXOR: The Puppet Master - AI system part 2, 2019-06-15](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/2408777766644144235)
- `NavMeshMovementComponent` reflected fields: `path_points`, `flow_fields_indexes`, `current_node_index`, `current_speed`, `max_speed`, `angle_turn_speed`, `acceleration`, `velocity`, `force`, `flow_fields_force`, `unit_soft_radius`, `ignore_cost_mask`, `path_update_timer`, `dominance_group`, `update_path_slot`, `can_move`, `is_target_visible`, `should_calculate_path`, `is_only_separation`, `always_in_motion`, `was_blocked`. Related components include `GroundNavigationComponent`, `AirNavigationComponent`, `AirGroundNavigationComponent`, `StaticNavigationComponent`, `NavMeshCostReducerComponent` and `MovementDataComponent` (`max_speed`, `acceleration`, `deacceleration`). — [Modding Wiki: NavMeshMovementComponent](https://exorstudios.github.io/riftbreaker-wiki/docs/game-reflection/components/nav_mesh_movement_component/)
- Patch notes on flow fields:
  - Jul 2021: "added missing flow fields - reduced chance of creatures getting stuck inside walls or other objects". — [Steam/EXOR: Beta Stability and QoL Update, 2021-07-08](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/4032392655114296499)
  - Jul 2023: fixed units disappearing or ignoring the player in "NavMeshMovementSystem flow fields generation". Flow fields no longer cull cells when the distance is too large, which had caused problems with terrain underground. — [Steam/EXOR: Maintenance Update, 2023-07-24](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/5124584051983884303)
- Navigation must refresh paths several times per second because props can be destroyed and change the best route.
  - The world is divided into 64 x 64 m zones. Zones not under fog of war, or within radar coverage, are active and run full navigation.
  - Units in inactive zones are "packed", with no hitbox and no health, and are unpacked when the player approaches.

  — [Steam/EXOR: Optimization in The Riftbreaker: What It Takes and What It Costs, 2026-05-29](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/1833968530890692)
- Co-op creature sync (`NavMeshNetworkTransformSystem`):
  - Game logic ticks every 33 ms whatever the frame rate, and the server reads each creature's transform every tick.
  - Transforms are sent only every 200 ms. Position (X and Z only) is quantised to 16 bits at ~0.1-unit precision over ±1638 units; yaw to 8 bits (~1.4°); speed to 8 bits (divided by 2, up to 51 units/s).
  - Speed is clamped to the max from the creature's `.ent` file, and an idle threshold stops jitter traffic.
  - Clients use dead reckoning with gradual correction forces and shortest-angle turn smoothing.
  - Clients compute height from their local terrain copy, which saves a third of the bandwidth. Animation is driven from client-predicted speed and turn rate.
  - Navigation traffic fell from ~200 KB per update to 7–20 KB; a Canoptrix pack had cost 130 KB.

  — [Steam/EXOR: Behind the Scenes: Creature Navigation in Multiplayer, 2025-08-08](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/1807332909603141) (also at exorstudios.com/blog/navmesh)
- Deterministic lockstep was rejected because too much is simulated to guarantee identical creature paths. EXOR chose client-server instead. — [Steam/EXOR: Co-op when?, 2022-08-05](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/4598757090453851294)
- EXOR's navigation/AI programmer built X-Morph: Defense's dynamic pathfinding and Riftbreaker's swarm behaviour. — [Steam/EXOR: Studio Tour!, 2020-01-29](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/2609208878376881770)
- Creature interaction with the world:
  - Creatures (and the mech) bend grass and trees. — [Small Details We're Proud Of, 2026-05-15](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/1832700592792060)
  - Large cavern creatures excavate tunnels. — [Rock Excavation, 2023-01-27](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/5035622109513423003)
  - Dug rock cells carry `navigation_cost_type`. — [DestructibleVolumeComponent](https://exorstudios.github.io/riftbreaker-wiki/docs/game-reflection/components/destructible_volume_component/)

### Inferences
- This is a hybrid "navmesh plus flow field" design.
  - Path points come from the navmesh (`path_points`, `path_update_timer`, staggered by `update_path_slot`).
  - Flow-field forces (`flow_fields_force`, `flow_fields_indexes`) push units away from obstacles and each other.
  - Units collide with each other through a soft radius (`unit_soft_radius`) with `dominance_group` priority, which looks like a custom soft-body or separation solver rather than PhysX contacts.
  - `is_only_separation` suggests a cheap mode where units close to the target only separate and skip pathing.
- Creature-versus-debris collision is probably absent or one-way: debris is cosmetic and client-side in co-op (Q3), and creatures path through the static and terrain representation.

### Gaps
- The original 2018–2019 "part 1 / part 2" articles describe concepts, not algorithms. Flow-field resolution, how many fields exist (per target or per type), and the navmesh generator are unpublished.
- No public figure for per-creature navigation cost or the maximum number of simultaneously active (unpacked) units.

## Q5. What numbers are public (creatures, entities, projectiles, physics bodies, CPU cost, late-game degradation)?

### Takeaway
EXOR publishes creature, entity and timing numbers but no physics-body or projectile counts.
- The survival final wave was about 6,000 creatures (2020).
- Benchmarks add "a couple of thousands" of extra units on top of the Brutal final wave.
- The world entity limit was raised from 300,000 to 1,000,000 (Dec 2022).
- Logic runs at a fixed 30 Hz (33 ms). When a tick overruns, the game slows down instead of dropping frames, and this is how late-game bases and hordes degrade.

### Cited Findings
- Survival final wave data holds "about 6000 creatures". Wave blocks define direction, type and count, and spawn points are random. — [Steam/EXOR: Preparing missions for The Riftbreaker, 2020-02-14](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/3183419193831394002)
- EXOR's bandwidth worked example uses "a wave of 1000 enemies". — [Steam/EXOR: Creature Navigation in Multiplayer, 2025-08-08](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/1807332909603141)
- Hotfix of 5 Dec 2022 (EXE 635): "World entity limit increased from 300.000 to 1.000.000 entities". — [Steam/EXOR: Hotfix, December 5th, 2022](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/4979322040031768859)
- On an average Survival map, 2,000–4,000 entities are flagged as potentially changed every server tick (33 ms), of which only a handful need syncing. — [Steam/EXOR: Co-Op Status Report, 2023-03-17](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/5125698536857983195)
- Maps and grid:
  - A basic survival map is 1280 x 1280 m, and maps reach 3072 x 3072 m.
  - The logic grid uses 2 x 2 m cells; the whole grid was ~3 MB on a basic map and was split into 64 x 64 m chunks for multiplayer.
  - Hundreds of entities can change in any given second.
  - EXOR notes that the game often shows thousands of units, so syncing skeleton bones is infeasible.

  — [Steam/EXOR: Co-op when?, 2022-08-05](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/4598757090453851294)
- Performance model and benchmarks (May 2024):
  - Logic runs at a constant 30 updates/s with a 33 ms budget for all gameplay systems, independent of rendering; the GPU can render 120 fps while logic struggles.
  - When the CPU cannot keep up, game time slows. At 10 updates/s, one game second takes three real seconds.
  - Benchmarks run at minimum graphics so the GPU is never the bottleneck. "Endgame Idle" is a huge base with thousands of buildings. "Endgame Ultra Wave" sends the Brutal final wave plus a couple of thousand extra units at a large base, with one version per biome.
  - Tools: Tracy, Visual Studio Diagnostic Tools, Sony Razor and Microsoft PIX.
  - Measured hotspots: `PipeSystem` took 180 ms per update, and swamp-map logic ran up to 250 ms instead of 33. Destroying pipes hung the game for 1–7 s, and `ResourceGraph` spiked for several seconds whenever a factory was destroyed.
  - The fix strategy is to remove dependencies between systems so they run in parallel across CPU cores, on smaller data sets.

  — [Steam/EXOR: Optimizations: The Fight for Performance in Multiplayer... and Beyond!, 2024-05-10](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/5768625435399280719)
- Late-game slowdown is deliberate: when economy calculations exceed 33 ms the game slows rather than dropping frames. Remote outposts are simulated from an economy snapshot, without power, and get no attacks while the player is away.
  - EXOR shows a "typical late-game attack wave" only as a video clip and gives no number for it.
  - The camera sits 25 m up, so creature models drop from millions of sculpted polygons to "single thousands".

  — [Steam/EXOR: Optimization in The Riftbreaker, 2026-05-29](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/1833968530890692)
- Network budget: 25 kB/s target, with navigation at 7–20 KB after optimisation. — [Steam/EXOR: Creature Navigation in Multiplayer, 2025-08-08](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/1807332909603141)
- Nightly automated benchmarks (since 2020) include an "endless horde attacking a huge base", with the per-system cost in ms plotted over time. — [Steam/EXOR: Benchmarks and how we use them, 2020-02-12](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/2578810848680491978)
- A single showcase explosion contains 1,042 particle quads, and effects are authored in Particle Universe. — [Steam/EXOR: BOOM! - How explosions are made, 2019-11-20](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/2468465044713080411)
- Debris and part caps are platform-specific, tightened for PS5, Xbox and Steam Deck in Dec 2025 and Mar 2026 (see Q2). — [Steam/EXOR: Dedicated Server Experimental Release, 2025-12-11](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/1818752592124181)

### Inferences
- In late game the CPU logic tick is the binding constraint. The economy and pipe graphs, plus horde navigation and damage, cost more than physics: none of EXOR's published hotspots are physics systems. Debris physics is bounded by explicit part limits.
- The 1M entity cap and the 2–4k changed entities per tick suggest typical worlds hold hundreds of thousands of entities, mostly static props, vegetation and rock cells.

### Gaps
- No published maximum for simultaneous projectiles, PhysX bodies or destructible objects, and no per-frame physics cost.
- No independent CPU-scaling benchmark was found: ComputerBase, PCGH and TechPowerUp searches returned nothing Riftbreaker-specific. Digital Foundry coverage was not found.

## Q6. What did the developers say about designing destruction and physics for an isometric action-RTS?

### Takeaway
EXOR's stated philosophy:
- Use physics for feel and feedback, not simulation fidelity: debris tells players their hits land, and vegetation keeps the world from feeling like a diorama.
- Choose fun over realism wherever cost explodes (remote outposts, packed units, slowing time instead of dropping frames).
- Exploit the fixed 25 m isometric camera for low-poly assets.
- Own the engine so destruction features can be added at will.

There are no conference talks; all statements come from EXOR's weekly dev diaries.

### Cited Findings
- Destruction levels exist mainly to give the player feedback that attacks hurt targets, and that creatures can hurt the player too. — [Steam/EXOR: KABOOM-BOOM, 2019-11-22](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/2468465044720338157)
- EXOR's aim is a world that feels as though real physical forces act on everything. Static plants would make the player feel trapped in a diorama. Getting the springiness equation right was demanding but worthwhile. — [Steam/EXOR: Vegetation system, 2019-07-26](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/3364670677182142184); [Small Details We're Proud Of, 2026-05-15](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/1832700592792060)
- Optimisation is part of design, not an afterthought. Examples: packing inactive units, the fixed 25 m top-down camera that allows low-poly creatures, and choosing to slow time rather than drop frames as "the lesser of two evils". — [Steam/EXOR: Optimization in The Riftbreaker, 2026-05-29](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/1833968530890692)
- Owning the engine made X-Morph: Defense's destruction possible. The engine is excellent for isometric single-player games and weak outside that niche, and multiplayer required rebuilding much of it. — [Steam/EXOR: The Schmetterling Engine: Pros and Cons, 2023-10-20](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/5218041989046778322)
- In co-op, everything that does not directly affect gameplay (explosion particles, sound, gibs, prop debris) should be simulated on clients. The world is highly dynamic, with hundreds of entities changing per second. — [Steam/EXOR: Co-op when?, 2022-08-05](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/4598757090453851294)
- Digging design took cues from voxel games such as Minecraft, with chunk size and dig speed tuned for smoothness. — [GamesHorizon, 2023-11-27](https://gameshorizon.com/news/the-riftbreaker-devs-open-up/); boulder-prefab implementation in [Steam/EXOR: Rock Excavation, 2023-01-27](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/5035622109513423003)
- The swarm design goal was hordes that look like living organisms rather than robots queuing at a bottleneck, achieved with per-creature gravity and soft bodies. — [Steam/EXOR: The Puppet Master part 2, 2019-06-15](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/2408777766644144235)
- Digital Dragons 2020 only gave The Riftbreaker 2nd place in the online Indie Celebration contest; there was no technical talk. — [Steam/EXOR: The Riftbreaker At Digital Dragons, 2020-05-13](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/3110243848761108733)

### Inferences
- The overall design pattern for scale: gameplay-relevant state runs on a fixed 30 Hz logic tick (HP, destruction levels, fire rolls, flow-field navigation). Spectacle runs in cheap, decoupled or client-side layers: vertex-shader bending, shader water waves, capped PhysX debris that dissolves, and particle sequences. Rigid-body physics is deliberately kept out of the crowd and gameplay path.

### Gaps
- I found no GDC Vault, Digital Dragons or 80.lv technical talk on Riftbreaker physics or destruction. The 2019 Reddit "Schmetterling Engine AMA" content was not retrieved.
- Chinese-language coverage was not searched in depth; no Chinese technical source is used here.
- exorstudios.com and wccftech.com could not be fetched (domain checks failed). EXOR blog content was read through the identical Steam copies; the Wccftech PhysX remark rests on a search snippet only.
