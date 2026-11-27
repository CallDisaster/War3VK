# 银河破裂者用分层取舍撑起动态光照与破坏

EXOR Studios 为《银河破裂者》（The Riftbreaker）和自研 Schmetterling 2.0 引擎公开的技术资料不少，但分布很不均匀。渲染演进有一手博客和技术文章可查：PBR、HBAO、16×16 分块延迟着色、视锥体素体积光、DXR 光追阴影和光追 AO。联机同步也有：33 ms 逻辑 tick、200 ms 位置同步、16 位量化、25 kB/s 带宽目标。优化策略同样公开：64×64 m 分区打包，逻辑超预算时放慢游戏时间。线程与作业系统、ECS 数据布局和物理中间件却从未正式公开。PhysX 只能从 `.nxs` 文件和 `physx_*` 字段名推断。光追只上过阴影和 AO，没有光追反射，也没有任何动态 GI。全开时帧率约减半，PS5/XSX 只保留中档光追阴影。2025 年，加速结构的快速重建在新驱动上引发崩溃；到 2026 年 7 月，光追选项已从菜单移除，EXOR 自己也承认与非光追画面差别很小。它能在 RTS 里做到这样的光照、物理交互和规模，靠的不是某项黑科技，而是一组彼此咬合的取舍。约 25 m 高的固定俯视相机压缩了多边形、天空射线、AO 半径和加速结构范围。程序化地图和可破坏世界从一开始就逼着一切动态、不烘焙。玩法状态跑在 30 Hz 权威 tick 上，植被弯曲、水波、碎片这类表现层则便宜、限量，联机时只在客户端模拟。看不见的区域整个被打包出模拟。对我们来说，最值得借鉴的有五样：RTAO 的具体预算参数，"屏外遮挡体必须进加速结构"的教训，每帧重建 BLAS 的 CPU 代价和驱动风险，固定场景的夜间基准，以及把内部编辑器原样交给作者的做法。不适用的是所有依赖拥有引擎和内容的手段，以及物理、破坏、联机这类玩法层系统。

## 公开资料集中在开发博客，引擎内部几乎没有会议级披露

EXOR 是波兰什切青的一家小工作室。2020 年整个《银河破裂者》团队只有 **14 人**，其中至少两人全职做市场 ([Game Developer / GameDiscoverCo](https://www.gamedeveloper.com/business/how-to-get-nearly-250k-steam-wishlists-the-riftbreaker-way))。它的技术披露几乎全部来自四类渠道：自家每周开发博客（多数由 Piotr Bomak 执笔，同步到 Steam 新闻并转载到 Game Developer），COO Paweł Lekki 接受 Wccftech 和 GamingBolt 的采访，一篇与 AMD 合写的 GPUOpen 文章，以及挂在 EXOR GitHub 组织下、由社区维护的模组 wiki。wiki 的 Game Reflection 页面直接列出了引擎组件和类的字段名，是推断引擎内部结构最有价值的材料 ([Riftbreaker Modding Wiki](https://exorstudios.github.io/riftbreaker-wiki/docs/game-reflection/components/physics_object_desc/))。能确认的会议演讲只有一场，是 Intel 赞助的 GDC 2022 XeSS 集成分享 ([GDC Vault](https://www.gdcvault.com/play/1027820/The-Developer-Journey-How-Intel))。关于引擎架构、线程或物理，没有找到任何 GDC 或 Digital Dragons 演讲。结果就是：EXOR 详细讲了"做了什么、花了多少"，却很少讲"引擎内部怎么组织"。

| 领域 | 一手资料较完整的部分 | 未公开、只能推断或来源冲突的部分 |
|---|---|---|
| 渲染与光照 | 引擎谱系（OGRE 渲染器加 EXOR 抽象层）、PBR、HBAO、分块延迟着色、体积光参数、DXR 阴影与 RTAO 的实现和帧率比、VRS 实现 | 每个光追 pass 的毫秒数、环境光和天空光模型、HDR、PS5 图形 API |
| 物理与破坏 | 破坏等级、预切碎片、溶解、植被弹簧、火焰传播、冲击波、水波，以及反射出的全部字段名 | 物理中间件名称和版本（PhysX 为推断）、布娃娃、地形形变 |
| 实时性与规模 | 30 Hz 固定逻辑、超预算放慢时间、64 m 分区打包、热点系统毫秒数、100 万实体上限 | 作业、纤程、任务图设计，线程数，组件内存布局，2.0 重写后的多核扩展 |
| 联机 | 客户端-服务器架构、量化位宽、200 ms 同步、带宽目标、专用服务器瘦身 | 传输层、建筑和弹体如何复制、中途加入 |
| 工具与模组 | World Editor Suite、约 29 个 Lua 服务、`.ent` 文本实体、数据覆盖机制、模组数量 | 材质和特效编辑器、完整文件格式清单、联机下的模组兼容 |
| 平台 | PC 的 DX12 与 DX11 两条路径、各主机的光追差异、主机联机取消的原因 | 是否发售过 PS4/Xbox One（来源冲突）、主机渲染后端 |

有几处结论建立在薄弱证据上，下文会逐一标出。"逻辑和渲染都重度多线程"只见于一个 AmA 页面的搜索摘要。X-Morph 使用 PhysX 只见于一条 Wccftech 采访的搜索摘要。地图瓦片边长有两种官方说法：2020 年说 128 m，2025 年说 256 m ([Game Developer：程序化地图](https://www.gamedeveloper.com/design/systematic-chaos-procedural-map-generation-in-the-riftbreaker); [EXOR：自定义难度](https://www.exorstudios.com/blog/custom-difficulty-settings))。2022 年公布的基础地图 1280 m 和最大地图 3072 m，恰好等于 5×5 和 12×12 块 256 m 瓦片，所以 256 m 更可信（推断）。引擎本身仍在演进：2025 年引擎仓库有 1,291 次提交 ([EXOR：2025 回顾](https://www.exorstudios.com/blog/rb-2025-summary))，2026 年 9 月 EXOR 宣布新项目将伴随 Schmetterling 3.0 的升级 ([EXOR：下一步](https://www.exorstudios.com/blog/rb-what-next))。

## 光照全动态不烘焙，光追只做阴影与 AO，并在 2026 年退出菜单

### 从单光源前向渲染走到 16×16 分块延迟

Schmetterling 起于 2009 年的 Zombie Driver。商业引擎授权要数十万美元，EXOR 只拿 MIT 许可的 OGRE 当渲染器，玩法、工具和平台代码全部自写。之后又写了 EXOR Abstraction Layer，把引擎和具体渲染后端解耦，为后来的跨平台移植铺路 ([EXOR：图形回顾](https://www.exorstudios.com/blog/rb-graphics-story))。2018 年开始的 2.0 把 1.0 的 Phong 经验模型换成 PBR（粗糙度和金属度，能量守恒），同时加入昼夜循环，并用 HBAO 取代 SSAO（同上）。PC 版走 DX12，光追用 DXR。另有一条 DX11 路径，可以在 `initial_config_win.cfg` 里切换 ([ProtonDB](https://protondb.com/users/1549380906))。2020 年 EXOR 解释过为什么选 DX12 而不选 Vulkan：Vulkan 不在 Xbox 和 PlayStation 上，而当时 PC 上的 Vulkan 光追只有 NVIDIA 支持 ([Game Developer：RT 阴影](https://gamedeveloper.com/design/raytraced-shadows-implementation-in-the-riftbreaker))。没有任何证据表明它有 Vulkan 后端或原生 Linux 版。

多光源能力是一代一代补上的。Zombie Driver 是只支持一盏动态光的前向渲染。X-Morph 和发售时的《银河破裂者》改用标准延迟着色，但它在大量动态光下伸缩性差，透明物体也进不了 G-buffer ([Wccftech：分块延迟](https://wccftech.com/the-riftbreaker-to-get-free-performance-boost-thanks-to-tiled-deferred-shading/amp/))。2023 年初改为分块延迟着色：屏幕切成 **16×16 像素块**，按每块的最小和最大深度建子视锥，由一个剔除 pass 为每块写光源索引表，所有光源只读一次 G-buffer。透明物体仍逐个绘制，但只用所在块的光源。收益在 **202 盏光时接近 100%**；在偏 CPU 的基准中，RTX 3080 上提升 17%，RX 6800 XT 上提升 11.6%（同上）。EXOR 说这让游戏在不开光追时也能用更高分辨率的阴影贴图和多盏投影光，代价是少许精度 ([EXOR：图形回顾](https://www.exorstudios.com/blog/rb-graphics-story))。非光追阴影是 PCSS 软阴影 ([Game Developer：RTAO](https://www.gamedeveloper.com/design/implementing-raytraced-ambient-occlusion-in-the-riftbreaker))。由此推断，武器火光、爆炸、建筑和发光植物这几百盏光基本都是不投影的点光，真正投影的只有个位数。EXOR 没有公布光源上限。

### 体积光补上氛围，动态 GI 始终缺席

2023 年随 Into the Dark 扩展加入的体积光基于视锥体素。3D 纹理每帧重建，格子数是渲染分辨率除以 8（1440p 时为 320×240），**64 个深度切片覆盖约 300 m**。每帧在格内抖动采样点再做时间平均来消除条带，代价是轻微拖影。散射按透射率由前向后累积 ([Game Developer：体积光](https://www.gamedeveloper.com/programming/volumetric-lighting-explained-))。整个系统完全动态，天气和雾可在运行时变化，也可以按区域调整 ([EXOR：图形回顾](https://www.exorstudios.com/blog/rb-graphics-story))。实验分支上线体积光时，主角机甲身上的灯也为新的体积模型重新调过 ([player.one](https://player.one/riftbreaker-players-can-now-test-new-volumetric-lighting-system-latest-experimental-update-155986))。

GI 的答案很干脆：**没有动态 GI**。游戏不用光照贴图，阴影每帧更新，官方举的例子是彗星飞过时投下的移动阴影 ([Gamespress 新闻稿](https://www.gamespress.com/The-Riftbreaker-adds-support-for-DirectX-12-Ultimate-with-an-impressiv))。间接光的观感靠 HBAO，以及 2020 到 2026 年间 PC 上可选的 RTAO。EXOR 自己把 RTAO 称作 GI 的近似（同上）。环境光和天空光用的是 SH 探针、半球光还是 IBL，没有任何公开描述。反射用 2022 年底接入的 AMD FidelityFX SSSR，从此金属、液体和湿表面能反射实时场景，而不只是天空盒。2024 年的液体渲染带来了真正的透明（比如建筑窗户），还有涟漪和尾迹 ([EXOR：图形回顾](https://www.exorstudios.com/blog/rb-graphics-story))。游戏没有光追反射。

### DXR 阴影与 RTAO 的做法和账单

光追在 2020 年 11 月以 DirectX 12 Ultimate 的名义、与 AMD 合作推出。DXR 阴影面向所有支持 DXR 的显卡，RTAO 起初只在 Radeon 6000 系列开放，同批还上了 FidelityFX VRS、CAS 和带 CPU、GPU 两项测试的内置基准 ([Gamespress 新闻稿](https://www.gamespress.com/The-Riftbreaker-adds-support-for-DirectX-12-Ultimate-with-an-impressiv))。AMD 提供了 GPUOpen 光追阴影库（射线投射加降噪器），开发机是预发布的 RX 6800 XT ([Game Developer：RT 阴影](https://gamedeveloper.com/design/raytraced-shadows-implementation-in-the-riftbreaker))。实现是 2020 年典型的混合式。先从深度缓冲重建世界坐标再朝光源发射线；经法线贴图扰动后背对光源的像素直接丢弃。用的是 DXR 管线（shader table、AnyHit 和 Miss shader），不是 DXR 1.1 的内联 RayQuery。alpha 测试放在 AnyHit 里：用索引缓冲、顶点缓冲和重心坐标取 UV，alpha 低于阈值就让射线继续（同上）。

加速结构是最贵的部分。TLAS 只接受预先构建好的 BLAS，所以**场景里每个动态物体（蒙皮生物、动态植被）每帧都单独重建成一个全新的静态模型**。**屏外实体也要算进去**，因为它们的阴影会落进画面。在约 6,000 只生物攻打基地的基准里，经过大量并行化，渲染侧 CPU 时间从 **60 ms 降到 17 ms**（同上）。RTAO 在 2021 年 2 月取代了 HBAO，因为屏幕空间 AO 的作用半径对付不了密林。射线发散是 RTAO 最大的问题。把追踪分辨率降到 50%，射线数变为四分之一，画面差别几乎看不出。朝上的射线多半打不中东西，Miss shader 立即结束它们。AMD 还专门做了一个降噪器，利用"每帧 1 条射线、结果只有命中或未命中"这一特点 ([Game Developer：RTAO](https://www.gamedeveloper.com/design/implementing-raytraced-ambient-occlusion-in-the-riftbreaker))。Lekki 补充了俯视视角的捷径：99% 的情况下天空是空的，没必要朝天上打射线；光追阴影也让他们省掉了级联阴影贴图 ([Wccftech 2021-01](https://wccftech.com/the-riftbreaker-interview-talking-about-ray-tracing-next-gen-and-more/amp/))。

| 项目 | EXOR 公开的数值 | 来源 |
|---|---|---|
| 投影光数量 | 同时最多约 4 盏而不明显掉帧 | [Game Developer：RT 阴影](https://gamedeveloper.com/design/raytraced-shadows-implementation-in-the-riftbreaker) |
| 降噪与采样 | FidelityFX 时间降噪，按黄金比例动画化的白噪声采样 | 同上 |
| alpha 测试命中 | 每条射线比不透明命中贵约 20%；对策是限制透明面积，必要时加面让材质不透明 | 同上 |
| 全开光追 | 帧率可能减半 | 同上 |
| RTAO 射线 | 每像素每帧 1 条，长度固定 4 m，可降到 50% 分辨率 | [Game Developer：RTAO](https://www.gamedeveloper.com/design/implementing-raytraced-ambient-occlusion-in-the-riftbreaker) |
| RTAO 加速结构范围 | 复用阴影 TLAS，需覆盖视锥外加 4 m 边距 | 同上 |
| 帧率代价 | 光栅基线 349/209/194/157 FPS；单开阴影或 AO 各降约 30–40%，两项同开再降 10–25%；AO 半径 0.5 m 时 183 FPS，4 m 时 175 FPS（未注明 GPU 和分辨率） | 同上 |
| AMD 实验室（RX 6800 XT） | 纯光栅 202.13 FPS，阴影加 AO 94.55 FPS，折算每帧约多 5.6 ms | [GPUOpen：VRS](https://gpuopen.com/learn/integrating-vrs-in-the-riftbreaker/) |
| 主机 | PS5 和 XSX 必须开光追达到 4K60（靠 FSR），只留中档 RT 阴影；RTAO 多花几毫秒、会决定能否守住 60 FPS，被砍；Series S 不开光追 | [Wccftech 2021-10](https://wccftech.com/https-wccftech-com-the-riftbreaker-interview-talking-about-ray-tracing-next-gen-and-more/) |

### 驱动崩溃让光追退场，光栅路径接住了画面

Intel 知识库记录了两个问题：Arc 显卡在 1440p 及以上开光追会崩溃，光追阴影会闪烁 ([Intel 支持文章](https://www.intel.com/content/www/us/en/support/articles/000093734.html))。2025 年 3 月，EXOR 把 RTX 显卡上的崩溃追查到加速结构：在新版驱动上使用 fast rebuild（快速重建）时会崩溃。关掉这项优化能明显降低风险，但 EXOR 也不确定是否根治 ([EXOR：稳定性更新](https://exorstudios.com/blog/stability-update-20-03-2025))。到 2026 年 7 月，EXOR 说驱动更新导致部分系统崩溃、修复始终没来，光追选项已从设置菜单移除。玩家只能把 `d3d12_raytracing_support` 改回 1 来手动开启，而这条路径长期未经测试，联机时尤其可能不稳。同期录制的对比视频里，光追阴影与非光追阴影差别很小 ([EXOR：图形回顾](https://www.exorstudios.com/blog/rb-graphics-story))。推断：差别缩小主要是因为 2023 年以后光栅路径进步了，分块延迟带来了多盏投影光和更高的阴影分辨率，光追的相对优势被吃掉。fast rebuild 很可能对应每帧重建动画物体 BLAS 时用的快速构建标志，但 EXOR 没说是哪个 D3D12 标志。

画面增强技术也经历过一轮来去。FidelityFX VRS 用的是 Tier 2：按上一帧每块的亮度方差选 1×1 到 2×2 的着色率，还可以用速度缓冲强制快速运动区域降级。在 RX 6800 XT 上，纯光栅最多提升 11%，光追阴影加 AO 最多提升 5%。用在 bloom 上会出方块瑕疵 ([GPUOpen：VRS](https://gpuopen.com/learn/integrating-vrs-in-the-riftbreaker/))。但 2022 年 10 月接入 Intel XeSS 时，VRS 和 CAS 因为有了 FSR 2 和 XeSS 而被视为多余，一并移除 ([Wccftech：XeSS](https://wccftech.com/intel-xess-support-now-available-in-the-riftbreaker/))。超分路线是 FSR 1、FSR 2.1、XeSS。官方明确不做 DLSS，理由是偏好所有玩家都能用的技术 ([Wccftech 2021-10](https://wccftech.com/https-wccftech-com-the-riftbreaker-interview-talking-about-ray-tracing-next-gen-and-more/))。HDR 输出没有找到资料。

## 破坏靠预切碎片和自研弹簧，PhysX 只是推断出的碎片后端

在能找到的资料里，EXOR 从未点名物理中间件，但证据强烈指向 NVIDIA PhysX。碰撞网格是 `.nxs` 文件，这是 NovodeX/PhysX 烘焙网格格式的扩展名。反射字段里直接出现 `physxMesh_id`、`physx_group_id` 和 `physx_material_id`。刚体参数与 PhysX API 一一对应：contact/rest offset、sleep threshold、最小位置和速度迭代次数、dominance、阻尼 ([Modding Wiki：PhysicsObjectDesc](https://exorstudios.github.io/riftbreaker-wiki/docs/game-reflection/components/physics_object_desc/); [CachedDestroyPattern](https://exorstudios.github.io/riftbreaker-wiki/docs/game-reflection/classes/cached_destroy_pattern/))。官方导出教程还要求把凹模型拆成多个凸包作为碰撞体 ([EXOR：Mesh Exporter 教程](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/4589754330728607548))。一条 Wccftech 采访的搜索摘要说 X-Morph 的破坏由 PhysX 驱动，但原文没能核实 ([Wccftech](https://wccftech.com/the-riftbreaker-interview-talking-about-ray-tracing-next-gen-and-more))。因此"用 PhysX"应当视为高可信的推断，而不是事实，版本（3.x、4.x 还是 5.x）不详。刚体分静态、动态、运动学三类，地形用高度场形状，有碰撞、触发器、关节断裂和休眠唤醒事件。没有找到布娃娃或布料的证据 ([Modding Wiki](https://exorstudios.github.io/riftbreaker-wiki/docs/modding-files/mesh-files/edit-entity-files-to-use-cutom-meshes))。

更关键的是，**刚体求解器只管一小块**。破坏是预先制作的，不是程序化断裂。HP 高的实体有"破坏等级"，例如总部在 100%、75% 和 10% 时外观各不相同。跨过阈值时，引擎换上带裂痕的材质，在手工放置的挂点上播粒子，并生成与母体同贴图的预切部件。部件各有重量、尺寸、浮力和摩擦，被一个从中心向外、方向和力度随机的力推开 ([EXOR：爆炸序列](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/2468465044720338157))。树木只有完整和摧毁两态，预先切成连同树叶在内的许多碎块，飞散方向部分跟随攻击方向，最后留下树桩 ([EXOR：树木破碎](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/2412159905923003131))。碎片和尸块靠着色器溶解消失：噪声纹理加一个随时间移动的阈值。因为数量太多，溶解边缘不加自发光 ([EXOR：溶解](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/2412160539850683404))。

持久性落在玩法层，而不在物理层。建筑被毁后留下无限期存在的残骸，可以原价修复或拆除。残骸模型用 Houdini 生成：一个底部不规则的大立方体沿建筑网格向下滑，删掉经过的面，再封上焦黑的金属截面，原本数周的建模缩到数天 ([EXOR：程序化残骸](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/6539831519489352826))。Crystal Caverns 的可挖岩石是一个由密集堆叠的巨石实体组成的"体积"，只实例化外壳，挖开的格子会改变寻路代价 ([EXOR：岩石挖掘](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/5035622109513423003); [DestructibleVolumeComponent](https://exorstudios.github.io/riftbreaker-wiki/docs/game-reflection/components/destructible_volume_component/))。晶体墙 60 秒后再生 ([EXOR：Into the Dark](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/5151600576603186892))。碎片数量受按平台设定的上限约束：2025 年 12 月和 2026 年 3 月为 PS5、Xbox 和 Steam Deck 收紧了上限，同时修复了极端情况下的崩溃 ([EXOR：专用服务器实验版](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/1818752592124181); [EXOR：World Expansion IV](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/1826362059921906))。没有找到地形高度场形变或弹坑的证据。

环境交互是跑在 30 Hz 逻辑 tick 上的组件系统，不是元胞网格。植被用自研弹簧模型。每次逻辑更新时，对作用在植物上的所有力取加权平均，这些力来自全局风、局部风（如龙卷风）、即时冲击波、向外扩张的"物理冲击波"环，以及任何带 `BendingComponent` 的实体。植物在静止、弯曲、恢复三态之间切换，弯曲本身在顶点着色器里用参数化平方函数实现 ([EXOR：植被系统](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/3364670677182142184); [Game Developer：植被系统](https://www.gamedeveloper.com/design/creating-a-vegetation-system-that-reacts-to-the-environment-2))。接近角或速度过大、强风，都可能超过最大弯曲力而把树折断 ([EXOR：引以为傲的小细节](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/1832700592792060))。火焰是概率传染。每次逻辑更新时，收集明火范围内带 `FlammableComponent` 的实体，逐个掷骰。着火的实体获得 `BurningComponent`，成为新的火源，传播半径随尺寸缩放，并被风偏移 ([EXOR：植被系统](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/3364670677182142184); [FlammableComponent](https://exorstudios.github.io/riftbreaker-wiki/docs/game-reflection/components/flammable_component/))。水面上，每个接触水面的物理元素逐顶点产生同心波。爆炸和大型弹体身上挂着一个看不见的碰撞球去触碰水面。水模拟可以关闭 ([EXOR：液体渲染](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/6474562312184511965))。

数千只生物的拥挤同样不走刚体。导航网格负责远程路径，流场加分离和聚合力负责局部避让。每只生物还被赋予一个"重力"，再配一个极简软体模拟，让它们像摇晃的桶里的球一样挤紧 ([EXOR：AI 第 2 部分](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/2408777766644144235); [NavMeshMovementComponent](https://exorstudios.github.io/riftbreaker-wiki/docs/game-reflection/components/nav_mesh_movement_component/))。EXOR 自己的设计说法是：物理是为了反馈和手感，让玩家知道攻击打中了，让世界不像一个静止的沙盘，而不是为了仿真精度 ([EXOR：爆炸序列](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/2468465044720338157); [EXOR：植被系统](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/3364670677182142184))。

## 30 Hz 逻辑、64 米分区打包、宁慢不掉帧撑起实体规模

多线程是公开资料最薄的一环。Lekki 2021 年说 Schmetterling 2.0 高度并行化，最低按 4 核设计 ([Wccftech 2021-01](https://wccftech.com/the-riftbreaker-interview-talking-about-ray-tracing-next-gen-and-more/amp/))。2019 年他说过 EXOR 的游戏通常受 CPU 和内存双重限制 ([GamingBolt](https://gamingbolt.com/the-riftbreaker-interview-an-amalgamation-of-multiple-genres))。"逻辑和渲染都重度多线程"这句话只出现在一个 AmA 页面的搜索摘要里，日期和出处都无法核实 ([Riftbreaker Wiki AmA](https://riftbreaker.fandom.com/wiki/AmA))。作业系统、纤程、任务图、工作线程数、DX12 多线程命令录制，**全部没有公开**。独立测试只给出轮廓。DSOGaming 用内置 CPU 基准得出结论：至少需要现代四核，八核开超线程略有损失 ([DSOGaming](https://www.dsogaming.com/pc-performance-analyses/the-riftbreaker-pc-performance-analysis/))。PCGH 的摘要称，八核关掉 SMT 后帧时间约好 20% ([PCGH](https://www.pcgameshardware.de/Ryzen-9-5950X-CPU-276916/Specials/Wie-viele-Kerne-Review-Test-Benchmark-1392535/))。两者都是 2021 年前后的旧版本，也都只看到了摘要。推断：发售版在约 8 个物理核以上就不再有效扩展，瓶颈更像串行关键路径或缓存和内存，而不是工作线程不够。2.0 更新号称重做了整个引擎，所有 CPU 上的单人模式都更快，但没给任何数字；四人联机时，主机建议用 8 线程 CPU ([EXOR：合作开放测试](https://www.exorstudios.com/blog/co-op-open-beta))。

实体模型可以从模组资料拼出轮廓。实体是人类可读的 `.ent` 文本，由 `*Desc` 组件块组成。运行时有 `*Component` 类、`*System` 类（如 `DamageSystem`、`NavMeshNetworkTransformSystem`）和 `EntityManagerV1`。玩法逻辑用 Lua 写在约 29 个服务之上 ([Modding Wiki：装备槽](https://exorstudios.github.io/riftbreaker-wiki/docs/modding-files/entity-files/using-equipment-component-slots); [EXOR：多人导航](https://www.exorstudios.com/blog/navmesh))。EXOR 自己称之为一个简单的实体组件系统，使用人类可读文件、不做资产烘焙。他们也直言引擎为单人俯视游戏调校，不适合别的类型 ([EXOR：引擎优缺点](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/5218041989046778322))。数据布局（archetype 块、SoA 还是 AoS）没有公开。Lua 是实打实的 CPU 成本：2022 年 9 月的优化更新专门优化了 LuaSystem，还给无人机多的基地加了目标查找节流 ([player.one：优化更新](https://player.one/riftbreaker-now-runs-lot-smoother-thanks-latest-update-150553))。

规模数字有一手来源。生存模式最后一波约有 **6,000 只生物** ([EXOR：任务制作](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/3183419193831394002))。性能基准在 Brutal 难度最后一波之上再加几千个单位 ([EXOR：性能之战](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/5768625435399280719))。世界实体上限在 2022 年 12 月从 **30 万提到 100 万** ([EXOR：热修复](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/4979322040031768859))。普通生存地图上，每个 33 ms tick 有 **2,000–4,000** 个实体被标记为可能有变化，其中真正需要同步的只有少数 ([EXOR：联机进度](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/5125698536857983195))。基础地图 1280×1280 m，最大 3072×3072 m，逻辑网格格子为 2×2 m ([EXOR：联机何时来](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/4598757090453851294))。

真正撑起这个规模的，是时间模型和对模拟范围的裁剪。玩法逻辑固定每秒更新 30 次，每次有 **33 ms 预算**，与渲染无关。CPU 跟不上时，**游戏时间变慢**而不是掉帧：每秒只能更新 10 次时，一秒游戏时间要花三秒真实时间 ([EXOR：性能之战](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/5768625435399280719))。EXOR 称这是两害相权取其轻 ([EXOR：优化](https://www.exorstudios.com/blog/rb-optimization))。地图被划成 **64×64 m 的分区**，只有不在战争迷雾下或处于雷达覆盖内的分区才激活、跑完整导航。非激活分区里的生物被"打包"：没有碰撞盒，也没有血量，玩家接近时才解包。玩家离开的远程前哨按经济快照简化模拟，不模拟电力，也不受攻击（同上）。EXOR 公布的热点里没有一个是物理：`PipeSystem` 一次更新要 180 ms，沼泽地图的逻辑最高要 250 ms；摧毁管道会让游戏卡住 1–7 秒，工厂被毁时 `ResourceGraph` 的尖峰会持续好几秒。对策是拆掉系统之间的依赖，让各系统在更小的数据集上跨核并行 ([EXOR：性能之战](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/5768625435399280719))。

内存也被当作一等瓶颈。2022 年的一次更新省下约 500 MB，并把音效改为流式加载；随后又换了新的内存分配器，同时提升了后期大基地的 CPU 性能 ([player.one：优化更新](https://player.one/riftbreaker-now-runs-lot-smoother-thanks-latest-update-150553); [player.one：实验更新](https://player.one/riftbreaker-latest-experimental-update-brings-ton-technical-changes-and-151750))。约 25 m 的固定相机高度，让百万面级的雕刻模型可以降到几千面的游戏模型 ([EXOR：优化](https://www.exorstudios.com/blog/rb-optimization))。工程纪律上，EXOR 从 2020 年起每晚跑自动基准，按系统画出毫秒数随时间的曲线 ([EXOR：基准](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/2578810848680491978))，分析工具是 Tracy、Visual Studio 诊断工具、Sony Razor 和 PIX ([EXOR：性能之战](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/5768625435399280719))。内置 CPU 基准可复现、压力大，被 PCGH、DSOGaming、eTeknix 等硬件媒体拿来做 CPU 测试 ([DSOGaming](https://www.dsogaming.com/pc-performance-analyses/the-riftbreaker-pc-performance-analysis/); [eTeknix](https://eteknix.com/intel-core-ultra-9-285k-cpu-review/16))。

## 联机补了四年课，模组开放到数据与 Lua 层，平台以 PC 为中心

四人在线合作在 2025 年 8 月 25 日随免费的 2.0 更新上线，开发了将近四年 ([EXOR：2.0 上线](https://www.exorstudios.com/blog/co-op-update-launch); [EXOR：主机 2.0 信息](https://www.exorstudios.com/blog/20-console-update))。EXOR 放弃了确定性锁步，理由是模拟内容太多，无法保证各端的生物路径一致，于是改用由主机或无头专用服务器做权威的客户端-服务器架构 ([EXOR：联机何时来](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/4598757090453851294))。

生物同步是公开得最详细的部分。服务器每 33 ms 采样一次，但每 **200 ms** 才发送一次。位置只发 X 和 Z，乘 10 后存进 16 位整数，精度约 0.1 单位、范围 ±1638 单位；朝向用 8 位，约 1.4° 一档；速度减半后存进 8 位，上限 51 单位/秒；速度低于阈值视为静止，不发送。客户端做航位推算，误差分多帧渐进修正，动画按预测的运动驱动。高度用本地地形计算，省下约三分之一的带宽。导航流量从每次更新 200 KB 以上降到 7–20 KB，总带宽目标是 25 kB/s ([EXOR：多人导航](https://www.exorstudios.com/blog/navmesh))。不影响玩法的东西，比如爆炸粒子、声音、尸块和道具碎片，全部在客户端本地模拟；`DestructionSystem` 和 `VegetationSystem` 也计划移到客户端。为了做延迟补偿，`PhysicsSystem` 需要保存实体位置的历史以便"回到过去"，因此被重构简化 ([EXOR：联机何时来](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/4598757090453851294))。2024 年 12 月，2D 碰撞被关掉，多数弹体改用直径 1 m 的隐形碰撞体作为补偿 ([EXOR：封闭测试更新](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/1785321795770922))。无头专用服务器用资产元数据缓存代替完整资产，体积从 **11 GB 降到 600 MB** ([EXOR：专用服务器](https://www.exorstudios.com/blog/rb-dedicated-server))。主机版则在 2025 年 9 月放弃了联机，因为一台主机同时当主机和玩家时内存消耗过高 ([EXOR：主机 2.0 信息](https://www.exorstudios.com/blog/20-console-update))。EXOR 的事后总结是：单人时代走的捷径，只是把要付的账推迟了 ([EXOR：2025 年教训](https://www.exorstudios.com/blog/rb-2025-lessons))。

模组开放到数据和脚本层，不开放 C++。2022 年，EXOR 把内部编辑器作为免费的 World Editor Suite 发布，包括关卡、基于图的任务、模型、Workspace 和 Riftbreaker 编辑器，同时接入 Steam 创意工坊、mod.io 和游戏内模组浏览器。到 2026 年 10 月，创意工坊上有 1,125 个模组，mod.io 上有 505 个 ([EXOR：五周年](https://www.exorstudios.com/blog/rb-5-years))。模组用镜像原始目录结构的 `data/` 文件夹，或 `packs/` 里的 zip 包覆盖原始数据 ([Fandom Wiki：Modding](https://riftbreaker.fandom.com/wiki/Modding))。GitHub 上有工具、Lua 辅助库和 wiki 三个公开仓库 ([GitHub](https://github.com/exorstudios))。工具独立也被当作原则：2025 年 EXOR 从 3ds Max 迁到 Blender，并总结出一条教训，项目的任何部分都不应完全依赖外部软件 ([EXOR：软件独立](https://www.exorstudios.com/blog/the-importance-of-software-independence))。

平台以 PC 为中心。游戏于 2021 年 10 月 14 日在 PC、PS5 和 Xbox Series X|S 上发售。是否同期发售了 PS4 和 Xbox One，发售新闻稿与 Gematsu、Wikipedia 的说法互相矛盾 ([发售新闻稿](https://thegg.net/press-releases/the-sci-fi-hack-and-slash-survival-game-the-riftbreaker-is-now-available-for-pc-playstation-and-xbox/); [Gematsu](https://www.gematsu.com/2021/04/the-riftbreaker-launches-this-fall-for-ps5-xbox-series-and-pc-later-for-ps4-and-xbox-one))。2021 年 Lekki 说 Series X 版拿来就能跑，Series S 的主要约束是内存；Switch 版几乎等于重做，因为引擎按至少 4 核调校 ([Wccftech 2021-01](https://wccftech.com/the-riftbreaker-interview-talking-about-ray-tracing-next-gen-and-more/amp/))。游戏没有原生 Linux 版，Linux 和 Steam Deck 玩家通过 Proton 运行；Steam Deck 评级为"可玩"，并有专用的画质预设 ([SteamDeckHQ](https://steamdeckhq.com/news/the-riftbreaker-steam-deck-default-settings/))。

## 固定俯视相机和"玩法层与表现层分离"解释了它为什么做得到

把上面这些拼起来，能看出五个彼此咬合的原因，而不是某一项技术突破。

第一，**相机是最大的预算杠杆**。约 25 m 高的固定俯视相机让模型面数降到几千 ([EXOR：优化](https://www.exorstudios.com/blog/rb-optimization))。天空射线几乎可以全部省掉，AO 只需要 4 m 长的射线，加速结构只需覆盖视锥外加一小圈边距 ([Wccftech 2021-01](https://wccftech.com/the-riftbreaker-interview-talking-about-ray-tracing-next-gen-and-more/amp/); [Game Developer：RTAO](https://www.gamedeveloper.com/design/implementing-raytraced-ambient-occlusion-in-the-riftbreaker))。体积光用 64 个切片覆盖约 300 m 就够了 ([Game Developer：体积光](https://www.gamedeveloper.com/programming/volumetric-lighting-explained-))。换成第一人称或开放世界游戏，这些都不成立。

第二，**"不烘焙"是被逼出来的，后来做成了优势**。地图每局用 Wang 瓦片求解程序化拼接 ([Game Developer：程序化地图](https://www.gamedeveloper.com/design/systematic-chaos-procedural-map-generation-in-the-riftbreaker))，几乎一切都能被摧毁、点燃或再生长，光照贴图从一开始就不可能。于是 EXOR 只投资全动态、能随昼夜和天气变化的技术，把间接光的预算押在 AO 上，而不是 GI。推断：在俯视相机下，短程遮蔽是最显眼的间接光线索。

第三，**玩法层与表现层严格分开**。HP、破坏等级、火焰掷骰和流场导航跑在 30 Hz 权威 tick 上。植被弯曲在顶点着色器里，水波在着色器里，碎片是限量、会溶解、联机时只在本地模拟的 PhysX 刚体，生物拥挤靠软体分离而不是刚体接触。昂贵的刚体模拟因此从不在规模的关键路径上，EXOR 公布的热点全是经济和管道图。

第四，**主动裁剪模拟范围，并接受看得见的妥协**。64 m 分区打包、远程前哨快照、目标查找节流、按平台设定的碎片上限，以及超预算时放慢游戏时间，这些都是设计决定，而不是底层工程奇迹。

第五，**拥有引擎、团队小、数据驱动**。EXOR 认为 X-Morph 那样的破坏在当时用别的引擎难以实现；引擎是自己的，才能随时加入新的物理模型 ([EXOR：引擎优缺点](https://steamstore-a.akamaihd.net/news/externalpost/steam_community_announcements/5218041989046778322))。文本实体和 Lua 让迭代很快。自己做不了的高端技术靠厂商合作补上，比如 AMD 的光追阴影库和降噪器、与 Intel 合作的 XeSS。

反过来看也要公平。其一，这是一款以单个英雄机甲为核心、单人优先的动作塔防混合游戏，不是传统 RTS。EXOR 明说引擎只适合单人俯视游戏，补联机几乎重做了引擎。没有传统 RTS 的多人锁步负担，是它敢于堆模拟的前提之一。其二，光照的观感主要来自多年打磨的光栅栈：PBR、分块延迟下的大量动态光、PCSS、HBAO、体积光、SSSR，而不是光追。光追是合作伙伴推动的特性，五年后 EXOR 自己判定它不值得承担崩溃风险。其三，"实时性"有一部分是重新定义出来的：游戏时间可以变慢，看不见的单位干脆不存在。在对帧率和公平性要求严格的竞技 RTS 里，这未必可以接受。

## 对照 WarVK 与 Audastra：能借的是预算和流程，借不了的是对引擎和内容的控制

根本差别在于控制权。EXOR 控制引擎、内容、相机和模拟。WarVK 位于一个 2002 年固定管线游戏的 D3D9 命令流后面，通过 x86 代理 DLL 把命令转给基于 DXVK 的 x64 渲染宿主，只能改变画出来的东西。Audastra 才是我们拥有一切的地方。所以能借鉴什么，也要按这条线来分。

### Tier 1 可以直接拿 RTAO 参数起步，但屏外遮挡体的缺口没法照搬

EXOR 的 RTAO 是我们 Tier 1 最接近的公开先例：同样是俯视视角，同样以光栅为主，再加可选的光追阴影和 AO。它给出的配置可以直接用作 Tier 1 AO 的第一版参数：每像素每帧 1 条射线、4 m 长、半分辨率追踪、朝上的射线提前结束、专为二值可见性设计的时间降噪。按它的帧率比换算，单开 RTAO 在 349 FPS 的场景里每帧约多 1.2–1.9 ms，在 157 FPS 的场景里约多 2.7–4.2 ms（GPU 和分辨率未公布）。RX 6800 XT 上阴影和 AO 合计约多 5.6 ms，已超出我们 4 ms GPU p95 的预算。推断：魔兽 III 的几何量远低于 2020 年的游戏，所以在 1080p 下单做 AO 落进预算是现实的；阴影和 AO 同开，就需要更狠的降采样，或者只保留一项。

但 EXOR 解决屏外遮挡体的办法依赖拥有引擎，我们照搬不了：他们把屏外实体也放进 TLAS，AO 用视锥外扩 4 m 的范围，而魔兽 III 只提交屏幕内的几何。EXOR 的数字恰好说明，这个缺口的代价因效果而异。AO 的作用半径只有 4 m 量级，缺口只是屏幕边缘的一条窄带，可以用边缘淡出掩盖。太阳光追阴影在太阳角度低时需要很长的射线，屏外投影体一缺失，阴影就会在画面边缘直接消失。EXOR 能用光追阴影替代级联阴影贴图，前提正是屏外投影体在 TLAS 里，这个前提我们没有。因此建议 Tier 1 先做 AO、后做阴影，并把"光追阴影只对屏内投影体负责"写进验收标准。要从根上解决，就需要一个屏外几何的来源。WarVK 现在确实不从地图文件读取任何东西，但这只是现状，不是规定：项目负责人已在 2026-11-23 同意，用 Audastra 的地图解析结果作为覆盖统计的参照，并让 rt/ 模块保留接入 Audastra 作为第三个几何来源的能力。所以屏外遮挡体的长期解法，就是把地图里的静态几何交给 rt/，与游戏命令流里的动态几何对上。剩下的难点是运行时状态（被砍的树、开关的门、脚本创建的单位），地图文件里没有这些。

### 每帧重建 BLAS 的账单和驱动崩溃是写给我们的警告

我们有一个已知问题：每次绘制都用每帧重写的动态缓冲，单靠命令流无法缓存任何静态物体。EXOR 遇到的是它的放大版。他们明明知道哪些物体是静态的，仍然要为每个动态物体每帧重建 BLAS；6,000 只生物时，即使大量并行化，渲染侧 CPU 也要 17 ms。我们则得把所有几何都当作动态。我们的 CPU 预算只有 1 ms p95，即使场景里的单位少得多，也不能照抄"每个物体一个 BLAS、每帧重建"的结构。应当把构建合并成尽量少的大批次，在拓扑不变时优先 refit 而不是 rebuild（这是推断，需要实测），并把 BLAS 数量和构建字节数做成 gate 指标。

更重要的是 2025 年那次崩溃：fast rebuild 优化在新驱动上导致崩溃，EXOR 关掉它也不确定是否根治，最后整套光追退出了菜单。这对 Tier 1 意味着三件事。第一，加速结构的构建标志要当作风险项，在 NVIDIA、AMD 和 Intel 三家显卡上单独测试。第二，Tier 1 必须默认关闭，能一键回到现有的阴影路径，关闭时零开销。第三，要为"驱动一变、光追就得下架"的那一天做准备：地图作者调出的画面，必须在没有光追时也成立。

植被和细几何也有可参照的数字。EXOR 测得 alpha 测试命中每条射线贵约 20%，他们的对策全在内容侧：限制透明面积，加面让材质变不透明。我们改不了魔兽 III 的资产，只能在树多的参考地图上全额承担这笔成本，并评估一个只用于 AO 的近似：把带 alpha 的树叶当作不透明。时间稳定性方面，EXOR 的组合是黄金比例动画化的白噪声采样加专用时间降噪，体积光上则接受了轻微拖影。2026 年他们自己的对比视频显示光追与非光追差别很小，所以 Tier 1 上线的门槛不应只是"预算之内能跑"，还应当是在三张参考地图上的 A/B 对比中明确胜过现有路径。

### 光源、体积雾与昼夜：上限与业界一致，分块剔除暂时用不上

我们最多 16 盏点光，其中最多 4 盏投影、默认 1 盏，这和 EXOR 的经验一致：光追下约 4 盏投影光不明显掉帧，2023 年后用阴影贴图也只说"几盏"。分块延迟的收益出现在约 200 盏光的量级；光源数没有数量级的增长之前，引入分块剔除不划算。EXOR 的体积光参数（分辨率除以 8、64 个切片覆盖约 300 m、抖动加时间平均、轻微拖影）可以当作我们 froxel 体积光的参照点。他们在体积光上线时重调了机甲上的灯，这提醒我们：一旦体积光参数改变，地图作者已有的灯光设置可能也要重调，warvk:v1 名字里的版本号可以用来标记这类不兼容的变化。昼夜和不烘焙的前提与我们完全相同；而 EXOR 在游戏里从没做过 GI，把钱花在了 AO 上。这支持现在的分层：一次反弹只留在 Tier 0 的电影里，Tier 1 专注阴影和 AO。按项目负责人的原则，Tier 0 的一次反弹在游戏内渲染器能复现之前，不应作为产品效果展示。EXOR 在 2020 年大力宣传光追、到 2026 年却把它藏起来，正是一个反面例子。

### Audastra 视口要先少做事，再谈多线程

Audastra 视口目前约 30 FPS（33 ms 定时器），模型每秒只动画 3–5 次，每次都在新线程上重建整个世界的 CPU 动画帧，其中粒子最贵；目标是 p50 至少 144 FPS、p99 帧时间不超过 10 ms。EXOR 的经验给出的顺序很清楚。第一，把固定频率的模拟和渲染分开：EXOR 的逻辑跑 30 Hz，渲染快好几倍。对 Audastra 来说，就是动画按固定 tick 求值、渲染端插值，帧率不再绑在 33 ms 定时器上。EXOR 只在网络客户端上明确写了插值，本地插值是推断。第二，学 64 m 分区打包，只让视野内和视野附近的模型全速动画，其余的冻结或降频。第三，给粒子设明确的上限，按硬件分档，就像 EXOR 按平台设碎片上限。第四，把"每次在新线程上整体重建"换成常驻的、按系统分块增量更新的数据；EXOR 修 `PipeSystem` 的办法正是拆掉系统间依赖、缩小数据集。第五，EXOR 换内存分配器后，后期 CPU 性能提升了；整世界重建很可能有大量分配开销（推断），应先用 Tracy 量出来。第六，在固定场景上按系统记录毫秒数并每晚跑一次，这和 EXOR 自 2020 年起的做法一样。

### 可复现原则的样板：把内部工具原样交给作者

EXOR 的模组生态建立在三件事上：人类可读、不烘焙的 `.ent` 文本；约 29 个 Lua 服务；把内部编辑器原样发布，再配上列出引擎字段的反射文档。结果是两个平台合计 1,600 多个模组条目（两边可能有重复）。warvk:v1 的 122 条文本命令由 JASS 发出、每次加载地图时重建灯光，已经具备"可读、不烘焙、状态来自源头"的形态，这正是可复现的基础。值得借的有三点。第一，像 Game Reflection 页面那样，为 122 条命令生成一份与解析器同源的参考文档。第二，W2 把可放置的灯光和雾对象存成 warvk:v1 初始化调用，相当于"内部工具就是作者工具"；按项目负责人的原则，电影工具链也应经过同一个 W3 光照核心和同一套命令，这样展示出来的任何画面，作者都能复现。第三，EXOR Abstraction Layer 让 OGRE 只负责画像素、引擎不依赖具体后端，这和 rt/ 模块不依赖 D3D9 与游戏类型、W3 核心同时服务游戏宿主、电影工具和 Audastra 未来 Vulkan 后端的思路一致。但 EXOR 同时维护 DX11 和 DX12 两条路径时，据玩家报告出过只在 DX12 上出现的缺陷（矿点周围的建造叠层丢失）([ProtonDB](https://protondb.com/users/1549380906))。Audastra 将来 D3D11 和 Vulkan 并存时，需要用画面对比来守住两条路径的一致性。

### 明确不适用的部分

| EXOR 的做法 | 对我们为什么不适用 |
|---|---|
| 把屏外实体放进 TLAS，AO 用视锥外扩 4 m | 游戏只提交屏内几何，渲染宿主拿不到屏外实体 |
| 限制透明面积，加面让植被变不透明 | 不能改魔兽 III 的资产 |
| 每个动态物体一个 BLAS，每帧重建 | CPU 预算只有 1 ms p95，且有驱动崩溃的先例 |
| 用光追阴影取代级联阴影贴图 | 前提是屏外投影体在加速结构里，我们不具备 |
| DXR 管线（shader table、AnyHit） | 我们用 Vulkan 光线查询，alpha 测试放在候选命中循环里做；概念可借，结构不能照搬 |
| 16×16 分块延迟光照 | 收益出现在约 200 盏光的量级，我们上限 16 盏 |
| VRS 与 CAS | EXOR 自己在超分到来后就删掉了 |
| 30 Hz 权威 tick、超预算放慢游戏时间、按分区打包单位（用在游戏本身） | 魔兽 III 的模拟不归 WarVK 管，这些只对 Audastra 有意义 |
| PhysX 碎片、破坏等级、火焰传播、流场拥挤 | WarVK 是光照模组，不改玩法。植被弯曲、接触水波这类纯表现效果在原则上同属"只改画面"，但需要单位位置等数据，能否从 D3D9 命令流里拿到，超出本报告资料的范围 |
| 客户端-服务器同步、位宽量化 | WarVK 只是渲染层，不参与同步；唯一相关的原则是渲染必须纯表现，不得影响游戏状态 |
| 选 DX12 而非 Vulkan、主机移植 | 选择理由是主机 API，对只做 PC、基于 DXVK 的我们不成立 |

## 结论

《银河破裂者》的轨迹，与常见的光追故事正好相反。为合作伙伴宣传赢来关注的混合光追，最终没能活过一个不断进步的光栅栈。五年后，开发者自己判定它不值得承担驱动风险，把它藏进了配置文件。对 WarVK 来说，这既印证了 Tier 1"可选、严格限预算"的定位，也抬高了门槛：要问的不只是"能不能在预算内跑"，还有"在参考地图的 A/B 对比里是否明显更好，以及能不能随时撤下而不伤任何地图的画面"。由此推出三点：先做射线短、屏外缺口最小的 AO，把加速结构的构建标志当作需要实测的风险，地图的观感以不开光追为基线来设计。

第二个收获是，EXOR 的规模来自决定"什么不模拟"，而不是什么奇特的线程技术，后者他们从来没公开过。对 Audastra 来说，144 FPS 的目标首先是一个范围问题：固定的动画 tick 加插值、只处理可见部分、显式上限、增量数据，然后才轮到多线程。EXOR 的模组生态还说明，同一套文本格式加同一套编辑器，才能让作者复现开发者的画面。warvk:v1 已经有了合适的形态；让 W2 和 W3 成为从工具到屏幕的唯一通路，才能把"可复现"从一条原则变成产品本身的属性。
