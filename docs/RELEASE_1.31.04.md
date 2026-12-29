# WarVK 1.31.04 发布范围与证据

1.31.03（tag `v1.31.03`，0295cef 树）之后的小版本。用户 12-29 说“准备 1.31.04”。打 tag、推 main、发 GitHub Release 要用户在
对话里明说。

## 起点与范围

- 发布分支 `warvk-1.31.04-release`，从 main a144991（1.31.03 的发布记录）往上依次是：
- 32a9c27“the game leaves out what the picture hides”：64 位渲染下，被完全挡住的地形扇区和装饰物不再进游戏的绘制列表
  （起因 issue #5）。说明和数字在 `docs/OCCLUSION_CULLING.md`。
- 710d1ab“four times the game's by default, and a setting”：骨骼矩阵环默认 120,000 格，面板可选 1～16 倍（`Performance.BonePool`）。
- 40779d1“Shadows stay when the camera is raised”：影子范围跟着镜头、投影绘制上限 16,384 并先放弃最小的影子、单进程方式留住游戏的
  顶点环而不是整块复制。说明和数字在 `docs/SHADOW_RANGE_AND_BUDGET.md`。
- 7183629“Only 1.27a gets the hooks, not every 1.27”：按 PE 头或完整版本号认 1.27a，1.27b 只做普通转换。
- 17c7845“Shadows stay until they leave the view themselves”（4841e21 让 64 位渲染进程照样能编）：画面外单位的影子留到影子自己离开画面
  （`Shadows.FromOutsideView`）。说明和数字在 `docs/OFFSCREEN_SHADOWS.md`。
- f8a0269“The first reply may wait for the graphics driver”：转发层等显卡初始化那一条回答的上限 5 秒 → 25 秒，1.31.03 已知问题里
  留给这一版的那条。
- 238fcd3“A crowd keeps its shadows in the single process”：验收时发现，单进程下 1,500 个单位、开着“保留画面外单位的影子”时整屏没有
  影子。每帧工作量上限把“留住的整个顶点环”当成了每次绘制的顶点数；现在按实际用到的算，被拒掉时日志写明原因
  （`docs/SHADOW_RANGE_AND_BUDGET.md` 第 3 节）。
- 6601b11“The command stream thread never waits for the game's”：同一场验收里发现的死锁，1.21.00 起就有。单进程下游戏线程画世界时一直拿着
  “当前设备”的锁（`s_activePublicationMutex`），画到一半会等命令流线程腾出上传内存（`ThrottleAllocation`）；命令流线程每帧写飞行
  记录时（`RecordGpuFlightFrame`）也要拿同一把锁。两边互相等，进程零 CPU、不再响应。现在命令流线程用单独的一把小锁读那几个原子量
  （`QueryActiveDeviceDiagnostics`），`test_execution_services_static.py` 不许它再碰前一把。
- 版本号 1.31.04（meson、version.h、版本资源 1,31,4,0、RELEASE、JAPI 字符串、打包脚本、配置审计）。
  Shader API 1.2.0、JASS wire `warvk:v1`、JASS 命令表不变。
- 前端换了：打包脚本固定从 f8a0269 编的那一份（未剥离 1,288,704 B / `2DC00DEF…814598`）。记录格式没有变。

不收入：分支 `warvk-dev-water-glass`（镜面水的试验），同 1.31.03。

## 开发期证据（12-29，开发构建，沙盒）

- 低视角、拉高视角、画面外的影子：各自的说明文档里有同一局里开关对比的每帧耗时和画面对比。
- 骨骼矩阵：1,500 个混合单位同屏每帧 127,000 个，4 倍正好在边上，8 倍有余。
- 慢启动：渲染进程故意晚 8 秒（`WARVK_D3D9_HOST_TEST_INITIALIZE_DELAY_MS`，只在沙盒的隔离桌面上有效），旧前端一帧没画、游戏退出，
  新前端等到了，正常进图。
- 1.27b：手上没有真的 1.27b，用改了版本号和时间戳的 1.27a Game.dll 代替，两种方式都不装钩子、游戏照常画。
- 用户本机：12-29 09:06 装了开发构建（17c7845 加 4841e21，前端仍是 1.31.03 的）。

## 候选包

（待补）

## 验收

（待补）
