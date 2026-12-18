# WarVK v1.31.01 — KK 开局画面修复

小版本：修好 KK 对战平台开局全屏图在 64 位渲染下是黑的。只改了 64 位渲染的转发层和 64 位进程；单进程方式、
默认设置、Shader API 1.2.0、JASS wire `warvk:v1` 都不变，现有地图脚本不用改。

## 修复

- **KK 对战平台开局画面是黑的。** 《我在峡谷打僵尸》等地图开局时，全屏图在 64 位渲染下整屏是黑的，单进程方式
  正常。原因：地图把单位头像框挪到了屏幕外面，游戏照常为头像设视口；64 位渲染的转发层按 D3D9 文档的规则拒收
  超出画面的视口，沿用了上一个全屏视口，头像先画的一块不透明黑底就铺满了整个屏幕。单进程方式（DXVK）对任何
  视口都照收，所以那边一直正常。现在转发层也照收任何视口，64 位进程只画落在画面里的部分，完全在画面外的什么
  也不画。KK 实机确认开局画面正常，同一张图的阴影也正常（1.31.00 的 KK 阴影修复这次在实机上确认了）。
- 超出画面的视口会在 `WarVK\logs` 里本次启动的 `game.stderr` 记下前 8 个，便于以后排查。

## 安装

完全退出游戏和编辑器，备份旧的 `d3d9.dll`，把 **WarVK-1.31.01-win32.zip** 的全部内容解压到 `war3.exe`
同级目录，覆盖 1.31.00 的文件：`war3.exe` 旁边应当直接有 `d3d9.dll` 和 `WarVK` 文件夹（里面有 `x64`）。
只支持 Warcraft III 1.27a / 32 位，需要 64 位 Windows 10/11。用过 `WarVK_LockD3D9.cmd` 的，更新前先运行
`WarVK_UnlockD3D9.cmd`。作者包的接口和 1.31.00 相同。

## 验证范围（请如实阅读）

- 正式 DLL 通过断言开启的 CPU 测试 128/128、全量静态脚本 303/303、正式配置审计与精确 no-work 检查；
  `d3d9.dll` 与 1.31.00 只差版本字符串。64 位宿主在本版冻结源码里构建，前端由本版源码构建。
- 渲染门禁：原版 x86 渲染与 64 位转发执行同一组 D3D9 调用，逐像素比对一致；新增检查：空视口和整个在画面外的
  视口被接受，且不改动画面里的任何像素；仍然拒绝深度范围不合法的视口。
- 沙盒：Lost Temple 上 1.31.00 与 1.31.01 两种方式各一局，0 错误，画面一致。
- KK 实机：修复构建在《我在峡谷打僵尸》上从房间新开两局，开局画面完整；正式包本身没有再在 KK 上跑。
- **没覆盖的：** 其他把界面挪到屏幕外的 KK 地图；混合联机、战役存档读档、AMD/Intel 显卡（同 1.31.00）。
  完整边界见 `docs/RELEASE_1.31.01.md`。

---

WarVK 1.31.01 fixes the black start screen on the KK platform under 64-bit rendering. The map moves the unit
portrait off screen; the 64-bit renderer's front end refused such a viewport (as the D3D9 documentation
allows), kept the full-screen one, and the portrait's opaque black backing covered everything. It now takes
any viewport, as the single-process mode always did, and draws only the part inside the screen. Nothing
else changed: defaults, Shader API 1.2.0 and the JASS wire `warvk:v1` are the same. Extract the whole zip next
to `war3.exe` over 1.31.00; back up your DLL and exit the game first. Verified on KK with 我在峡谷打僵尸 and
in isolated automation on one NVIDIA GPU.
