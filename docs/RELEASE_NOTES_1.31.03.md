# WarVK v1.31.03 — 单位再多也不撕裂、水里有倒影、水流方向自己定

小版本：单位太多时模型不再撕裂，水里有了船、单位和建筑的倒影，水往哪边流、流多快可以自己拖圆盘定。
Shader API 1.2.0、JASS wire `warvk:v1` 不变，现有地图脚本不用改。

## 新功能

- **水里的模型倒影（64 位渲染）。** 船、单位、飞行单位、建筑、岸边的树和悬崖都会照进水里，随波纹轻轻晃动，
  崖后面的东西会被悬崖的倒影挡住。Ctrl+F1 面板
  “水面”里的“模型倒影”滑块调强弱（0～1，默认 0.50，0 关闭；`settings.ini` 里是 `Water.ModelReflection`）。独立显卡
  默认有，要开着阴影。倒影按画面里面积最大的那一层水面算，镜头移到另一层水面时先淡出再淡入；火焰、光环、烟不进倒影。
- **水流圆盘（64 位渲染）。** Ctrl+F1 面板“水面”里多了一个圆盘：从圆心往外拖，指向哪边水就往哪边流，离圆心越远流得
  越快，拖回圆心水面静止。上北下南，和游戏默认视角一致；按住 Ctrl 对齐 15°。它取代了“波纹速度”滑块，设置自动保存
  （`Water.FlowDirection`、`Water.WaveSpeed`）。没动过圆盘时，独立显卡的水面流向和 1.31.02 一样；核显以前固定朝左流，
  现在默认和独显一致。

## 修复

- **大量单位同屏时模型撕裂。** 1.27a 每帧所有模型共用 30,000 格骨骼矩阵，同屏大约 680 个步兵就会用完，之后前面的单位
  会拿别人的骨骼去画：黑色尖刺扫过屏幕、单位消失。现在放大到 60,000 格，多占约 1.4 MB，单进程和 64 位渲染都有效。
  `WARVK_LARGE_BONE_POOL=0` 恢复游戏原来的大小。
- **单进程方式的大几何体。** 1.31.00 的说明说超过 16,384 顶点的几何体单进程也能画，其实只接了 64 位方式：单进程下会画坏，
  那一帧的影子也会丢。现在补上，代价是单进程方式下游戏能用的低 2 GB 内存少约 16 MB。`WARVK_LARGE_GEOSETS=0` 恢复原来的大小。

## 安装

完全退出游戏和编辑器，备份旧的 `d3d9.dll`，把 **WarVK-1.31.03-win32.zip** 的全部内容解压到 `war3.exe` 同级目录，
覆盖旧版本的文件：`war3.exe` 旁边应当直接有 `d3d9.dll` 和 `WarVK` 文件夹（里面有 `x64`）。`d3d9.dll` 和
`WarVK\x64` 里的文件必须一起换。只支持 Warcraft III 1.27a / 32 位，需要 64 位
Windows 10/11。用过 `WarVK_LockD3D9.cmd` 的，更新前先运行 `WarVK_UnlockD3D9.cmd`。作者包的接口和 1.31.00 相同。

## 验证范围（请如实阅读）

- 正式 DLL 通过断言开启的 CPU 测试 131/131、全量静态脚本 303/303、正式配置审计与精确 no-work 检查。64 位渲染进程在本版
  冻结源码里构建；转发层（`warvk-d3d9-front.dll`）没有改动，和 1.31.02 是同一个文件。
- 渲染门禁：原版 x86 渲染与 64 位转发执行同一组 D3D9 调用，逐像素比对一致（范围、数据层记录、绘制批三组）。
- 沙盒：1,200 个步兵同屏（每帧 5.3 万个骨骼矩阵）两种方式都不撕裂；16,000～30,000 顶点的几何体两种方式都画对；模型倒影开和关、
  水流圆盘的面板截图都检查过；崖后面的树在水里被悬崖挡住；镜头在两层高低不同的水面之间移动时，倒影淡出再淡入。
- 沙盒长时间运行：官方 8 人图 Gold Rush 上连续战斗两局，每局 4 分钟，0 错误，内存没有持续上涨。
- 沙盒：Lost Temple 上 1.31.02 与 1.31.03 两种方式各一局对比，0 错误；渲染进程意外停止和模拟的显卡设备丢失，都正常弹窗并留下报告。
- 真人试玩：一局约 4 分钟（64 位渲染），日志 0 错误；按试玩的意见把地面和悬崖也加进了倒影，加完之后的版本在沙盒里重新验收过。
- **没覆盖的：** 真人从头到尾打完的一整局；联机；Intel/AMD 显卡和核显；战役存档读档；空闲机器上的精确性能（测试时电脑同时在做
  别的事；模型倒影大约多 0.05～0.1 毫秒显卡时间，地面和悬崖再让每帧多 0.1～0.3 毫秒）。完整边界见 `docs/RELEASE_1.31.03.md`。
- **已知问题：** 电脑很忙时，64 位渲染可能刚启动就退出（显卡初始化超过 5 秒），再开一次就好；1.31.00 起就有。

---

WarVK 1.31.03: models no longer tear when very many units are in view (the game's ring of 30,000 bone matrices per
frame now holds 60,000, in both the single-process and the 64-bit mode); ships, units, flyers, buildings, trees and cliffs are
mirrored in the water (64-bit rendering, on by default on discrete GPUs, the 模型倒影 slider under 水面 in the Ctrl+F1
panel, `Water.ModelReflection`); a dial there sets which way and how fast the water flows (`Water.FlowDirection`,
`Water.WaveSpeed`); geosets over 16,384 vertices now also draw in the single-process mode. Shader API 1.2.0 and the
JASS wire `warvk:v1` are unchanged. Replace `d3d9.dll` and `WarVK\x64` together; back up your DLL and exit the game
first. Verified in isolated automation on one NVIDIA GPU, not in a full game played by hand.
