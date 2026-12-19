# WarVK v1.31.02 — 阴影默认 PCF、软阴影程度滑块、设备丢失不再卡死

小版本：阴影默认改回 PCF（边缘清晰），软阴影改成一个看得懂的滑块；64 位渲染在显卡设备丢失时不再卡死，渲染进程停止的
报告带上显卡、驱动和失败原因。Shader API 1.2.0、JASS wire `warvk:v1` 不变，现有地图脚本不用改。

## 默认设置

- **阴影默认用 PCF。** 1.31.00 起默认的软阴影（PCSS）有玩家觉得太虚，现在默认改回 PCF，边缘清晰。想要软阴影：
  Ctrl+F1 面板“阴影方案”选“PCSS（软阴影）”，或在 `WarVK\settings.ini` 写 `Shadows.Pcss=1`。已经在 `settings.ini`
  里存过 `Shadows.Pcss` 的玩家，按自己存的值。

## 改进

- **软阴影程度。** PCSS 打开后，Ctrl+F1 面板里多了一个“软阴影程度”滑块（0.25～3，默认 1.00，`settings.ini` 里是
  `Shadows.PcssSoftness`）：越往右影子边缘越虚，离投影物体越远越虚，贴着物体的地方仍然清晰。1.00 与 1.31.00/1.31.01
  的软阴影相同；0.50 约为一半，2.50 约为 2.5 倍（边缘最多虚化约 1 米）。64 位渲染下拖动立即生效。原来面板里的
  “PCSS 搜索半径/最小半径/最大半径/深度缩放”在 1.31 的世界尺度半影下不起作用，现在不再显示。
- **渲染进程停止的报告。** `WarVK\Log\render-host-lost.txt` 现在写明 WarVK 版本、显卡型号和驱动版本、是不是显卡
  设备丢失、渲染进程自己记下的失败原因和它日志的最后 12 行，并在这次运行的日志文件夹（`WarVK\logs\<时间>-<进程号>`）
  里放一份；弹窗请玩家把这个文件夹整个打包发来。显卡设备丢失时，弹窗的标题和建议也改成对应的说法（更新显卡驱动）。

## 修复

- **64 位渲染在显卡设备丢失时卡死。** 显卡驱动在某次画面提交里丢了设备时，64 位进程记下了错误并退出，但游戏这一侧
  只在下一次画面提交开始时才查它，而游戏此后只在后台轮询、不再提交画面，于是既不弹窗也不退出，画面停住、没有声音。
  现在游戏查询设备状态、重置设备或画面提交返回“设备丢失”时，就会弹出“渲染进程已停止”并结束这局游戏。
- Vulkan 校验层报的一处用法错误（水面深度那一步给固定步长的管线又传了顶点步长）改掉了。

## 安装

完全退出游戏和编辑器，备份旧的 `d3d9.dll`，把 **WarVK-1.31.02-win32.zip** 的全部内容解压到 `war3.exe` 同级目录，
覆盖旧版本的文件：`war3.exe` 旁边应当直接有 `d3d9.dll` 和 `WarVK` 文件夹（里面有 `x64`）。`d3d9.dll` 和
`WarVK\x64` 里的文件必须一起换（本版转发层和 64 位进程之间的记录多了一个字段）。只支持 Warcraft III 1.27a / 32 位，
需要 64 位 Windows 10/11。用过 `WarVK_LockD3D9.cmd` 的，更新前先运行 `WarVK_UnlockD3D9.cmd`。作者包的接口和
1.31.00 相同。

## 验证范围（请如实阅读）

- 正式 DLL 通过断言开启的 CPU 测试 128/128、全量静态脚本 303/303、正式配置审计与精确 no-work 检查。64 位宿主在本版
  冻结源码里构建，前端由本版源码构建。
- 渲染门禁：原版 x86 渲染与 64 位转发执行同一组 D3D9 调用，逐像素比对一致（范围、数据层记录、绘制批三组）。
- 沙盒：Lost Temple 上 1.31.01 与 1.31.02 两种方式各一局，1.31.02 另跑一局打开 PCSS，0 错误；打开 PCSS 的 1.31.02 与
  1.31.01 画面一致，默认 PCF 只在阴影边缘不同。软阴影程度 0.50 / 1.00 / 2.50 截图对比，逐级变虚。
- 设备丢失：沙盒里用测试开关在第 900 次画面提交模拟设备丢失，1.31.01 停住不动，1.31.02 弹窗并结束；结束渲染进程时
  报告带上版本、显卡和驱动。测试开关只在 AutoTest 的隔离沙盒里有效，玩家的游戏碰不到。
- 开着 Vulkan 校验层跑一整局 Lost Temple，没有错误。
- **没覆盖的：** Ctrl+F1 面板里的新滑块没有在自动化里截图（面板快捷键读真实键盘状态）；真实的显卡驱动崩溃没有复现
  （只用测试开关模拟）；Intel/AMD 显卡、混合联机、战役存档读档（同 1.31.00）。12-19 一位玩家在 1.31.00 下遇到 Intel
  Iris Xe 开局约 10 秒设备丢失，本版没有修它的原因，只让报告带上足够的信息。完整边界见 `docs/RELEASE_1.31.02.md`。

---

WarVK 1.31.02 makes PCF (sharp shadow edges) the default again; soft shadows (PCSS) are one click away in the
Ctrl+F1 panel, with a new 软阴影程度 (softness) slider, `Shadows.PcssSoftness` in `settings.ini` (0.25 to 3,
1.00 = the 1.31.01 look). Under 64-bit rendering a lost GPU device now shows the "渲染进程已停止" dialog and
closes the game instead of freezing it, and the report names the WarVK version, GPU, driver and the failure,
with a copy in the run's log folder. Shader API 1.2.0 and the JASS wire `warvk:v1` are unchanged. Replace
`d3d9.dll` and `WarVK\x64` together (the record between them grew); back up your DLL and exit the game first.
Verified in isolated automation on one NVIDIA GPU; the device loss was simulated, not a real driver crash.
