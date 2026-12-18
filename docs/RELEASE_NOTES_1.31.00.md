# WarVK v1.31.00 — 读档修复与更稳的阴影

和 Audastra 0.6.0 同步发布。修好了读档后光影失效，修了 KK 对战平台上 64 位渲染的黑屏和阴影不显示，太阳阴影
更稳、软阴影默认开启，另外给地图作者加了地表材质、镜头范围、远景装饰物、隐藏原生地面和大几何体
（Audastra 0.6.0 的 WarVK 插件会把它们写进地图）。Shader API 1.2.0、JASS wire `warvk:v1` 不变，现有地图脚本
不用改；JASS 命令新增 3 条。

## 主要变化

- **读档后光影失效，修好了。** 从主菜单“单人模式 → 装载存档”读档后，WarVK 的光影和阴影可能一直不生效
  （地图里没有电脑 AI、也没有等待中的触发器时）。现在读档后第一次画出世界时启动 WarVK，单进程和 64 位
  两种方式都覆盖，运行库也只启动一次。**致谢：** 原因由一位外部贡献者找到，并在 12 月 11 日提交了补丁；
  本版按同样的思路重写。
- **KK 对战平台（64 位渲染）。** 地图黑屏修好了：贴图上限 1024→16384，没上传过的贴图层级也能画
  （《我在峡谷打僵尸》实机确认）。阴影不显示也修了：KK 在世界画完后单独清的那次深度推迟到阴影之后
  （沙盒里验证，KK 实机还没确认）。**开局的全屏图仍是黑的，下个版本再查。**
- **太阳阴影更稳。** 1.30.00 的级联阴影跟着太阳转，现在固定在世界坐标上，太阳低到 2° 都不再转。在
  Lost Temple 的黄昏与 1.30.00 对比，阴影边缘的反复跳变少约 29%（太阳约 12.5°）到 71%（约 10°）。
  软阴影（PCSS）默认开启，64 位渲染下半影按世界尺度算；Ctrl+F1 面板里照旧可以换回 PCF。
- **点光。** 太阳阴影和描边都关掉时点光不再消失；点光阴影换投影对象时淡出淡入。
- **给地图作者。** 地表材质（`WarVK\materials.ini`：法线、ORM、细节色、分层细节、水面类型；64 位渲染）；
  `WarVKSetCameraLimits`、`WarVKSetFarDoodadTypes`、`WarVKSetTerrainHidden` 三个新 JASS 函数；超过
  16,384 个顶点的大几何体默认能画出来（单进程和 64 位都有效）。**没装 WarVK 的玩家仍然看不到大几何体**，
  给所有玩家的地图请保持每块不超过 16,000 顶点、48,000 索引。
- **实验：物理天空**（64 位渲染，默认关闭，`WarVK\settings.ini` 的 `[PlayerSettings]` 里写
  `physicalSky.enabled=1`）。编辑器实时联动是开发用的，默认关闭。
- KK 问题用的诊断默认关闭；需要时在 `WarVK\x64` 里放一个空文件 `diag.txt`，报完问题请删掉。

## 性能与内存

测试机 Ryzen 5 5600X、RTX 4060 Ti 16 GB，窗口 1902×963，光影为玩家默认设置。游戏自己的 2 GiB 地址空间里
还能分配的内存与 1.30.00 相同（差在 ±5 MiB 内）：Lost Temple 64 位 1555 MiB、单进程 1033 MiB；
《生与死》64 位 1045 MiB、单进程 480 MiB。帧率在 Lost Temple 和《生与死》上与 1.30.00 相当，没有可复现
的变慢；这一轮测试时本机还有别的任务在跑，个别偏低的轮次都和后台负载同时出现，所以这次不列绝对帧数。
软阴影在《生与死》上约占 1 帧。

## 安装

完全退出游戏和编辑器，备份旧的 `d3d9.dll`，把 **WarVK-1.31.00-win32.zip** 的全部内容解压到 `war3.exe`
同级目录：`war3.exe` 旁边应当直接有 `d3d9.dll` 和 `WarVK` 文件夹（里面有 `x64`）。只支持 Warcraft III
1.27a / 32 位，需要 64 位 Windows 10/11。用过 `WarVK_LockD3D9.cmd` 的，更新前先运行
`WarVK_UnlockD3D9.cmd`。地图作者另下载 author-kit（新增 3 个 JASS 函数的封装）。

## 验证范围（请如实阅读）

- 正式 DLL 通过断言开启的 CPU 测试 128/128、全量静态脚本 303/303、正式配置审计与精确 no-work 检查；
  64 位宿主在本版冻结源码里构建，前端由本版源码构建。
- 在单块 RTX 4060 Ti 的隔离自动化中通过：1.30.00 与 1.31.00 在三张图、两种方式下的画面对照（12 局，
  差别只在阴影边缘）；黄昏阴影闪烁对照；大几何体（16,000 与 20,000 顶点各一块）；内存与帧率对照；
  读档修复（主菜单冷启动读地图存档，1.30.00 一直不生效，1.31.00 两种方式都生效）；没装 WarVK 的原版
  游戏打开 Audastra 0.6.0 存的地图（脚本照常运行）；Audastra 0.6.0 编辑器视口与游戏的光影对照。
- **没覆盖的：** KK 实机上的阴影修复；一人装 WarVK、一人不装的混合联机（没有两台机器实测）；战役存档
  读档；AMD/Intel 显卡；真实桌面上的 Alt-Tab、改窗口大小、全屏。完整边界见 `docs/RELEASE_1.31.00.md`。

---

WarVK 1.31 ships together with Audastra 0.6.0. It fixes lighting that never started after loading a save
from the main menu (the cause was found by an outside contributor, thanks), the black map and missing
shadows on the KK platform under 64-bit rendering (the KK start screen is still black), and makes sun
shadows steadier: the cascades stay fixed in world space down to a 2° sun, with about 29–71% fewer
flickering shadow-edge pixels than 1.30.00 at dusk, and soft shadows (PCSS) are on by default. For map
authors: surface materials, three new JASS functions (camera limits, far doodads, hidden ground) and
geosets above 16,384 vertices (players without WarVK still cannot see those). Memory and frame rate match
1.30.00. Extract the whole zip next to `war3.exe`; back up your DLL and exit the game before upgrading.
Tested on one NVIDIA GPU in isolated automation; mixed WarVK/non-WarVK multiplayer and the KK shadow fix
have not been tested on real machines.
