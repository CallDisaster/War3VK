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

## 给编辑器的接法（M1）

1. **每帧的光：** 调 `ResolveFrameLight(设置, time01, false)`。
   - `world` 就是游戏里光源 0 和环境光的值。
   - 地表格式 2 和模型用的 `War3RenderEnvironmentV2` 这样填：
     - towardLight = −sunDirection；
     - lightColor = sunColor；
     - ambientColor = D3DRS_AMBIENT + sunAmbient。环境光覆盖开着时，D3DRS_AMBIENT 取 `ambientColor` 按 8 位量化后的值；否则取地图在这个时刻自己的环境光。
2. **阴影级联：**
   - 每个视口持有一个 `CsmCalculator`。
   - 每帧传入：相机的 D3D 行矩阵及其逆、递增的帧号、`sun.direction`（阴影的方向，不是打光的方向）。
   - 静止视角用 `SetGroundHint` 给镜头目标处的地面高度。
3. **接收端：**
   - 用 `PackReceiverUniform` 填 UBO。M1 关点光、关 TAA，水面无效。
   - `farClearRaw` / `rawDepthQuantum` 按编辑器的深度格式填（D32F 清为 1.0）。

## 尚未做（M1 后续）

- 投射物与接收端的着色器和预编译 SPIR-V。原文件在 `subprojects/war3fx/shaders/`，用了 DXVK 的全局采样器数组（set 0 binding 0），要改成编辑器的绑定布局。
- 投射物推常量的结构。
- WarVK 宿主改用核心（第二步，本机负载降下来以后做）。
