# WarVK 1.31.05 发布范围与证据

1.31.04（tag `v1.31.04`，54168ae 树）之后的修复版。用户 12-29 说“准备 1.31.05”。打 tag、推 main、发 GitHub Release 要用户在
对话里明说。

## 起点与范围

- 发布分支 `warvk-1.31.05-release`，从 main 38b6806（1.31.04 的发布记录）往上依次是：
- 8efd194：1.31.04 发布记录的补正，只有文档。
- a8f5bf2“attached effects are updated again”：1.31.04 用挂载特效自己的位置（相对单位，在 0,0,0 附近）判断它在不在画面里，镜头
  不在地图中央时它们都不再更新，停在出生动画的开头。现在只判断精灵树的根。起因：玩家反馈“04 版本有特效无法显示或者显示不全”。
- 898797a“The stock World Editor draws through Windows' own Direct3D”：1.27a 自带的 `WorldEdit.exe` 会加载游戏目录里的 `d3d9.dll`，
  视图全黑、布局错乱；认出编辑器（有 Storm.dll 没有 Game.dll，或者按文件名）就转交系统目录的 `d3d9.dll`。
- db38fc8“decorations, and things drawn larger”：装饰物走出画面后影子留着；单位按实际画出来的大小判断（`SetUnitScale` 和物体数据里
  的缩放）。起因：玩家反馈“保留画面外的影子貌似并没有完善”。说明和数字在 `docs/OFFSCREEN_SHADOWS.md`。
- 版本号 1.31.05（meson、version.h、版本资源 1,31,5,0、RELEASE、JAPI 字符串、打包脚本、配置审计）。
  Shader API 1.2.0、JASS wire `warvk:v1`、JASS 命令表不变。
- 前端不换：`tools/render_host` 从 f8a0269 起没有改动，打包脚本仍固定 1.31.04 的那一份（未剥离 1,288,704 B / `2DC00DEF…814598`）。
  64 位渲染进程的源码也没有功能改动，只因版本号重编。

不收入：分支 `warvk-dev-water-glass`（镜面水的试验），同 1.31.04。

## 开发期证据（12-29，开发构建，沙盒）

- 特效：失落神庙出生点 24 个原版特效，1.31.04 两种方式都不对，修好后两种方式都对；db38fc8 之后又在 64 位渲染下复查一次。
- 编辑器：真实桌面上原版 `WorldEdit.exe`，地形、单位、小地图、状态栏都正常。
- 影子：装饰物大教堂在画面外（同一局里开关对比）、放大 3 倍的城堡走出画面（新旧对比），两种方式都看过。
