# world.lighting 契约期望值

Audastra 平台设计 §11.3 的 `world.lighting` 提供者（WarVK 包的 `warvk-lighting.dll`）要逐位复现的值，由 WarVK 自己的代码生成。编辑器把生成的 `world-lighting-v1.json` 放进 `sdk/plugins/contracts/world.lighting/`，契约测试读它。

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

第 2 批是命令语义：每条 `warvk:v1` 命令接受还是拒绝、错误码、跑完后的光照状态和点光表。它要把 WarVK 的命令处理器按正式构建链接进来，好了另发。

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
