# WarVK 1.31.02 发布范围与证据

1.31.01（tag `v1.31.01`，9003e26 树）之后的小版本。用户 12-19 说“准备1.31.02并且改一下PCSS让玩家能直观地修改得到软阴影的效果
并且默认关闭PCSS使用PCF吧”。打 tag、推 main、发 GitHub Release 要用户在对话里明说。

## 起点与范围

- 发布分支 `warvk-1.31.02-release`，从 main 68d0312（1.31.01 的发布记录）开出。
- 4753ac1“Proxy mode: report a lost GPU device instead of freezing; richer host-lost report”：
  - 前端 `tools/render_host/d3d9_proxy.cpp`：新的 `deliverTerminal()`，除了 Present 开始时，TestCooperativeLevel、Reset 和
    返回 D3DERR_DEVICELOST 的 Present 也会把渲染进程停止的事实交给 x86 一侧（12-18 的卡死）。
  - x86 `war3_proxy_host_lost.cpp`：报告加 `version=`、`gpu=`/`driver=`（读 64 位进程的 DXVK 日志）、`deviceLost=`、
    `hostFailure=` 和渲染进程日志最后 12 行；设备丢失时用设备丢失的标题和建议；在这次运行的日志文件夹里放一份，
    弹窗请玩家发整个文件夹。原有字段和第一行标题不变（AutoTest 的探针按它们解析）。
  - 64 位进程：GPU 等待失败写明 `VK_ERROR_DEVICE_LOST`；沙盒专用测试开关 `WARVK_D3D9_HOST_TEST_DEVICE_LOST_AT_PRESENT=N`
    （只认沙盒游戏配置 + 隔离桌面，玩家的游戏碰不到）；水面深度重放不再给固定步长管线传顶点步长（VUID-08608）。
- 562b1bc“Shadows: PCF by default; PCSS softness is a player setting”：
  - `Shadows.Pcss` 默认 0（PCF）。
  - 新设置 `Shadows.PcssSoftness`（`pcssLightAngle`，光源角半径，度，0.25～3，默认 1）：世界尺度半影的搜索半径和
    最大半径随它线性放大（1° 时 12、16 世界单位），最小半径 0.75 不变。`WARVK_PCSS_LIGHT_ANGLE` 仍可覆盖（0 = 旧的
    texel 模型）。Ctrl+F1 面板“阴影方案”下加“软阴影程度”滑块和说明；旧模型的四个半径滑块只在旧模型下显示。
  - Lighting 记录多一个字（492→496 字节，War3ShadowSettings 280→288），所以前端、x86 d3d9.dll、64 位进程必须同版本。
- 版本号 1.31.02（meson、version.h、版本资源 1,31,2,0、RELEASE、JAPI 字符串、打包脚本、配置审计）。
  Shader API 1.2.0、JASS wire `warvk:v1`、JASS 命令表不变。
- 前端：打包脚本固定 12-19 从 562b1bc 用工厂清屏门禁的命令构建的那一份（未剥离 1,288,704 B / `F2AA2CA1…A6718A`）。

不收入：编辑器光照核心 `src/war3_lighting_core`（Audastra 的副本）的 PCSS 默认值不变，它不在 WarVK 的发布构建里。

## 开发期证据（12-19，开发构建，沙盒）

- 设备丢失 A/B（Lost Temple，测试开关在第 900 次 Present 模拟设备丢失）：1.31.01 的前端在 `Present #900 hr=0x88760868`
  之后什么都不做，游戏一直跑到探针关掉；新前端弹窗（探针点掉，result=1）并以 0xE0574B01 结束，报告 `deviceLost=yes`、
  `hostFailure=host fault gpu-or-window-terminal result=0x88760868`。
- 结束渲染进程（host=kill）：报告 `gpu=NVIDIA GeForce RTX 4060 Ti driver=NVIDIA 621.1.0`、`version=WarVK 1.31.01`（开发构建）；
  探针照常解析标题、kind、hostExit=99、hostLog、dialog、exitCode。
- 核心校验层（VALIDATE_CORE，无 GPU-AV）跑一整局 Lost Temple：0 个错误、0 个警告（之前每局开头 5 个 VUID-08608）。
- 软阴影对比（Lost Temple 开局视角，最后一帧，全分辨率）：PCF 边缘清晰；PCSS 0.50 / 1.00 / 2.50 依次变虚；
  1.00 与 1.31.01 原版的差和两次运行之间的噪声相当（p99 6.3 级）。日志：`PCSS softness: angle=0.5 deg search=6 min=0.75 max=8`、
  `angle=2.5 deg search=30 min=0.75 max=40`。
- 没看到的：Ctrl+F1 面板本身（面板快捷键读真实键盘状态，沙盒的隔离桌面按不出来）。

## 候选包 RC1（12-19/20）

- 冻结源码：`D:/WarVK-Builds/v1.31.02-release-20261219/source`（a7ac75d 冻结，4938 个文件）；之后刷新一次，只动了
  `AutoTest/test_render_host_annotation.h`（2c0cf59，见 R2），`source-final.json`。打包时的提交 2c0cf59。
- 构建（`release_build.py`，1.31.01 的配方，开跑前确认没有别的编译器在跑，-j2、BelowNormal）：GCC 正式配置
  d3d9.dll 15.9 分钟，再构建 no-work；配置审计 `{"ok":true,"errors":[]}`；64 位宿主在冻结源码里构建（回执 ok，
  未剥离 12,161,024 B / `E0FB02B7…942E77`）；前端用打包脚本固定的那份（1,288,704 B / `F2AA2CA1…A6718A`），
  冻结源码再构建一次只差 6 个时间戳字节。
- 断言开启的 CPU 测试 meson 128/128；全量静态脚本 303/303（刷新前后各一次）。
- 资产：`d3d9.dll` 22,601,386 B / `E31C6399…1830D46`；`WarVK-1.31.02-win32.zip` 12,340,270 B / `FB5AD4A7…71385BE`；
  `WarVK-1.31.02-author-kit.zip` 109,707 B / `2A50E0DC…75AF1D98`。包内剥离后的前端 922,624 B / `187DEF59…`，
  宿主 11,411,456 B / `D39F901E…`。第一次打包（提交 a7ac75d）和刷新后的打包，d3d9.dll、前端、宿主、dxvk.conf
  逐字节相同，只有 `manifest.json` 不同。
- 已装进 `E:\Work\War3`（原 1.31.01 运行文件备份在 `D:\WarVK-Builds\v1.31.00-dev\backup-before-13102-rc-1220`）。
  用户的 `WarVK\settings.ini` 没有存过 `Shadows.Pcss`，所以装好后默认是 PCF。

## 验收

沙盒、隔离桌面、单块 RTX 4060 Ti；本机同时有其他会话的负载。

| # | 项目 | 结果 |
|---|---|---|
| R1 | 静态测试 | 通过：303/303；meson 128/128 |
| R2 | 工厂清屏门禁 `--extent`、`--annotations`（Lighting 记录变了）和绘制批门禁 | 通过（第二轮）。第一轮绘制批门禁 ok，但 `--extent` 和 `--annotations` 停在门禁自己构建的协议测试 wire32：13 项失败，都是 Lighting 记录里手数的字段偏移（新字段插在 140/144 之后，后面全部后移 4 字节，长度 492→496）；这个测试不在 meson 里，开发时没跑到。改好（2c0cf59，并新增一项：140 处 PCSS 关、144 处软阴影程度 1.0），wire32/wire64 1,464,447 项 0 失败。第二轮：`--extent` ok、画面全等；`--annotations` ok、画面全等 |
| R3 | 沙盒：失落神庙，1.31.01 对 1.31.02，64 位和单进程各一局（60 秒），1.31.02 跑默认（PCF）和 `Shadows.Pcss=1` 两种 | 通过：6 局 0 错误。最后一帧对 1.31.01：开 PCSS 的 1.31.02 平均差 64 位 0.38 级（p99 5.7）、单进程 0.15 级（p99 2.3），和 1.31.01 一样；默认 PCF 0.62（p99 16.0）/ 0.58（p99 12.3），差在阴影边缘。日志：默认局没有“PCSS softness”行，开 PCSS 的局 `angle=1 deg search=12 min=0.75 max=16` |
| R4 | 沙盒：候选包的渲染进程停止报告 | 通过。结束渲染进程：`kind=host-exited hostExit=99`、`version=WarVK 1.31.02`、`gpu=NVIDIA GeForce RTX 4060 Ti driver=NVIDIA 621.1.0`，报告也在运行日志文件夹里，探针照常解析。第 900 次 Present 模拟设备丢失：设备丢失的标题，`deviceLost=yes`、`hostFailure=host fault gpu-or-window-terminal result=0x88760868`，弹窗出现、被探针点掉后游戏以 0xE0574B01 结束 |
| R5 | Ctrl+F1 面板里的“软阴影程度”滑块 | 未在沙盒看到（面板快捷键读真实键盘状态）；留给用户在 `E:\Work\War3` 里看 |

## 已知问题

- 部分新的 KK 地图在 KK 自己的插件（War3Plugin 的 JASS 虚拟机报告器）里崩溃，同 1.31.00。
- 12-19 一位玩家的 Intel Iris Xe（驱动 101.7095）在 1.31.00 下开局约 10 秒丢失 Vulkan 设备；本机没有 Intel 显卡，
  无法复现。本版只是让报告带上足够的信息。
