# world.lighting 契约期望值

Audastra 平台设计 §11.3 的 `world.lighting` 提供者（WarVK 包的 `warvk-lighting.dll`）要逐位复现的值，由 WarVK 自己的代码生成。编辑器把生成的 `world-lighting-v1.json`（第 1 批）和 `world-lighting-commands-v1.json`（第 2 批）放进 `sdk/plugins/contracts/world.lighting/`，契约测试读它们。

```
python -I src/war3_lighting_core/tests/contract/build_contract_vectors.py <输出目录>
```

用 x64 宿主的编译器和参数，与 `tests/build_equality_test.py` 相同。JSON 里的 `generator.commit` 是生成时本仓库的 HEAD；相关文件有未提交的改动时带 `-dirty`，这样的文件不交付。

## 第 1 批（`batch: 1`）

| 段 | 来源 | 编辑器对哪一步 |
|---|---|---|
| `sunCycle` | WarVK 的 `War3SunCycle::Evaluate`（`war3/effects/war3_sun_cycle.h`）。生成时同时跑核心的 `SunCycle::Evaluate`，有一处不同就不写文件 | 核心拷贝里的 `SunCycle::Evaluate(settings, time01)` |
| `frameLight` | 核心的 `ResolveFrameLight(settings, time01, physicalSky=false)` | `ResolveWarVKPreviewLight` 的结果：`sun`、`settingsAfter`、`world` |
| `groundProbe` | `War3ShadowReceiverPass::recordGroundProbe` 选像素的写法 | 15 条视线的屏幕位置 |
| `groundMedian` | `pollGroundProbe` 的中位数 | `WarVKShadowGroundMedian` |

`frameLight` 用核心而不用 WarVK 原文，原因是原文里这几步分散写在设置解析和代理帧里（`SendWorldLighting`、`War3EffectiveLight0`），不能单独调用。核心的这一段只做过独立期望值测试，等宿主改用核心时再用游戏截图锁住。

## 第 2 批（`batch: 2`，`world-lighting-commands-v1.json`）

```
python -I src/war3_lighting_core/tests/contract/build_command_vectors.py <输出目录>
```

**怎么生成**
- WarVK 的命令处理器 `war3/japi/war3_japi_v1.cpp` 按正式构建链接，用游戏一侧（x86）的编译器和参数，逐条执行命令序列。
- 链接进来的真实部分：设置类型、`War3LightManager`（头文件），以及 `war3_shader_api.cpp` 的三个点光入口（原样抄在生成器里）。
- 设置信箱换成一份普通的 `War3RenderSettings`。
- 光照命令用不到的外部函数不解析，真被调到会让这一组崩掉，生成也就失败，不会悄悄出错值。
- 公开 id 在一个进程里永不复用，所以每组序列各开一个进程，id 都从 1 起。

**每组序列记录**
- 每条命令：
  - 按声明的载体发出（`carrier`；名字不认识的按 Preloader）；
  - `consumed`；
  - `error`（数字）和 `errorName`；
  - 成功时的 `result`：`null` 表示无返回值；整数（`pointLight.create` 的公开 id、`isAlive` 的 0/1）或文字。
- 跑完后的 `state`：
  - `sun`、`dayNight`（含 `clockMode`、`renderTimeHours`、`independentDayLengthSeconds`、四个色温）；
  - `shadows`（级联数、距离、接收端偏移、级联过渡、点光两个总开关、立方阴影边长与偏移）；
  - `pointLights`：创建顺序，公开 id、开关、位置、`range`、颜色、强度、`shadowIntensity`。

**初始状态**
- `initialState` 是 `War3RenderSettings` 默认构造后的状态，不含玩家自己的设置文件。
- 编辑器的预览从同样的默认值开始。

**编辑器对哪一步**
- `ApplyWarVKLightingCommands`：每条命令生效还是写进 notes，以及最后的 `WarVKLightingInputs`。
- 错误码编辑器不必一一对应，但“接受 / 拒绝”和最后的状态必须相同。

**几条容易对错的**
- **实数：**
  - 收 `1000`、`1e3`、`1E3`、`4096.000000000001`；
  - 不收 `.5`、`2000.`、`+3000`、`007000`、十六进制、`nan`、`inf`、前后空白；
  - `1e39` 超出 float 范围，是 RealOutOfRange。
  - Lua 生成的数字如果出现这些写法，WarVK 会拒绝。
- **整数：** 不收 `+2`、`02`、`-0`、`2.0`、`0x2`。
- **布尔：** 只认 `0` 和 `1`。
- **点光：**
  - 半径 0.5 的灯能建成，存成 1（`max(1, range)`）；
  - 第 17 盏建不了；
  - 删掉的 id 不复用，再建时接着发号。
- **点光阴影设置：**
  - 要有一盏存活的灯才能写；
  - 边长须是 128–2048 之间的 2 的幂，偏移在 0–10 之间；
  - 写进去的是全局设置，不分灯。
- **`lightingCycle.setTimeColorGradingEnabled`：** 同时改 `dayNight.enabled`。
- **`dayNight.setEnabled`：** 三个开关一起改。

## 怎么比

- **浮点：** 写成 `%.9g`，按 float32 读回后逐位相同才算对。非有限值写成字符串 `"nan"`、`"inf"`、`"-inf"`；NaN 只要求两边都是 NaN。
- **`ambientColor`：** 字符串 `0xAARRGGBB`，比整数。
- **`time01`：** 已经按编辑器的写法算好（24:00 当 00:00，再除以 24），直接用它，不要从 `hours` 重算。
- **`groundMedian.samples`：** `null` 表示这条视线没打到地形（游戏里是天空或无效深度），不进中位数；`median` 为 `null` 表示有效的少于 5 条。用例里没有 +0 和 -0 并列的情况：两者比较相等，不同的 `nth_element` 实现可能返回任一个。

## 方向和单位

- **坐标：** 世界坐标，Z 向上，单位是游戏单位。
- **`world.sunDirection`：** 等于 D3DLIGHT9::Direction，从光源指向场景，白天 z < 0。§11.3 的 `AudastraSceneLightV1.towardLight` 指向光源，两者方向相反。
- **`sun.lightDirection`：** 太阳打光用的方向，从光源出发，太阳开着运动时写回 `settingsAfter.sun.direction`。
- **`sun.direction`：** 阴影投射用的方向。
- **颜色：** 线性浮点，不夹紧；`sunColor` 已经乘过强度。
- **`sunMode`：**
  - 0：用游戏自己的光 0，也就是编辑器的昼夜光；
  - 1：太阳关了，只剩环境光；
  - 2：光 0 换成太阳。

## 视线的屏幕位置

游戏取视口里 5 × 3 个像素的中心点（`ix = int(X + fx·W)`，`ndc = (ix + 0.5 − X) / W · 2 − 1`，y 轴向上）。给了 8 种视口尺寸，包括 1422 × 1033。§11.3 的输入里有了视口宽高，编辑器的射线从这些 NDC 点穿过镜头发出，就和游戏取的是同一组像素。
