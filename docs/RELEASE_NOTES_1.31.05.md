# WarVK v1.31.05 — 特效不再卡住，画面外的影子补全了

修复版，用 1.31.04 的玩家建议更新。Shader API 1.2.0、JASS wire `warvk:v1` 不变，现有地图脚本不用改。

## 修复

- **特效不显示、只显示一半（1.31.04）。** 镜头不在地图中央时，挂在单位身上的特效（魔法护盾、光环、状态效果、地图脚本加的）会停在
  刚出现的一瞬间：护盾只有一条边，光环不转，有些完全看不见。单进程和 64 位渲染都受影响，都修好了。
- **装饰物走出画面，影子也留着了。** 1.31.04 只管单位、建筑、物品、特效和树，用装饰物摆的大教堂、石柱、雕像一出画面，影子还是
  整个消失。现在影子还落在画面里就继续画，影子也离开画面才放掉。
- **放大过的建筑不再提前消失。** 游戏判断“在不在画面里”时不算缩放：放大 3 倍的城堡还有一截在画面里，就连影子一起不见了。现在按
  画出来的大小判断。
- **原版世界编辑器黑屏。** `d3d9.dll` 放在游戏目录里时，1.27a 自带的 `WorldEdit.exe` 视图全黑、窗口布局错乱（YDWE 不受影响）。
  现在编辑器会直接用 Windows 自己的 Direct3D 9，和没装 WarVK 时一样。

装饰物和放大过的建筑这两项归“保留画面外单位的影子”管（Ctrl+F1 面板“内置渲染设置”，`Shadows.FromOutsideView`），嫌慢可以关掉。

## 安装

完全退出游戏和编辑器，备份旧的 `d3d9.dll`，把 **WarVK-1.31.05-win32.zip** 的全部内容解压到 `war3.exe` 同级目录，
覆盖旧版本的文件：`war3.exe` 旁边应当直接有 `d3d9.dll` 和 `WarVK` 文件夹（里面有 `x64`）。`d3d9.dll` 和
`WarVK\x64` 里的文件必须一起换。只支持 Warcraft III 1.27a / 32 位，需要 64 位
Windows 10/11。用过 `WarVK_LockD3D9.cmd` 的，更新前先运行 `WarVK_UnlockD3D9.cmd`。作者包的接口和 1.31.00 相同。

## 验证范围（请如实阅读）

- 正式 DLL 通过断言开启的 CPU 测试 137/137、全量静态脚本 303/303、正式配置审计与精确 no-work 检查。64 位渲染进程在本版
  冻结源码里构建；转发层（`warvk-d3d9-front.dll`）和 1.31.04 相同。
- 渲染门禁：原版 x86 渲染与 64 位转发执行同一组 D3D9 调用，逐像素比对一致（范围、数据层记录、绘制批三组）。
- 沙盒，两种渲染方式各一局：24 个原版特效、画面外的装饰物、放大 3 倍的城堡。原版世界编辑器打开失落神庙正常。
- 沙盒：1.31.04 的功能（拉高和压低视角、1,500 个单位同屏、面板、模型倒影、大几何体）都正常；官方 8 人图 Gold Rush 上连续战斗，
  两种方式各 4 分钟，0 错误，内存没有持续上涨；渲染进程意外停止和模拟的显卡设备丢失，都正常弹窗并留下报告。
- 速度：测试时电脑很忙，没有可靠的帧数对比。按游戏线程每帧用的 CPU 算，1.31.05 不比 1.31.04 慢。
- **没覆盖的：** 反馈问题的玩家用的地图；真人从头到尾打完的一整局；联机；Intel/AMD 显卡和核显；战役存档读档。完整边界见
  `docs/RELEASE_1.31.05.md`。
- **已知问题：** 画面外的悬崖和山坡，影子仍会和那块地面一起消失；单进程渲染在四周都是树的地方，“保留画面外单位的影子”
  每帧约多 1 毫秒。

---

WarVK 1.31.05: a fix release, recommended for everyone on 1.31.04. Effects attached to units (shields, auras, buffs,
`AddSpecialEffectTarget`) no longer stop in the first moment of their animation when the camera is away from the middle of the
map; doodads keep their shadows after leaving the picture; buildings enlarged by scaling no longer vanish early; the stock World
Editor no longer shows black views with `d3d9.dll` in the game's folder. Shader API 1.2.0 and the JASS wire `warvk:v1` are
unchanged. Replace `d3d9.dll` and `WarVK\x64` together; back up your DLL and exit the game first. Verified in isolated
automation on one NVIDIA GPU, not in a full game played by hand.
