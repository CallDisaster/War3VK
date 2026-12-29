# WarVK JAPI

天气预览（1.22.02 起随运行时提供，默认关闭）：12 个作者接口可编排雪片、雪雾与低空吹雪，
详见 [天气 API](WEATHER_API.md) 与 `jass/warvk_weather_demo.j`。地图调用后才创建资源；画面风格
与各类显卡上的性能尚未验收，接口在 1.22 系列内可能调整，请用功能位 `WARVK_FEATURE_WEATHER`
判断是否可用。

## 1.31.05 作者须知

产品/JAPI显示1.31.05，作者接口和 1.31.00 相同，地图脚本不用改。用 `AddSpecialEffectTarget` 挂在单位身上的特效在 1.31.04 里会停在刚出现的
一瞬间，这一版修好了，地图不用绕开。用 `SetUnitScale` 放大的单位和装饰物摆的建筑，走出画面后影子也会留到自己离开画面。

## 1.31.04 作者须知

产品/JAPI显示1.31.04，作者接口和 1.31.00 相同，地图脚本不用改。单位多、模型骨骼多的地图：玩家默认能放下原版 4 倍的骨骼（120,000 格），
再多可以请玩家在面板的“模型抗撕裂”里调高。没装 WarVK 的玩家仍是原版的 30,000 格，超过就会撕裂。画面外单位的影子、低视角剔除和跟着镜头走的
阴影范围只影响怎么画，不影响单位可见性、选取和联机同步。

## 1.31.03 作者须知

产品/JAPI显示1.31.03，作者接口和 1.31.00 相同，地图脚本不用改。大几何体（超过 16,384 顶点或 49,152 索引，上限约 32,768 / 98,304）从这一版起在
单进程方式下也能画；1.31.00～1.31.02 只有 64 位渲染能画。没装 WarVK 的玩家仍然看不到这样的几何体。水往哪边流由玩家自己在面板里定
（`Water.FlowDirection`），暂时没有给地图用的函数；水里的模型倒影不需要地图做任何事。

## 1.31.02 作者须知

产品/JAPI显示1.31.02，作者接口和 1.31.00 相同。玩家的阴影默认改回 PCF（边缘清晰）；软阴影（PCSS）要玩家自己在 Ctrl+F1 面板里打开，
虚实由 `Shadows.PcssSoftness`（“软阴影程度”，0.25～3，默认 1.00）决定。地图不需要为此改动；截图对比时请注明玩家用的是哪种阴影。

## 1.31.01 作者须知

产品/JAPI显示1.31.01，作者接口和 1.31.00 相同。64 位渲染现在和单进程方式一样接受任何视口（包括超出画面或完全在画面外的），
只画落在画面里的部分；把头像框等界面元素挪到屏幕外的地图在 64 位渲染下不再黑屏。

## 1.31.00 作者须知

产品/JAPI显示1.31.00，Shader API 1.2.0、JASS wire `warvk:v1` 不变，现有地图脚本不用改。`jass/warvk_api.j` 新增三个函数：

- `WarVKSetCameraLimits(maxDistance, nearClip)`：镜头远距上限 10000–400000、近裁剪 1–100，超出范围不生效；
- `WarVKSetFarDoodadTypes(rawcodes)`：逗号分隔的四字符装饰物类型（如 `"ARrk,LRrk"`，区分大小写，最多 16 个），所在地形分区离开视野后照样画；空字符串清除，换图也会清除；
- `WarVKSetTerrainHidden(hidden)`：不画游戏自己的地面（64 位渲染），地形仍用于寻路和镜头高度，适合用自建地形模型的地图。

地表材质：地图里放 `WarVK\materials.ini` 和贴图，每个装饰物类型一节，写 `normal=`、`orm=` 等键（64 位渲染）。大几何体：
WarVK 玩家默认能看到超过 16,384 顶点或 49,152 索引的几何体，**没装 WarVK 的玩家看不到**；要给所有玩家看的地图仍请控制在
16,000 顶点、48,000 索引以内。Audastra 0.6.0 的 WarVK 插件会生成这些设置和调用，并在几何体超限时提醒。
玩家需先安装1.31运行时，作者包不包含DLL/Loader。

## 1.30.00 作者须知

产品/JAPI显示1.30.00，Shader API 1.2.0、JASS wire `warvk:v1` 和命令集合都不变，现有地图脚本不用改。
1.30 起画面默认由独立的 64 位进程（玩家包里的 `WarVK\x64`）绘制；地图的 JAPI 调用照旧进入游戏进程里的
`d3d9.dll`，再交给 64 位进程执行。玩家删除或改名 `WarVK\x64` 会回到 1.22 的单进程方式。新水面以及迷雾、
烟雾、地狱火、过场的几项修复只在 64 位方式下生效，见主 [README](../README_CN.md) 的已知边界。
玩家需先安装1.30运行时，作者包不包含DLL/Loader。

## 1.22.03 作者须知

产品/JAPI显示1.22.03，Shader API1.2.0、JASS wire `warvk:v1`不变。太阳禁用现在停止直射和
相应太阳阴影，环境/自发光保留；1.27a typed Hashtable carrier签名已修正，失败仍回退字符串通道。
请查询功能位与错误结果：目录包装存在不等于功能实现或全部效果已验收。当前仍有明确返回
UnsupportedFeature的outline/bloom/postfx/aa包装；历史限定测试不是全部109命令验收。
原版模型自动灯接管已搁置，`WarVKSetModelPointLightsEnabled`等实验包装不作为本版支持承诺；
已有显式创建点光接口继续保留。玩家需先安装1.22运行时，作者包不包含DLL/Loader。

WarVK 的运行时内置于 DXVK `d3d9.dll`。地图通过 Warcraft III 自带的
`Preloader`、`GetLocalizedHotkey` 和 `GetLocalizedString` 调用
`warvk:v1` 协议，不声明额外 Native，也不需要 `war3map.dll` 提供这套接口。

从 `1.2.0 Release` 起，`warvk:v1` 继续作为兼容和低频控制面；高频纯数值接口
优先走 Warcraft 原生 Hashtable Native 组成的强类型数据面。JASS 包装函数名和参数完全
不变，旧 DLL 或快速通道验证失败时会自动回退到字符串协议。

## JAPI 技术路线

强类型数据面不注册新 Native，也不借用其他 JAPI 项目的逐函数注册表。DXVK 仅对
`SaveInteger`、`SaveReal`、`LoadInteger`、`LoadReal` 建立一个可选的第二安装事务，并在
运行时严格核对 Game.dll Native 表中的函数签名。JASS 创建一张私有 Hashtable，通过两步
能力握手取得本地图会话的数据面权限；每次调用再以序号、操作码、定长参数槽和 commit/
query 组成原子事务。只有精确匹配私有表、当前事务和声明参数类型的调用会被消费，其余
Hashtable 调用全部转发给魔兽原函数。

当前优先迁移了会频繁更新或频繁查询的接口：点光位置/颜色/强度/半径、闪电端点/颜色/
宽度、数学公式和曲线的数值求值、点曲线四点批量上传，以及视觉时间/FPS/帧耗时查询。
它们不再执行 JASS `I2S`/`R2S`、字符串拼接或动态 JASS 实数结果字符串转换。模板名称、
贴图路径、公式源码等真正需要文本的低频接口仍使用 `warvk:v1`，因此不会为了消灭字符串
而引入二进制文本编码。

地图/VM 重建时，C++ 会撤销 Hashtable 能力并丢弃未提交事务；新的地图必须重新握手。
四个可选 Native 中任一地址或签名不匹配时，第二事务整体不安装，但原来的三个字符串
Carrier 保持可用。

## 目录

- `action.txt`、`call.txt`、`define.txt`：YDWE MapUI 定义（含参数 comment 提示）。
- `jass/warvk_init.j`：地图侧入口，会引入桥与全部公开 API。
- `jass/warvk_api.j`：`warvk:v1` 命令的 JASS 包装（闪电模板与公式曲线参数有完整注释）。
- `jass/warvk_constant.j`：公开常量（含 `WARVK_LIGHTNING_RENDER_*`）。
- `MATH_CURVE_API.md`：公式语法、内置变量/函数、坐标模式和阶段边界。
- `jass/warvk_smoke_test.j`：点光与闪电模板的可选验收函数（不自动 include）。
- `package_warvk.ps1`：从本地 Win32 构建复制代理 `d3d9.dll`。

## YDWE 接入

把整个根目录作为一个独立的 `ui/WarVK` 层接入 YDWE；至少保留根目录的
`action.txt`、`call.txt`、`define.txt` 和 `jass`。不要把 action 定义复制到
`MapUI` 后再改写返回类型。编辑器中的函数 `comment` 已写明参数含义与有效范围。
地图预处理入口包含 `jass/warvk_init.j`。WarVK 只支持代理 DLL 启动：玩家必须先把
`d3d9.dll` 安装到 `war3.exe` 同级目录，再启动游戏。地图与作者包不携带 DLL、不导入
AI/Lua Loader，也不会在游戏运行期间尝试加载 DLL；bridge 不可用时 API 会安全返回失败值。

YDWE 菜单按功能拆分为 WarVK 系统/诊断、单位动画、太阳与阴影、光照时钟与昼夜、点光源、体积光、全局体积雾、
局部体积雾、闪电、闪电模板、数学公式和曲线。根 `WarVK` 分类只保留版本、协议、功能位与运行时
状态；没有 C++ dispatch 的预留接口不会出现在作者菜单中。

单位动画分类中，`WarVKSetUnitWalkLoopEnabled(unit, false)` 暂停该单位因移动而自动重选 Walk，
`true` 恢复。`WarVKPlayUnitMovementAnimationOverride` 和按序号版本先暂停自动 Walk，再调用
魔兽原版的动画播放接口；返回值只表示播放请求已发出，不证明模型具有该动画或会持续循环。
动画覆盖结束后使用 `WarVKClearUnitMovementAnimationOverride`。此接口不需要额外环境变量，
但只在 Game.dll 的已核对指令布局匹配且 Hook 安装成功时可用；正式玩家运行效果仍须实机验证。

## 点光源、体积光与局部体积雾

`WarVKSetPointLightPosition(lightId, x, y, z)` 会更新已有托管点光的位置；创建函数返回的
`lightId` 在销毁前保持有效，因此可由计时器或技能逻辑持续移动。同一组接口还可以更新
颜色、强度、半径和点阴影。

体积光与全局高度雾分别控制：

```jass
call WarVKSetVolumetricEnabled(true)
call WarVKSetVolumetricBackend(WARVK_VOLUMETRIC_BACKEND_FROXEL_HIGH)
call WarVKSetGlobalVolumetricMediumEnabled(true)
call WarVKSetVolumetricDensity(0.80)
call WarVKSetVolumetricScattering(1.50, 0.95)
call WarVKSetVolumetricQuality(16, 1400.00)

call WarVKSetGlobalVolumetricFogEnabled(true)
call WarVKSetGlobalVolumetricFog(0.00, 0.0012, 0.35)
```

`WarVKSetGlobalVolumetricMediumEnabled` 控制均匀的全局介质；关闭它不会销毁 density 参数，也不会
关闭局部体积。`WarVKSetGlobalVolumetricFogEnabled` 只控制全局介质的高度分布：高度雾开关不会
自动开启体积光通道，关闭高度雾也不会关闭太阳光和点光在均匀介质中的散射。
`WarVKSetVolumetricBackend` 的 0 档保留旧 RayMarch，1/2 档分别启用 Froxel Medium/High；
当前候选默认使用 Froxel High，把介质、太阳/点光阴影注入三维网格并做时域重建；如需兼容旧效果，
作者仍可显式选择 0 档。该默认值仍需随稳定小版本候选完成玩家前台视觉与性能验收。
局部雾和全局雾共用同一套太阳/CSM、点光/cube shadow 与散射设置。要得到周围空气清澈、只在
指定区域出现介质的效果，应关闭全局介质：

```jass
local integer fogId

call WarVKSetVolumetricEnabled(true)
call WarVKSetVolumetricBackend(WARVK_VOLUMETRIC_BACKEND_FROXEL_HIGH)
call WarVKSetGlobalVolumetricMediumEnabled(false)
call WarVKSetVolumetricScattering(2.10, 0.96)
call WarVKSetVolumetricQuality(16, 1800.00)

// Sphere：radius 是半径。
set fogId = WarVKCreateSphereFogVolume(x, y, z, 420.00, 0.55, 0.25)

// Box：sizeX/Y/Z 均为完整尺寸；旋转单位为度。
set fogId = WarVKCreateBoxFogVolume(x, y, z, 900.00, 420.00, 280.00, 0.45, 0.18)
call WarVKSetFogVolumeRotation(fogId, 0.00, 0.00, 35.00)

// Cylinder：radius 是半径，height 是完整高度；初始轴沿世界 Z。
set fogId = WarVKCreateCylinderFogVolume(x, y, z, 260.00, 700.00, 0.60, 0.30)
```

最多同时存在 8 个局部体积。density 范围0..2，edgeFeather 范围0..1；所有尺寸和坐标都会在
JAPI 与后端重复验证。局部雾可以接收现有实体的太阳阴影或点光阴影，但当前不会让一个雾体积
向另一个雾体积投影。地图会话 reset 会使旧 fogId 失效；销毁或暂时关闭请分别使用
`WarVKDestroyFogVolume` 与 `WarVKSetFogVolumeEnabled`。

## 光照时钟、天体轨迹与时间色温

`1.2.0 Release` 将原先每帧捆绑更新的太阳方向和色温拆成两个独立控制器。光照时钟
只影响 WarVK 渲染，不会修改 Warcraft 的玩法时间：

```jass
// 完全手动：作者设置的太阳方向和颜色不会再被下一帧覆盖。
call WarVKSetCelestialMotionEnabled(false)
call WarVKSetTimeColorGradingEnabled(false)
call WarVKSetSunDirection(-0.35, -0.80, -0.48)
call WarVKSetSunColorIntensity(1.00, 0.82, 0.68, 1.20)

// 固定太阳方向，但让色温按作者指定的下午时刻计算。
call WarVKSetCelestialMotionEnabled(false)
call WarVKSetTimeColorGradingEnabled(true)
call WarVKSetLightingClockTime(16.50)

// 自定义00:00、06:00、12:00、18:00的循环色温关键点（Kelvin）。
call WarVKSetTimeColorTemperatureProfile(9000.00, 2800.00, 6200.00, 2400.00)

// 独立渲染昼夜：从08:00开始，每240秒走完一整天。
call WarVKSetLightingClockTime(8.00)
call WarVKSetLightingDayDuration(240.00)
call WarVKSetLightingClockMode(WARVK_LIGHTING_CLOCK_INDEPENDENT)
```

`WarVKSetLightingClockTime` 接受0..24并自动进入保持模式。时钟模式可以选择跟随游戏时间、
保持作者时刻或独立推进。色温曲线通过00:00、06:00、12:00、18:00四个1000..20000K
采样点平滑循环插值；`WarVKResetTimeColorTemperatureProfile` 恢复内置自然曲线。

## 闪电模板

模板由地图 JASS / YDWE 触发器创建，不依赖 Warcraft 原生闪电类型。请在地图
初始化或技能触发里直接调用 API（不必再维护单独的“模板分区”库文件）：

```jass
// 1. 创建（名称可用中文；实际请保存返回的 templateId）
set udg_MyBoltTemplate = WarVKCreateLightningTemplate("蓝色闪电")

// 2. 基础：贴图 / 首尾颜色(0..1) / 宽度 / UV / 渲染模式
call WarVKSetLightningTemplateBasic(udg_MyBoltTemplate, "ReplaceableTextures\\Weather\\Lightning.blp", 0.20, 0.70, 1.00, 0.95, 0.90, 0.98, 1.00, 0.75, 30.00, 12.00, 3.00, 0.85, WARVK_LIGHTNING_RENDER_ADDITIVE_DEPTH)

// 3. 进阶：分段、弧度、噪声、分叉
call WarVKSetLightningTemplateAdvanced(udg_MyBoltTemplate, 80.00, 4, 32, 70.00, 36.00, 9.00, 1.00, 2, 2, 1.00, 0.45)

// 4. 可选：寿命、淡入淡出、脉冲、闪烁、辉光（lifetime=0 表示常驻）
call WarVKSetLightningTemplateOptional(udg_MyBoltTemplate, 0.00, 0.08, 0.16, 0.25, 7.00, 0.00, 0.08, 11.00, 1.80, 0.22)

// 5. 冻结（之后不可再改模板）
call WarVKFinalizeLightningTemplate(udg_MyBoltTemplate)

// 6. 按模板创建实例
set udg_Bolt = WarVKCreateLightningFromTemplate(udg_MyBoltTemplate, x1, y1, z1, x2, y2, z2, 9173)
```

| 分区 | 参数概要 |
| --- | --- |
| 基础 | 贴图、首尾 RGBA（Alpha 0..1）、首尾宽度 1..4096、UV 平铺/流速、renderMode 0..3 |
| 进阶 | 段长 4..8192、段数 2..64、弧度/噪声、octaves 1..4、分支 0..8 |
| 可选 | 寿命 0..600（0=常驻）、淡入淡出、脉冲、闪烁、辉光宽度倍率 1..8 |

贴图路径必须是相对地图/MPQ 路径。当前直接解码 BLP1 JPEG / BLP1 索引色，并支持
TGA、PNG、JPG/JPEG、BMP；**BLP2 尚未支持**。标准 Warcraft BLP1 JPEG 没有 Alpha
平面，闪电渲染器会依据贴图边缘背景自动生成软透明遮罩；需要精确透明形状时请使用
带 Alpha 的 PNG 或 TGA。

模板配置只写入 DXVK 侧 CPU 描述，可在 bridge 可用后立即完成，不必等首个渲染帧；
贴图在首次绘制时再加载。实例会复制冻结时的参数，之后改模板不影响已创建闪电。

参数细节见 `jass/warvk_api.j` 函数上方注释，以及 YDWE 动作/函数的 `comment` 字段。

## 公式曲线

第一阶段已经把数学能力从闪电渲染器中独立出来：JASS 只提交一次公式和参数，C++
将公式编译为有界字节码并在渲染时批量生成整条中心线，不会每个点回调 JASS。

```jass
// OFFSET 模式：公式返回 vec2(右偏移, 上偏移)。底层自动补上起终点直线。
set udg_HelixProgram = WarVKCompileMathProgram("vec2(cos(t*turns*tau+time*speed)*radius,sin(t*turns*tau+time*speed)*radius)")
set udg_HelixCurve = WarVKCreateCurve(udg_HelixProgram)
call WarVKSetCurveReal(udg_HelixCurve, "turns", 5.00)
call WarVKSetCurveReal(udg_HelixCurve, "radius", 120.00)
call WarVKSetCurveReal(udg_HelixCurve, "speed", 2.00)
call WarVKSetCurveCoordinateMode(udg_HelixCurve, WARVK_CURVE_COORDINATE_OFFSET)
call WarVKSetCurveEndpointLocks(udg_HelixCurve, true, true)

// 必须在模板冻结前绑定。绑定的是当前参数的不可变快照。
call WarVKSetLightningTemplateFormulaCurve(udg_MyBoltTemplate, udg_HelixCurve)
call WarVKFinalizeLightningTemplate(udg_MyBoltTemplate)

// 临时句柄可回收；模板及其后续实例仍持有安全快照。
call WarVKDestroyCurve(udg_HelixCurve)
call WarVKDestroyMathProgram(udg_HelixProgram)
```

三种模式分别为 OFFSET（`vec2` 偏移，最适合闪电）、LOCAL（沿光束局部基返回
`vec3`）与 WORLD（直接返回世界 `vec3`）。`time` 是实例创建后的秒数；`seed`、
`branchIndex`、`branchDepth` 可用于确定性分支变化。详细语法和完整函数表见
`MATH_CURVE_API.md`。

数学程序也可完全脱离闪电使用。标量公式创建参数化计算后，作者可以直接取得 JASS
`real` 或 `integer`：

```jass
set udg_Program = WarVKCompileMathProgram("mass*speed*speed*0.5")
set udg_Calculation = WarVKCreateCurve(udg_Program)
call WarVKSetCurveReal(udg_Calculation, "mass", 12.00)
call WarVKSetCurveReal(udg_Calculation, "speed", 25.00)
set udg_ResultReal = WarVKEvaluateMathReal(udg_Calculation, 0.00, 0.00, 0)
set udg_ResultInt = WarVKEvaluateMathInteger(udg_Calculation, 0.00, 0.00, 0, WARVK_MATH_ROUND_NEAREST)
```

这两个查询只接受返回 `scalar` 的公式。整数查询支持最近整数、向下、向上和截断四种
明确舍入方式；失败或超出 int32 范围时返回 0，并可立即读取最后错误码区分合法的 0。

## 点曲线与 Lorenz 等采样轨迹

已经算好的世界坐标点可使用 `WarVKCreatePointCurve`、`WarVKAppendPointCurve4`、
`WarVKFinalizePointCurve`，再交给 `WarVKCreatePolylineLightning`。最多 1024 点；上传因
v1 协议限制按每批四点进行，但冻结后整条轨迹是一个不可变快照、一个托管闪电实例和
一条连续 Ribbon，不会产生数百个分段闪电对象。现有实例可通过
`WarVKSetPolylineLightningCurve` 原子替换轨迹。

自定义闪电现在跟随 Warcraft III 原生闪电的 S20 世界阶段，在原生 S20 完成后绘制。
S20 被独立分类为 Lightning/Effect，并由中央阴影生产者策略硬拒绝：原版闪电和 WarVK
连续 Ribbon 均不会发布到 CSM 或点阴影 caster 路径。

## 验收

`jass/warvk_smoke_test.j` 提供可选验收函数（需地图自行 include，不随 init 自动加载）：

```jass
local integer lightId = WarVKBeginPointLightSmokeTest(x, y, z)
// 保留至少一个渲染帧并截图
call WarVKFinishPointLightSmokeTest(lightId)
```

闪电模板可用 `WarVKBeginLightningTemplateSmokeTest` 创建一条保留到下一次
手动清理的实例，再以 `WarVKFinishLightningTemplateSmokeTest` 回收。
公式曲线可用 `WarVKBeginFormulaLightningSmokeTest` 创建一条旋转螺旋闪电，并用
同一个 Finish 函数回收。
`WarVKBeginLorenzPolylineSmokeTest` 会在 JASS 中采样经典 Lorenz 吸引子，再作为一个
连续闪电实例提交；它只用于地图作者手动验收，不由 WarVK 初始化自动运行。

验收信息包括 API 版本、协议版本、功能位、正数对象 ID、对象计数变化以及点阴影。
当前实现的功能位为 `0xFF0F`：Sun、CSM、PointLight、Volumetric、DayNight、Lightning、
ManagedObject、Time、Stats、MathCurve、PolylineCurve 和 LocalFog。未接通的功能会返回
`WARVK_ERROR_UNSUPPORTED_FEATURE`。
