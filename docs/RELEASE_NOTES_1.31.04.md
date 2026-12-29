# WarVK v1.31.04 — 影子不再突然消失，低视角更快

小版本：单位走出画面以后影子不再突然消失，镜头拉得很高时影子都在，低视角快了不少；模型撕裂的上限再提高一倍，还能自己调。
Shader API 1.2.0、JASS wire `warvk:v1` 不变，现有地图脚本不用改。

## 新功能

- **画面外单位的影子。** 单位（还有建筑、物品、特效、树）走出画面以后，只要影子还落在画面里，它就继续动、继续投影，影子也离开画面
  才放掉。只影响画什么：血条、选取、战争迷雾和联机同步不变，迷雾里的单位连影子也不会露出来。单进程和 64 位渲染都有。
  Ctrl+F1 面板“内置渲染设置”里的“保留画面外单位的影子”可以关掉（`Shadows.FromOutsideView`）。花草、石头这类小装饰物还是老样子。
- **不画被挡住的物体（64 位渲染）。** 镜头压低以后，被墙、山或建筑完全挡住的地形和装饰物不再画，也不再投影。《沉沦之城》俯角 2°
  看向全城时 39 → 62 帧；平常的俯视角几乎没有东西互相遮挡，帧数不变。面板里是“不画被挡住的物体”（`Performance.OcclusionCulling`）。
- **模型抗撕裂的倍数可以自己调。** 默认从原版的 2 倍提高到 4 倍（约够同屏 1,400 个普通单位，占内存 5.5 MB），面板里能选
  1、2、4、8、16 倍，下面写着能放多少单位、占多少内存。改动在重启游戏后生效（`Performance.BonePool`）。

## 修复

- **镜头拉高以后影子整片消失。** 影子的范围现在跟着镜头走；投影的物体太多时先放弃屏幕上最小的影子，其余的保持完整；单进程渲染
  不再为每个物体复制一整块顶点缓冲，平常也更快（《沉沦之城》默认视角 202 → 275 帧）。
- **电脑很忙时，64 位渲染偶尔刚启动就退出。** 显卡驱动初始化超过 5 秒时，游戏会一声不响地退出（1.31.00 起就有）；现在最多等 25 秒。
- **单进程渲染在单位很多时偶尔整个卡死。** 画面停住、声音也停，只能结束进程；电脑越忙越容易碰到。1.21.00 起就有，64 位渲染
  （默认）不受影响。
- **1.27b 被当成 1.27a。** 现在只认 1.27a；别的版本只做普通的画面转换，没有光影，日志里写明原因。

## 安装

完全退出游戏和编辑器，备份旧的 `d3d9.dll`，把 **WarVK-1.31.04-win32.zip** 的全部内容解压到 `war3.exe` 同级目录，
覆盖旧版本的文件：`war3.exe` 旁边应当直接有 `d3d9.dll` 和 `WarVK` 文件夹（里面有 `x64`）。`d3d9.dll` 和
`WarVK\x64` 里的文件必须一起换。只支持 Warcraft III 1.27a / 32 位，需要 64 位
Windows 10/11。用过 `WarVK_LockD3D9.cmd` 的，更新前先运行 `WarVK_UnlockD3D9.cmd`。作者包的接口和 1.31.00 相同。

## 验证范围（请如实阅读）

（待补）

---

WarVK 1.31.04: a unit that walks out of the picture keeps its shadow until the shadow itself has left (both modes, the
保留画面外单位的影子 box in the Ctrl+F1 panel, `Shadows.FromOutsideView`); shadows no longer vanish when the camera is raised or
when very many units are in view; with a low camera, 64-bit rendering leaves out ground and doodads that are completely hidden
(`Performance.OcclusionCulling`); the pool of bone matrices is four times the game's by default and can be set from 1 to 16
times (`Performance.BonePool`, after a restart); 64-bit rendering no longer quits when the graphics driver needs more than
five seconds to start; single-process rendering no longer freezes for good with very many units in view (a deadlock since
1.21.00); Warcraft III 1.27b is no longer taken for 1.27a. Shader API 1.2.0 and the JASS wire `warvk:v1` are
unchanged. Replace `d3d9.dll` and `WarVK\x64` together; back up your DLL and exit the game first. Verified in isolated
automation on one NVIDIA GPU, not in a full game played by hand.
