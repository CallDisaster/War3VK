# war3_lighting_core：WarVK 与 Audastra 共用的光影核心

W3 计划（`docs/plan/2026-11-29-w3-viewport-lighting.md`）的共享核心。Audastra 编辑器视口用它按 WarVK 的规则打光、算阴影。

## 规矩

- 只放 CallDisaster 的代码，不含 DXVK 或其他第三方代码。数学类型自带（`wlc_math.h`）。
- Audastra 按 `LICENSE-AUDASTRA.md` 的附加授权拷入使用。
- C++17，只依赖标准库，MSVC 和 clang/gcc 都要能编。
- 浮点用值安全的设置：MSVC `/fp:precise`，clang/gcc `-ffp-contract=off`。
- 每个函数都从 WarVK 的原实现原样搬来，算术顺序不变。

## 内容

| 文件 | 内容 | 原实现 |
|---|---|---|
| `wlc_math.h` | Vec4 / Mat4（D3D 行向量矩阵，可直接 memcpy） | DXVK 的 Matrix4 运算顺序 |
| `wlc_sun.h/.cpp` | 日夜太阳周期 `SunCycle`；按时刻的环境光 `ApplyTimeAmbient`；固定管线世界光照 `ComposeWorldLighting`；一帧的光 `ResolveFrameLight` | `war3_sun_cycle.h`、`war3_settings_resolver.cpp`、`war3_proxy_frame.cpp` SendWorldLighting、`d3d9_device.cpp` War3EffectiveLight0 |
| `wlc_csm.h/.cpp` | 太阳的级联阴影 `CsmCalculator`（含地平面斜投影） | `d3d9_war3_csm.cpp` |
| `wlc_receiver.h/.cpp` | 接收端 UBO（768 字节）及其打包 `PackReceiverUniform` | `d3d9_war3_shadow.cpp` War3ShadowReceiverPass::Run |
| `wlc_caster.h/.cpp` | 投射物管线的深度偏移、地表深度偏移、远级联 Alpha 阈值、每次绘制的推常量 `PackCasterPush` | `d3d9_war3_shadow.cpp` 投射物管线与 CSM 绘制循环、`war3_shadow_alpha_cascade_contract.h` |
| `wlc_point.h/.cpp` | 点光：一帧的灯表 `RankPointLights`，灯块与点光阴影块的打包，哪几盏灯有立方阴影 `PlanPointShadows`（含六面矩阵），立方图投射物的剔除与推常量 | `d3d9_war3_light.h` War3LightManager、`war3_point_shadow_cpu_plan.cpp`、`d3d9_war3_shadow.cpp` 的 freezePointUniform、PointShadowUniform 与立方面绘制循环 |
| `shaders/` | 接收端全屏着色器（只有太阳 / 太阳加点光）、投射物片段着色器与遮罩、点光投射物片段着色器、投射物顶点辅助，及预编译的 `spirv/*.spv` | `subprojects/war3fx/shaders/war3_shadow_receiver.frag`、`war3_shadow_caster_frag.frag`、`war3_shadow_caster_mask.frag`、`war3_shadow_caster_point_frag.frag`、`war3_shadow_caster_vert.vert` |

与原实现的差别（都不改变结果）：

- **矩阵求逆：** 相机的逆矩阵由调用方给，核心里不做求逆。
- **世界上方向：** 固定为 Z。
- **宿主的环境变量开关：** 改成配置字段。
- **开发用的 RtsReceiverBand 拟合：** 留在 WarVK。
- **日志：** 核心不打日志，只用事件字段报告原实现会记的事。

## 一致性测试

`tests/wlc_equality_test.cpp` 和原实现一起编译。同样的输入下，CSM 矩阵、分割、贴图像素尺寸以及太阳周期的全部结果都必须逐字节相同。

用 x64 宿主的编译器和参数编译、运行：

```
python -I src/war3_lighting_core/tests/build_equality_test.py <输出目录>
```

原 CSM 只在启动时读一次 `WARVK_CSM_OBLIQUE*`，所以脚本按四组环境各跑一次。

2026-11-29 的结果：

- 每组 1,054,171 项比较，0 处不同。
- 覆盖：2160 帧有级联，默认配置下 2066 帧走斜投影，平面移动 297 次。
- 故意改坏三处常数（平面滞后阈值、贴图像素余量、地面受光下限），测试都能查出。

世界光照合成和接收端打包在原实现里写在函数内部，不能单独调用，所以只用独立算出的期望值测试。等宿主改用核心时，再用游戏截图回归来锁住。

2026-11-30 加了点光（M2），每组环境多跑 4000 个随机场景：

- 灯表直接对比 `War3LightManager::GetFrameSnapshot`：顺序、投影前缀、每盏灯的字节都相同。
- 灯块对比原文 freezePointUniform 的写法（DXVK 的矩阵乘向量）。
- 立方阴影对比 `War3BuildPointShadowCpuPlan`：投影灯数、容量、分辨率、六面矩阵，以及每面保留下来的投射物。
- 合计 2480 个立方阴影规划、28512 个面的投射物表；全部比较项共 1,066,535 项，0 处不同。

## 给编辑器的接法（M1）

1. **每帧的光：** 调 `ResolveFrameLight(设置, time01, false)`。
   - `world` 就是游戏里光源 0 和环境光的值。
   - 地表格式 2 和模型用的 `War3RenderEnvironmentV2` 这样填：
     - towardLight = −sunDirection；
     - lightColor = sunColor；
     - ambientColor = D3DRS_AMBIENT + 光源 0 的环境光，按 `world.sunMode` 分两种：
       - **太阳开着（sunMode 2）：** 光源 0 的环境光就是 `sunAmbient`。D3DRS_AMBIENT 在环境光覆盖开着时取 `ambientColor` 按 8 位量化后的值，关着时取 0。1.27a 自己从不设 D3DRS_AMBIENT，见下面的实测。这种情况下地表与模型相同。
       - **太阳关着（sunMode 1）：** 直射为 0，光源 0 只剩游戏自己设的环境光，也就是地图昼夜模型在这个时刻的环境光。地表用地形昼夜模型的，模型用单位昼夜模型的，因为游戏每一遍各设一次光源 0。D3DRS_AMBIENT 的取法同上。
2. **阴影级联：**
   - 每个视口持有一个 `CsmCalculator`。
   - 每帧传入：相机的 D3D 行矩阵及其逆、递增的帧号、`sun.direction`（阴影的方向，不是打光的方向）。
   - 静止视角用 `SetGroundHint` 给镜头目标处的地面高度。
3. **接收端：**
   - 用 `PackReceiverUniform` 填 UBO。M1 关点光、关 TAA，水面无效。
   - `farClearRaw` / `rawDepthQuantum` 按编辑器的深度格式填（D32F 清为 1.0）。

## 着色器（M1 第 2b 步）

### 来源与核对

- `wlc_csm_receiver_body.glsl`、`wlc_shadow_caster_body.glsl`、`wlc_shadow_caster_bias.glsl`、`wlc_shadow_caster_interface.h` 由 `tests/port_shaders.py write` 从 WarVK 原文切出：
  - 只换资源写法：DXVK 的全局采样器数组换成普通的组合图像采样器；
  - 宿主分层接收端（`WARVK_HOST_LAYER_RECEIVER`）那段去掉。
- `python -I tests/port_shaders.py check`：原文一改、生成文件对不上就报错。
- 手写的只有各着色器的声明和接收端 `main`。`main` 逐句照抄 WarVK 关阴影 TAA 时的路径（DirectInline，游戏默认就是它），删掉点光、水面、TAA 和多数调试分支；这些分支不改变太阳阴影的结果。
- `python -I tests/port_shaders.py spirv` 用 Vulkan SDK 的 glslangValidator（`--target-env vulkan1.3`，与 WarVK 相同）编出 `shaders/spirv/*.spv`，版本记在 `spirv/glslang_version.txt`。
- 2026-11-29：五个 SPIR-V 都过了 `spirv-val --target-env vulkan1.3 --scalar-block-layout`。

需要的设备特性：`scalarBlockLayout`（Vulkan 1.2 核心）。

### 一帧的顺序

1. **投射物：** 每级一层，画进 D32_SFLOAT 阴影图数组（默认 4 级、4096²）。
2. **世界：** 地表、悬崖、模型，以及半透明的世界物体。
3. **接收端：** 一遍全屏，读第 2 步的颜色与深度，输出乘过阴影的颜色。
   - WarVK 把它放在 BeforeUi，排在其它 BeforeUi 特效之前。
   - 编辑器放在世界画完之后、叠加线与界面之前。

### 投射物

- **画法（每级）：**
  - 清成 1.0；视口 x 0、y H、宽 W、高 −H（D3D 式翻转，接收端算 uv 时翻回来）；深度 0..1。
  - 深度测试与写入开，LESS_OR_EQUAL；深度夹紧开（depthClampEnable）；不剔除，正面 CCW。
  - 深度偏移取 `CasterPipelineDepthBias(设置, 分辨率)`，默认常数 1.0、斜率 1.5、夹紧 0.001 × 4096/分辨率。
- **推常量：** `PackCasterPush(csm, 级, 分辨率, draw)`（80 字节，`wlc_shadow_caster.glsl`）。
  - 地表投射物（游戏的第 1 阶段地表，含悬崖）带 TERRAIN 标志，深度往远推 0.0008 × 4096/分辨率（NDC）。
  - Alpha 测试的投射物带 ALPHA_TEST，阈值 = 绘制的 alphaRef（D3DRS_ALPHAREF/255）+ 远级联偏移（默认 0）。
- **顶点着色器是编辑器自己的：** 包含 `wlc_shadow_caster_vertex.glsl`，用 `wlcCasterClip(世界位置)` 出裁剪坐标，并输出 `v_uv`（location 0）与 `v_surfaceCoord`（location 1，变换前的模型空间位置）。例子见 `wlc_shadow_caster_example.vert`。
- **片段着色器：** 不透明的投射物不挂，保住提前深度测试；Alpha 测试的用 `wlc_shadow_caster.frag`。它只有 set 0 binding 0：漫反射贴图（sampler2D，采样器与画这张贴图时相同）。
- **谁投影：**
  - 投影：地表主体与悬崖；深度测试开着的世界物体，含树、装饰物、单位、建筑，深度写关着的也算。
  - 不投影：只混合不做 Alpha 测试的层、加色层、粒子、条带、闪电、选择圈、水、天空、界面。
  - 1.27a 的模型层（见下面的实测）：
    - 透明层（Transparent）：Alpha 测试的阈值是 192/255。
    - 混合层（Blend）：也开着 Alpha 测试，阈值 4/255，所以 WarVK 让它投影，阈值取 4/255。
- **地表遮罩：** 用 `wlc_shadow_caster_mask.frag`。WarVK 默认关，接收端 `u_viewportZ.z = 0`，编辑器 M1 不用画；binding 5 随便绑一张 2D 数组图。

### 1.27a 的固定管线状态（2026-11-30 沙盒实测）

Lost Temple 一局，`WARVK_D3D9_UNIT_LIGHT_PROBE=1` 记下每种贴图与状态组合的第一次绘制，读的是游戏自己设的值，WarVK 改写之前。

- **模型层：**

  | 层 | 混合 | Alpha 测试 | 深度写 |
  |---|---|---|---|
  | 不透明（None） | 关 | 关 | 开 |
  | 透明（Transparent） | SRCALPHA / INVSRCALPHA | ≥ 192/255 | 开 |
  | 混合（Blend） | SRCALPHA / INVSRCALPHA | ≥ 4/255 | 关 |

  - 第 0 级的 ALPHAOP 是 MODULATE（贴图 × 漫反射），所以 Alpha 测试比的是贴图 alpha 乘漫反射 alpha。
  - 层 alpha 与 GEOA 应该在漫反射 alpha 里。这一局没遇到不为 1 的层，这一点还没实测。
- **地表（阶段 1、2、19 的绘制）：**
  - 固定管线打光：LIGHTING 开，光源 0 是方向光。
  - 阶段 1、2 的材质漫反射与环境都是白色，取自材质；阶段 19 取自顶点颜色。
  - 混合的地表绘制同样开着 Alpha 测试，阈值 4/255。
- **环境光：**
  - D3DRS_AMBIENT 所有绘制都是 0。
  - 昼夜的环境光放在光源 0 的 Ambient 里，地表与模型各设一次。当时地表是 (0.168, 0.168, 0.195)，模型是 (0.252, 0.252, 0.293)，漫反射两者都是 1.29。
  - 所以 WarVK 太阳开着时，光源 0 被整个换掉，地表与模型的光照相同；太阳关着时只清直射，各自的昼夜环境光留着。

### 接收端绑定表（`wlc_sun_receiver.frag` + `wlc_fullscreen.vert`，set 0）

| binding | 类型 | 内容 |
|---|---|---|
| 0 | uniform buffer（scalar, row_major，768 字节） | `PackReceiverUniform` 的结果 |
| 1 | sampler2D | 世界画完的颜色（texelFetch，采样器随意） |
| 2 | sampler2D | 世界的原始深度（texelFetch） |
| 3 | sampler2DArray | 阴影图，NEAREST、CLAMP_TO_EDGE、不比较 |
| 4 | sampler2DArrayShadow | 同一张阴影图，比较 LESS_OR_EQUAL；比较方式 1 用 LINEAR，0 和 2 用 NEAREST |
| 5 | sampler2DArray | 地表遮罩（R8，每级一层）；遮罩关时绑任一 2D 数组图 |

- **推常量** `uint p_shadowCompareMode`：
  - D32_SFLOAT 支持线性过滤（SAMPLED_IMAGE_FILTER_LINEAR）时取 1；
  - 否则取 2，着色器先比较 2×2 再插值；
  - 0 只用于最近点过滤设置。
- **特化常量：**
  - `constant_id 0` 像素中心：WarVK 是 0（DXVK 已把视口偏半像素）；原生 Vulkan 取 0.5。
  - `constant_id 1` 第 0 行是否 NDC y = +1：WarVK 是 true（D3D 方向）；投影没翻 y、视口也没翻时取 false。
- **全屏三角形：** 画 3 个顶点，不用顶点缓冲。
- **UBO 的填法：** `ReceiverFrame` 的矩阵用画这一帧世界的同一组 D3D 行矩阵（与给 `CsmCalculator` 的相同）。
  - viewport = 视图的 (0, 0, 宽, 高)，minZ/maxZ = 0/1。
  - `farClearRaw` = 1.0，`farClearKnown` = true；`rawDepthQuantum` 留默认。
  - `terrainCasterMask` = false；不开 TAA，没有点光，水面无效。
  - `ReceiverShadowSettings` 与 `WorldPcss` 用默认值，或按地图的 csm.setTuning。
- **调试模式（`ReceiverShadowSettings::debugMode`）：** 1 = 级联着色，2 = 可见度，3 = 深度。

## 点光（M2）

### 灯从哪来

地图用 `pointLight.*` 命令建灯，规则见 `war3_japi_v1.cpp` 的各条 PointLight 处理：

- create(x, y, z, range, r, g, b, intensity)：range ≤ 0、颜色分量为负或非有限、intensity 为负，整条拒绝。存下的 range 是 max(1, range)，shadowIntensity 初值 0。最多同时 16 盏。**建灯成功就打开 `pointLightsEnabled`**（`war3_shader_api.cpp` 的 AddPointLight），所以地图只要建过一盏灯，游戏里就画点光。
- setShadowEnabled 把 shadowIntensity 设为 1 或 0；设为 1 时同时打开 `pointLightsEnabled` 与 `pointShadowEnabled`（SetPointLightShadowIntensity）。setEnabled 开关单盏灯（关掉的灯留在表里，不画）。
- setShadowConfig(id, 分辨率, 偏移)：分辨率是 128..2048 的 2 的幂，偏移 0..10。它设全局的分辨率和偏移，也打开这两个开关。不调它，阴影就用默认的 1024 和 0.05。
- 两个开关默认都关，打开后没有命令能关回去。`pointShadowMaxLights` 是 1，没有命令能改。
- 2026-11-30 更正：此前这里写成“只有 setShadowConfig 打开两个开关、没调过就一盏灯都不画”，是错的，沙盒里只建灯不调它的地图照样画灯。
- 公开 id 由全进程一个计数器发，从 1 开始，只在创建成功时加一。天气、点光、局部雾、闪电共用这个计数器，id 永不复用。

### 一帧的顺序

1. 灯表：`RankPointLights(按创建顺序的活灯, 灯数, 相机世界位置)`。投影的灯排前面（最多 4 盏），其余按 强度 × 颜色峰值 × 半径² / (1 + 距离²) 排序。
   - 2026-12-01 起 WarVK 跨帧保留立方图的主人（`src/d3d9/war3/render/war3_point_shadow_slots.h`，只用标准库）。投影灯比现任主人得分高 1.25 倍才换手：旧主人的阴影先在 0.35 秒内淡出，立方图随后交给新灯，新灯的阴影再在 0.35 秒内淡入。以前失去立方图的灯会在一帧内整片变成无阴影。
   - 核心仍按上面的规则每帧重排。静止画面从头开始时两边一样；相机移动时，主人可能因滞回而不同，淡变中的帧也不同。编辑器需要跟游戏一样时，把这个头文件拷进核心，按帧时间调用它。
2. 立方阴影：`PlanPointShadows(灯表, 设置)`。`lightCount` 为 0 就不画立方图。
   - 投影灯数 = min(灯表的投影前缀, pointShadowMaxLights, 显存容量)。容量按 96 MiB 算：2048 的立方图只够 1 盏，1024 够 4 盏。
   - 立方体数组共 6 × `capacityLights` 层，第 i 盏灯占第 6i..6i+5 层，面的顺序按 Vulkan 的 +X −X +Y −Y +Z −Z。
3. 每盏灯、每个面画一遍投射物：
   - 先用 `PointCasterInRange`（灯球加 20% 余量）和 `PointCasterOnFace`（面的视锥，按包围球）剔除。两个测试都只多留不少剪，剔除不改变画面。
   - D32_SFLOAT 清成 1.0。视口 (0, 0, R, R) 不翻转，和 CSM 的翻转视口不同。
   - 深度测试和写入都开，LESS_OR_EQUAL，开深度夹紧，不剔背面。
   - 所有投射物都用 `wlc_shadow_caster_point.frag`，它写径向距离 / 半径作深度，所以光栅深度偏移不起作用。
   - 推常量用 `PackPointCasterPush`（96 字节，前 80 字节与 CasterPush 相同，顶点着色器照用太阳投射物的那个）。管线布局的推常量范围取 96 字节。
   - 哪些绘制投射、Alpha 阈值怎么取，都与太阳投射物相同，只是不加远级联的阈值偏移。
4. 接收端：灯表开着（`PointLightsDrawn`）时用 `wlc_receiver.frag`，`ReceiverFrame::pointLights = true`。否则用 `wlc_sun_receiver.frag`，两者的太阳结果相同。
   - 灯块：`PackPointLightUniform(灯表, view, 设置)`，view 与 `ReceiverFrame::view` 相同。
   - 点光阴影块：`PackPointShadowUniform(规划, 设置, 已画完的灯的位掩码)`。没画完的灯按无阴影处理。

### 接收端绑定表（`wlc_receiver.frag` + `wlc_fullscreen.vert`，set 0）

binding 0..5 与太阳接收端相同，另加：

| binding | 类型 | 内容 |
|---|---|---|
| 6 | uniform buffer（scalar，784 字节） | `PackPointLightUniform` 的结果 |
| 7 | samplerCubeArray | 点光立方阴影，NEAREST、CLAMP_TO_EDGE、不比较。没有点光阴影时绑任一立方体数组 |
| 8 | uniform buffer（scalar，160 字节） | `PackPointShadowUniform` 的结果 |

- **法线来自深度：** 点光的法线由相邻四个深度像素重建（`computePointLightViewNormal`）。它要求 `farClearKnown` = true，还要用 `ReceiverFrame::proj`，所以这两项必须按真实相机填。
- **没有移植的：**
  - WarVK 的原生模型光：审过的原版模型自带的灯，由游戏的固定管线灯转来，同时最多 2 盏；
  - 屏幕空间接触光线（WarVK 默认关）；
  - 调试模式 6。
- **哈希 Alpha（默认关）：** 点光投射物的噪声种子在 WarVK 里是 DXVK 的采样器编号，核心取 0，开了以后噪声与 WarVK 不同。

## 尚未做

- WarVK 宿主改用核心（第二步，本机负载降下来以后做）。
- 着色器的 GPU 对照：同一组输入下核心与 WarVK 原着色器输出逐像素相同。现在靠文本相同保证，函数一字不差。
- 点光：原生模型光（M2b）；屏幕空间接触光线。
