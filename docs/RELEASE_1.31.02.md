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

## 候选包 RC1

（待填）

## 验收

（待填）

## 已知问题

- 部分新的 KK 地图在 KK 自己的插件（War3Plugin 的 JASS 虚拟机报告器）里崩溃，同 1.31.00。
- 12-19 一位玩家的 Intel Iris Xe（驱动 101.7095）在 1.31.00 下开局约 10 秒丢失 Vulkan 设备；本机没有 Intel 显卡，
  无法复现。本版只是让报告带上足够的信息。
