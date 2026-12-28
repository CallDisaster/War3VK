# 更新日志

## v1.31.03 - 2026-12-28

小版本：单位太多时模型不再撕裂，水里有了船、单位和建筑的倒影，水往哪边流、流多快可以自己拖圆盘定。
Shader API 1.2.0、JASS wire `warvk:v1` 不变，地图脚本不用改。

### 新功能

- **水里的模型倒影（64 位渲染）。** 船、单位、飞行单位、建筑、岸边的树都会照进水里。以前的“水面反射”只能映出屏幕上
  看得见的那一面，船底、狮鹫的肚子都不在屏幕上，所以几乎看不到倒影。现在画水之前，把水边和水上的模型按水面翻过来
  再画一遍，画进一张半尺寸的小图，水面从里面取倒影，随波纹轻轻晃动。地面和悬崖也一起翻过来画：水里照得出崖壁，
  也挡得住崖后面的树。Ctrl+F1 面板“水面”里的“模型倒影”滑块调强弱
  （0～1，默认 0.50，0 关闭；`settings.ini` 里是 `Water.ModelReflection`）。只在原位水面打开时有
  （独立显卡默认开），并且和原位水面一样要开着阴影。这一版：倒影按画面里面积最大的那一层水面算，别的高度的水面
  没有模型倒影，镜头从一层水面移到另一层时倒影先淡出、再在新的那层淡入；火焰、光环、烟这类特效不进倒影；在“阴影”里关掉投影的那类物体也没有倒影。
- **水流圆盘（64 位渲染）。** Ctrl+F1 面板“水面”里多了一个圆盘：从圆心往外拖，指向哪边水就往哪边流，离圆心越远
  流得越快，拖回圆心水面静止。上北下南，和游戏默认视角的屏幕一致；按住 Ctrl 对齐 15°，下面还有
  “向上/向下/向左/向右/恢复默认”。波纹、长浪、闪光、水底光斑和岸边白沫一起转向。地图或自己换的水面贴图有自己的
  流动方向时，用它把光影对上。设置自动保存（`settings.ini` 里是 `Water.FlowDirection`，向东 0、向北 90，
  和原有的 `Water.WaveSpeed`）；它取代了“波纹速度”滑块。没动过圆盘时，原位水面与 1.31.02 相同；
  核显默认用的后合成水面以前固定朝左流，现在同样听圆盘的，默认和独显一致（东偏北 15°）。

### 修复

- **大量单位同屏时模型撕裂。** 1.27a 每帧画的所有模型共用一个 30,000 格的骨骼矩阵池，先全部填好再画；超过以后从头
  覆盖，前面的单位就拿别人的骨骼去画：黑色尖刺扫过屏幕、单位消失（1,200 个步兵同屏要 53,300 格，约 680 个就到上限）。
  现在放大到 60,000 格，多占约 1.4 MB；只改核对过的 1.27a Game.dll，单进程和 64 位方式都有效。
  环境变量 `WARVK_LARGE_BONE_POOL=0` 恢复游戏原来的大小。
- **单进程方式的大几何体。** 1.31.00 放大顶点环和索引环时只接了 64 位方式，说明里写的“单进程也有效”不对：单进程下超过
  16,384 个顶点的几何体会写到缓冲区外面，那一帧的影子也会整个丢掉。现在单进程也放大，代价是游戏能用的低 2 GB
  内存少约 16 MB（64 位方式没有这个代价）；`WARVK_LARGE_GEOSETS=0` 恢复原来的大小。

## v1.31.02 - 2026-12-19

小版本：阴影默认改回 PCF（边缘清晰），软阴影改成一个看得懂的滑块；64 位渲染在显卡设备丢失时不再卡死，
渲染进程停止的报告带上显卡、驱动和失败原因。Shader API 1.2.0、JASS wire `warvk:v1` 不变，地图脚本不用改。

### 默认设置

- **阴影默认用 PCF。** 1.31.00 起默认的软阴影（PCSS）有玩家觉得太虚，现在默认改回 PCF，边缘清晰。
  想要软阴影：Ctrl+F1 面板“阴影方案”选“PCSS（软阴影）”，或在 `WarVK\settings.ini` 写 `Shadows.Pcss=1`。
  已经在 `settings.ini` 里存过 `Shadows.Pcss` 的玩家，按自己存的值。

### 改进

- **软阴影程度。** PCSS 打开后，Ctrl+F1 面板里多了一个“软阴影程度”滑块（0.25～3，默认 1.00，
  `settings.ini` 里是 `Shadows.PcssSoftness`）：越往右影子边缘越虚，离投影物体越远越虚，贴着物体的地方仍然清晰。
  1.00 与 1.31.00/1.31.01 的软阴影相同；0.50 约为一半，2.50 约为 2.5 倍（边缘最多虚化约 1 米）。
  64 位渲染下拖动立即生效。原来面板里的“PCSS 搜索半径/最小半径/最大半径/深度缩放”在 1.31 的世界尺度半影下
  不起作用，现在只在 `WARVK_PCSS_LIGHT_ANGLE=0`（旧模型）时显示。
- **渲染进程停止的报告。** `WarVK\Log\render-host-lost.txt` 现在写明 WarVK 版本、显卡型号和驱动版本、
  是不是显卡设备丢失、渲染进程自己记下的失败原因和它日志的最后 12 行，并在这次运行的日志文件夹
  （`WarVK\logs\<时间>-<进程号>`）里放一份；弹窗请玩家把这个文件夹整个打包发来。显卡设备丢失时弹窗的标题和
  建议也改成对应的说法（更新显卡驱动）。

### 修复

- **64 位渲染在显卡设备丢失时卡死。** 显卡驱动在某次画面提交（Present）里丢了设备时，64 位进程记下了错误并退出，
  但游戏这一侧只在下一次画面提交开始时才查它，而游戏此后只在后台轮询设备状态、不再提交画面，于是既不弹窗也不退出，
  画面停住、没有声音（12-18 在 NVIDIA 上遇到）。现在游戏查询设备状态、重置设备或画面提交返回“设备丢失”时
  就会弹出“渲染进程已停止”并结束这局游戏。沙盒里用测试开关在第 900 次画面提交时模拟设备丢失对比：
  1.31.01 一直停着，1.31.02 弹窗并结束。
- 校验层报的一处用法错误（水面深度那一步给固定步长的管线又传了顶点步长）改掉了；开着 Vulkan 校验层跑一整局
  Lost Temple 没有错误。

## v1.31.01 - 2026-12-18

小版本：修好 KK 对战平台开局全屏图在 64 位渲染下是黑的。只改了 64 位渲染的转发层和 64 位进程，
单进程方式、默认设置、Shader API 1.2.0、JASS wire `warvk:v1` 都不变。

### 修复

- **KK 对战平台开局画面是黑的。** 《我在峡谷打僵尸》等地图开局时，全屏图在 64 位渲染下整屏是黑的，
  单进程方式正常。原因：地图把单位头像框挪到了屏幕外面（比如在 1033 像素高的画面上从第 1144 行开始），
  游戏照常为头像设视口。转发层按 D3D9 文档的规则拒收超出画面的视口，于是沿用了上一个全屏视口；
  头像先画的一块不透明黑底就铺满了整个屏幕，把已经画好的开局图盖住。单进程方式（DXVK）对任何视口都照收，
  所以那边一直正常。现在转发层也照收任何视口，64 位进程只画落在画面里的部分，完全在画面外的什么也不画。
  KK 实机确认开局画面正常（同一张图的阴影也正常）。超出画面的视口会在 `WarVK\logs` 的 `game.stderr`
  里记下前 8 个，便于以后排查。

## v1.31.00 - 2026-12-17

和 Audastra 0.6.0 同步发布的版本。修好了读档后光影失效，修了 KK 对战平台上的两个问题，太阳阴影更稳，
另外给地图作者加了地表材质、镜头范围等新功能（Audastra 0.6.0 的 WarVK 插件会把它们写进地图）。
Shader API 1.2.0、JASS wire `warvk:v1` 不变，现有地图脚本不用改；JASS 命令新增 3 条。

### 修复

- **读档后光影失效。** 从主菜单“单人模式 → 装载存档”读档后，WarVK 的光影和阴影可能一直不生效。
  原因：WarVK 等游戏执行地图脚本时才启动自己的运行库，而读档不会重新执行地图的初始化脚本；地图里
  没有电脑 AI、也没有等待中的触发器时，就一直等不到。现在读档后第一次画出世界时，WarVK 先记下这件事，
  等这一帧画完再启动运行库；单进程和 64 位两种方式都覆盖。原来就会自己启动的情况不受影响，运行库也
  只启动一次。读档后的头几秒，阴影也不再被反复重置。
  **致谢：** 原因由一位外部贡献者找到，并在 12 月 11 日提交了补丁；本版按同样的思路重写。
- **KK 对战平台上地图黑屏（64 位渲染）。** 贴图尺寸上限从 1024 提到 16384；从没上传过某些层级的
  贴图也能画出来。《我在峡谷打僵尸》在 KK 上实机确认能正常显示。
- **KK 对战平台上阴影不显示（64 位渲染）。** KK 在世界画完后会单独清一次深度，阴影因此整片画不出来。
  现在这种只清深度的操作推迟到阴影画完以后再做，游戏之后画的内容不变。环境变量
  `WARVK_D3D9_HOST_DEFER_DEPTH_CLEAR=0` 可关。沙盒里验证过，KK 实机还没确认。
- **点光。** 地图把太阳阴影和描边都关掉时，点光不再跟着消失；点光阴影换投影对象时淡出淡入（各 0.35 秒），
  不再在一帧里突然亮出一块。

### 阴影

- **太阳移动时，阴影边缘闪得少了。** 1.30.00 的级联阴影跟着太阳转，太阳一动，阴影边缘就在阴影贴图的格子上
  滑动。现在改为固定在世界坐标上的斜向贴合，太阳低到 2° 都用它。在 Lost Temple 的黄昏（打开真实影长）与
  1.30.00 对比，阴影边缘逐像素的反复跳变：太阳约 12.5° 时少约 29%，约 10° 时少约 71%（各两局）。
  环境变量 `WARVK_CSM_OBLIQUE=0` 恢复旧方式。
- **软阴影（PCSS）默认开启。** 64 位渲染下半影按世界尺度算（光源角半径 1°），远近一致。Ctrl+F1 面板里
  照旧可以换回 PCF；`WarVK\settings.ini` 里写 `Shadows.Pcss=0` 也可以。

### 地图作者

- **地表材质（64 位渲染）。** 地图里放一份 `WarVK\materials.ini` 和贴图，就能给装饰物类型配法线图和
  ORM 图，宿主按 GGX 着色。还支持细节色、分层细节和水面类型；地图上的装饰物按 `war3map.doo` 里的
  摆放位置匹配。
- **镜头范围。** `WarVKSetCameraLimits(maxDistance, nearClip)`：远距上限 10000–400000，近裁剪 1–100。
- **远景装饰物。** `WarVKSetFarDoodadTypes("ARrk,LRrk")`：列出的装饰物类型，所在的地形分区离开视野后
  也照样画（游戏原本会按分区剔掉）。
- **隐藏原生地面（64 位渲染）。** `WarVKSetTerrainHidden(true)`：不画游戏自己的地面，供用自建地形模型的地图使用；地形仍然用于寻路和镜头高度。
- **大几何体。** 1.27a 不画超过 16,384 个顶点或 49,152 个索引的几何体（模型缺一块，或撕成格子）。
  WarVK 默认把游戏的动态顶点环放大到 32,768 个顶点、98,304 个索引，这些几何体就能画出来；只改核对过的
  1.27a Game.dll，单进程和 64 位方式都有效。**没装 WarVK 的玩家仍然看不到这些几何体。**
  环境变量 `WARVK_LARGE_GEOSETS=0` 恢复游戏原来的上限。
- **编辑器实时联动（开发用，默认关闭）。** 供 Audastra 测试地图时使用：环境变量 `WARVK_LIVELINK=1`，或
  `WarVK\warvk.ini` 的 `[Dev]` 里写 `LiveLink=1`。

### 画面（实验）

- **物理天空（64 位渲染，默认关闭）。** `WarVK\settings.ini` 的 `[PlayerSettings]` 写 `physicalSky.enabled=1`：
  用光谱天空替换游戏的天空盒，带太阳光晕和曝光适应；再写 `physicalSky.clouds=1`，地图里最大的那个
  扁平雾盒会当作云海。

### 诊断

- KK 问题用的深度和大贴图诊断默认关闭。需要时在 `WarVK\x64` 里放一个空文件 `diag.txt`（对战平台自己
  启动 war3.exe 时用这个办法），或者用 `WarVK_EvidenceStart.cmd diag` 启动。打开后大约每 600 个场景
  要等一次显卡，会轻微卡顿，报完问题请删掉。
- `WarVK_EvidenceStart.cmd` 会把游戏参数原样传过去（`diag` 除外）。

### 64 位渲染的文件

- 前端 `warvk-d3d9-front.dll` 带上了贴图上限和未上传层级两处修正，重新构建；它和宿主之间的记录格式
  不变。宿主 `warvk-d3d9-host.exe` 也从本版源码构建。

### 已知问题

- KK 对战平台上，开局的全屏图仍是黑的，还在查。
- 读档修复在沙盒里验证的是地图存档：一份没有 AI、读档后不再执行脚本的存档，1.30.00 一直不生效，
  1.31.00 两种方式都生效。战役存档还没测过，外部贡献者用战役存档验证过他自己的版本。

## v1.30.00 - 2026-11-21

大版本：64 位渲染。Vulkan 渲染（DXVK、显卡驱动、阴影和后处理）移到一个独立的 64 位进程，魔兽争霸
自己的 32 位地址空间里只剩游戏和一个很薄的转发层，大地图不容易再因内存不足崩溃。同时带来按类别的
阴影设置、太阳圆盘、重新调过的一天光色、新的水面，以及战役过场和迷雾的一批修复。
Shader API 1.2.0、JASS wire `warvk:v1` 不变，现有地图脚本不用改。

### 64 位渲染（新增，默认开启）

- **怎么启用。** 玩家包里除了 `d3d9.dll`，还有 `WarVK\x64\` 文件夹（`warvk-d3d9-front.dll`、
  `warvk-d3d9-host.exe`、`dxvk.conf`）。三者都在时自动启用，游戏运行时任务管理器里多一个
  `warvk-d3d9-host.exe`，不需要另外启动任何程序。删除或改名 `WarVK\x64`，就回到和 1.22.03 一样的
  单进程方式。64 位进程没能启动时也自动退回单进程方式，原因写在 `WarVK\logs\<本次启动>\fallback.txt`。
- **省下的地址空间。** 同一台机器、同一张图、进图后的稳定状态，游戏低 2 GiB 里还能用的空间：
  Lost Temple 1033 → 1556 MiB，大地图《生与死》481 → 1048 MiB；比游戏自带的 OpenGL 方式还多约
  230–240 MiB。光影全开的帧率是单进程的 1.6–2.1 倍（Lost Temple 227 → 443、EchoIsles 153 → 317、
  《生与死》43 → 67 帧，测法见 README 的性能报告）。单进程方式下 32 位进程里的 Vulkan/显卡驱动映像（约 132 MiB）、驱动和 DXVK 的内存
  （约 230 MiB）、64 MiB 共享视图和 31 个线程，在 64 位方式下都不在游戏进程里了。
- **控制台的渲染统计**（Ctrl+F1 → 渲染统计）：魔兽地址空间进度条（越接近满越红，“低 2 GiB”是游戏
  自己能用的部分）、64 位进程的内存和显存、宿主的帧率、绘制数和阴影状态。
- **性能日志**：在控制台里开始、结束，按帧记录 CPU/GPU 时间和阴影开销，文件在 `WarVK\Evidence`。
- **画面取证（默认关闭）**：用来抓阴影撕裂等偶发画面问题，开着时缓存最近的画面（最多占 1 GiB
  显存，且不超过显存的八分之一），每帧多约 0.4 ms。需要时用玩家包里的 `WarVK_EvidenceStart.cmd`
  启动游戏，看到问题按 Ctrl+Shift+C，文件在 `WarVK\Evidence`。
- 开销：日志只保留最近 20 次启动；着色器缓存在 `WarVK\cache`。

### 阴影

- **按类别设置阴影**（Ctrl+F1 → 阴影设置）：单位、建筑、装饰物、可破坏物、其他各自可以关掉投影，
  或限制最长影子长度（0–8，0 为不限）。全部保持默认时画面和开销与以前一样。也可以写在
  `WarVK\settings.ini` 的 `[PlayerSettings]`：`Shadows.UnitCast`、`Shadows.BuildingMaxLength` 等。
- 贴近地面的部分不再投影（步兵的脚、低矮的围栏），以前只有把视角压低才看得出。
- 视角压到很低、单位又多时，阴影不再整片消失：每帧要复制的模型数据减到约四成，预算放宽；仍然超过
  预算时优先保留离镜头最近的阴影，而不是卡顿。
- 确定照不到画面的物体不再画进阴影；地面接收阴影那一步省了约两成时间。
- 去掉魔兽自带烘在地面上的静态阴影（树木、建筑），避免和实时阴影叠成两层。想恢复时在
  `WarVK\settings.ini` 的 `[PlayerSettings]` 写 `Shadows.BlockNativeStatic=0` 并重启游戏。
- 深水里不再有岸上投来的大片影子，太阳斜照时也没有一段一段的竖纹（64 位渲染）：魔兽画水面时
  不记录水面的深度，阴影落在水底再透上来。现在先找出水面，水下阴影随水深变淡，深水只在水面上留
  一层淡影（`Water.ShadowFadeStart/End`、`Water.SurfaceShadow`）。

### 太阳与一天的光色

- **太阳圆盘**（Ctrl+F1 → 阴影设置 → 太阳与时间）：拖动圆盘上的太阳设置方向和高度，或锁定在一天
  中的某个时刻（`Shadows.LockSun`、`Shadows.LockSunTime`），配色可以选预设。
- 光色重新调过：太阳越低光越暖、越暗，影子越淡；影子里只剩天空的光，所以阳光越暖影子越偏蓝紫
  （傍晚是金色的地面配冷色的影子）；日出前、日落后各有一段从紫到蓝的暮色；夜里是偏蓝的月光，
  月亮也投影子。“真实阴影长度”开关现在只改影子长短，不再改变光的颜色和明暗。
- “光色曲线”的默认颜色和预设按新的光色重做。以前自己调过曲线的，颜色还在但亮度尺度变了（月光约
  0.46、日出日落约 0.14），建议点一下预设重新开始。

### 水面（64 位渲染，独立显卡默认开，集成显卡默认关）

- 在游戏画水的那一刻接手：先拍下水下的地面和站在水里的单位，再用新的着色画水。越深的水颜色越深、
  越饱和（保留每张地图自己的水色）；浅水的水底随波纹轻轻晃动，有随波纹漂动的柔和光斑；水面倒映岸上
  看得见的东西，其余部分映出从水平线到头顶渐变的天空；几道顺风推进的长浪加上细碎的风纹，阳光沿着
  浪峰拉成细长的亮带和细小的闪点；岸边、礁石和站在水里的单位周围有一圈跟着场景光变化的柔和泡沫，
  浪花仍是游戏自己的。
- 设置（Ctrl+F1 → 光影参数 → 水面，也存在 `WarVK\settings.ini` 的 `Water.*`）：原位水面（0 关、
  1 开、2 自动）、水面风格（0 就是游戏原来的水）、水深染色、岸边白沫、水下折射、水底焦散、
  水面反射、阳光闪烁、波纹起伏、波纹速度。
- 黑色遮罩里的水是黑的，战争迷雾里的水变暗、不闪光、不反光。
- 显卡开销：测试机平均每帧约 0.35–0.5 ms，进图后第一次画水 2–4 ms。

### 修复

- **地狱火的绿色火光不再被照成淡黄。** 只用自身颜色显示的发光部分不再加 WarVK 的环境光
  （64 位渲染；单进程方式下仍会偏黄，1.22.03 也是这样）。

下面几项是 64 位渲染测试期间出现、已经修好的问题，1.22.03 的单进程方式本来没有：

- **战争迷雾和黑色遮罩里的模型发亮。** 游戏把迷雾的压暗放在材质的环境光里，64 位渲染的转发层补
  环境光时把它盖掉了，没探索过的地方的树木、装饰物、建筑会浮在黑幕上。现在只在游戏没给环境光时才补。
- **烟和水雾变成纯蓝或纯黑的剪影。** 新水面以前按绘制方式猜哪些是水，废墟和火盆的烟、火山的黑烟、
  复仇天神的黑雾、瀑布的水雾也被当成了水；现在只接手游戏画水面的那一步（`CTerrain::SubmitWaterDraw`）。
- **战役过场和进图那一下变成一片灰白或蓝白、上面还浮着影子。** 过场的淡入淡出是游戏在世界里画的
  一层贴镜头的遮罩，64 位渲染给它套上了 WarVK 的环境光；现在这类遮罩保留游戏自己的光照，淡出正常变黑。
- **战役放完片头电影后黑屏、进关后界面丢失。** 游戏重建设备后沿用动态缓冲的写入位置，旧的转发层
  拒绝了这些写入。

### 已知限制

- 只在一块 NVIDIA RTX 4060 Ti 上做了隔离自动化测试；这个正式构建没有玩家实机验收。
- 64 位渲染下：抗锯齿（MSAA）请保持关闭；游戏运行中 64 位进程出错时游戏会退出，不能中途切回单进程
  方式；Alt-Tab、拖动改变窗口大小、最小化后恢复、运行中改系统缩放没有自动化测试；全屏只支持主显示器
  的当前分辨率，建议先用窗口模式；画面比单进程方式略亮，原因未查明；阴影偶发撕裂的原因未查明；
  水面只能反射屏幕上看得到的东西。
- 装上新版本后第一次进图可能停顿几秒（驱动第一次编译阴影着色器，测试机 3–10 秒），之后不会。
- 地图用白色或彩色淡入淡出时，影子会浮在那层颜色上面（阴影在游戏画完世界之后才合成）。两种方式都是。
- 文件没有数字签名，杀毒软件可能误报；请用发布页的 SHA256SUMS 核对。

## v1.22.03 - 2026-11-12

小版本：面板设置自动保存，以及四个光影显示问题的修复（头像受光影影响、暂停时效果盖住界面、
对战局阴影周期性丢帧、体积光精度与可见度）。Shader API 1.2.0、JASS wire `warvk:v1` 不变。

### 面板设置自动保存（新增）

- **面板设置自动保存。** 在 Ctrl+F1 面板“内置渲染设置”里改过的项（光影、点光源、描边、AA、
  SSAO、体积光、Bloom、日夜色调等）以及“突破帧率上限”“原生阴影”，会在停止调整约 1.5 秒后
  或关闭面板时写入 `WarVK\settings.ini`，下次启动沿用。只记录玩家改过的项，没改过的继续跟随
  版本默认值；调试项（调试输出、Stage/分组过滤、模块热插拔、测试点光源）不保存。
- 加载顺序：版本默认值 → 显存档位 → 已保存的设置 → 诊断环境变量。玩家明确选过的值优先于
  自动档位，例如低显存显卡上手动选过 4096 的 CSM 分辨率会保留。地图脚本仍可在游戏中修改
  这些设置，这些修改不会写回文件。
- 面板新增“恢复默认设置”按钮；删除 `WarVK\settings.ini` 也能恢复默认。文件写入先写临时文件
  再替换，不会留下半个文件；写不进去时面板显示“保存失败”。手写的 `warvk.ini`
  （`VramPreset`）不受影响。

### 光影修复

- **单位头像不再被光影带偏。** WarVK 的太阳/环境光是通过改写游戏的 0 号灯、材质和环境光实现的，
  旧版对所有场景一视同仁，头像框里的模型也被套上世界的太阳方向和强度，于是随时间过暗或过亮。
  现在设备保留游戏原本的灯光状态，只在世界场景（`RenderScene` 钩子进入到返回之间）套用改写，
  头像、光标等其他场景使用游戏自己的灯光。同一机位下头像平均亮度：旧版正午/午夜/黎明为
  91/82/118，本版为 126/127/126；世界画面与旧版一致。
- **暂停或打开菜单时，阴影、体积光等不再盖到界面上。** 单机按 F10 暂停后，游戏改用另一条路径
  分发世界阶段，并且不再执行第 15/18/21 阶段；旧版靠“第 21 阶段完成”判断世界画完，暂停帧里
  永远等不到，只能在帧末补做，而那时界面已经画完。现在以“世界场景返回后的第一次绘制”作为分界，
  正常帧和暂停帧走同一条规则；帧末补做只在世界之后没有任何绘制时才允许。
- **有电脑玩家的对战局，阴影不再每秒左右丢一帧。** 1.27a 每次恢复 JASS 线程都会重入脚本运行
  入口，对战 AI 脚本每秒会恢复数次。1.22.02 把“再次进入脚本入口”当作换地图的兜底信号，于是在
  对局中反复重置整套阴影会话：那一帧没有阴影和后处理，随后还要重建全部投影缓存（实测 1200 帧内
  24 次重置请求）。现在只有世界没有在渲染（加载画面等）时才把它认作换图；真正的换图、退出对局
  和 Native 表重建信号不变。地图通过天气接口创建的效果也不会再被这类误判清掉。
- **体积光阴影更清晰。** 体积光专用阴影图 1536→2048，近层半径比例 0.42→0.30：近层每纹素
  5.47→2.93 世界单位，远层 13.0→9.8。光柱边缘用的引导图以前只有“1/2 或者干脆不用”两档，
  2560×1440 高档下 1/2 超出预算就直接掉到 1/8；现在取预算内最细的一档（1440p 为 1/3，4K 为
  1/4），预算本身和防 TDR 的工作量上限都没有放宽。体积光开启时显存多占约 14 MiB。
- **体积光默认更明显。** 俯视角下几乎每条视线都穿过受光的空气，单靠物理散射，受光与被遮挡的
  光柱只差几级亮度。默认强度 1.2→1.5、对比 2.1→2.5，被遮挡光柱对底色的压暗上限 24%→36%；
  雾量（密度）不变，避免整屏发灰。体积光仍默认关闭，数值都可以在 Ctrl+F1 面板里调并自动保存。
- 新增低频诊断日志：`WarVK BeforeUi trace`（分界层级变化时）、`WarVK world lighting scope`、
  `WarVK map transition signal`，以及仅在设置环境变量 `DXVK_WAR3_FRAME_SEQUENCE_TRACE=1` 时输出的
  逐帧阶段序列，便于以后定位同类问题。

## v1.22.02 - 2026-11-11

维护小版本：启动失败不再静默、明确显卡/驱动下限并按显存自动选档，同时收入 9～11 月已可
放出的稳定性与作者接口更新。Shader API 1.2.0、JASS wire `warvk:v1` 不变；64 位渲染迁移
的源码继续保留在仓库中，但其开发选项在正式构建中全部关闭，不进入玩家 DLL。

### 启动失败提示与显卡要求（新增）

- **启动失败会弹窗说明原因，不再静默不启动。** 以前 Vulkan 初始化失败时异常会穿出
  `Direct3DCreate9`，或在缺少 `vulkan-1.dll` 时调用空指针，玩家只看到游戏直接退出。现在
  WarVK 会弹出一个中文对话框：失败原因、每块显卡的型号/显存/当前驱动版本、该厂商要求的
  最低驱动版本和官方下载页、显卡本身是否在支持范围内，以及“删除 d3d9.dll 即可恢复原版”。
  同样内容写入 `WarVK\Log\startup-error.txt`（可 Ctrl+C 复制对话框文字）。关闭后魔兽争霸
  还会弹出它自己的 DirectX 错误并退出，这是游戏本身的行为。同一进程只提示一次（游戏会卸载
  并重试一次 d3d9.dll，第二次只记日志）。
- **支持下限。** 需要 Vulkan 1.3 及本分支使用的 maintenance5/6、robustness2 等扩展：
  - NVIDIA：驱动 **551.61** 或更新；GTX 750/900（Maxwell）及更新显卡。Kepler（GT 710/730、
    GTX 600、大部分 GTX 700）驱动只到 474.xx，不支持。
  - AMD：Adrenalin **24.2.1** 或更新；RX 5000 及更新（RDNA）与 Ryzen 6000 及更新的 RDNA
    核显。Polaris（RX 400/500）、Vega、Radeon VII 和 Vega 核显不支持。
  - Intel：驱动 **32.0.101.6557** 或更新；Arc、Core Ultra 核显。11 代及更新的 Iris Xe 核显
    在列表中但未实机验证；6～10 代 HD/UHD/Iris Plus 不支持。
  这些下限来自驱动公开的扩展列表与发布记录，开发机只有一块 NVIDIA 显卡，AMD/Intel 条目
  没有实机验证。详见 `WarVK_GPU_REQUIREMENTS.md`（玩家包内）。
- **按显存自动选档。** 设备创建时读取最大设备本地显存堆：≤2.5 GB 或核显为“低”，≤5.5 GB
  为“中”，其余为“高”。“低”档把太阳级联阴影分辨率上限设为 2048（约 80 MiB，原 4096 约
  320 MiB）；“中/高”保持原设置。快照池与 Arena 原本就随驱动预算伸缩。选档结果写入
  `WarVK\Log\gpu.txt`。可在 `WarVK\warvk.ini` 的 `[Graphics]` 写 `VramPreset=low/medium/high`
  （或 低/中/高）手动指定。
- 新增 `WarVK_LockD3D9.cmd` / `WarVK_UnlockD3D9.cmd`：用 NTFS 权限阻止对战平台或清理工具
  删除、改名、覆盖游戏目录下的 `d3d9.dll`，不影响游戏加载。更新或删除 DLL 前先运行解锁。

### 内存与稳定性

- **Storm MDLDATA 低地址域。** 旧版曾因低 2 GiB 地址碎片化导致 `MDLDATAHash` 的 Storm
  原生保留失败而报错。WarVK 现在只针对这类 arena 在低地址区间主动查找足够大的空洞，其他
  分配不受影响；默认开启。本版另修复：若这一可选部分准备或发布失败，只放弃低地址域，
  基础 Storm 分配钩子仍然安装（以前会一起放弃）。
- **每线程大表冷启动。** CurrentDraw/材质表改为线程首次使用时分配（单线程约 12.9→3.2 MiB），
  分配失败在 native hook 边界内可见且可重试。发布前发现：GCC 构建使用模拟 TLS，线程退出时
  TLS 存储会先于 `thread_local` 析构被释放，原实现的析构会读到已释放内存。现在这些表的 TLS
  对象只保存一个指针，由 FLS 回调在线程退出时释放后备内存，不再依赖析构顺序。
- **NetEvent 安装时机。** 只在 JASS 前置条件建立后安装，修复一次性过早安装导致的退场事件缺链。
- **同进程换图会话保护。** JASS Native 表重建时请求一次阴影会话 Reset，旧资源仍由 Present
  安全点退休。隔离 `ChangeLevel` A→B→A 已观察到 epoch、请求/应用、收集和合法 caster
  绘制；菜单换图、D3D9 Reset 与长时高压未验收，仍建议每张地图重开游戏。
- 常驻阴影几何发布改为失败可回滚的事务；地图会话持有与 live/retired 账随 GPU 完成回收。
  帧取证按当前尝试归因，截图退出时可取消私有同步文件 I/O 并等待真实 worker 结束。这些
  改动不提供新的性能收益数字。
- 64 位迁移过程中发现并修复的 32 位共用问题一并收入：描述符同步、条件变量超时、Vulkan
  函数分派、ImGui 所有权与 S2 渲染接口整理。

### 作者接口

- 单位动画：`WarVKSetUnitWalkLoopEnabled`、移动动画 Override 与 Clear；修正 1.27a 单位 handle
  可直接指向 CUnit 的实例。
- **天气预览（默认关闭）。** 12 个接口编排雪片、雪雾与低空吹雪，见作者包
  `WarVK/WEATHER_API.md` 与 `warvk_weather_demo.j`。只有地图调用后才创建资源（开启时约
  51 MiB 显存）。属于预览：画面风格与各类显卡的性能没有验收，接口在 1.22 系列内可能调整。
- `LocalizedString` 载体返回的实数改为不带指数的十进制文本。原版 `S2R` 不识别指数，过去
  极小正数（如 `9.73e-05`）会被读成 9.73。
- 实验性模块加载器（地图内 `warvk_modules\*.dll`）**默认拒绝**：只有本机
  `WarVK\modules\allowed.txt` 列出模块名与 SHA-256 时才会加载，防止下载的地图借此执行任意
  代码。作者包不包含模块接口文件，本版不提供支持承诺。
- 单位模型附加点世界坐标 API 延后。

### 验证与边界

- 正式 DLL `25A220AE…7A2C`（未剥离）：断言开启 CPU 测试 120/120、全量静态 285/285、
  正式配置审计与 no-work 通过。
- 同一 DLL 在单块 RTX 4060 Ti 的隔离自动化中通过启动诊断 4 场景、天气功能、单位 Walk、
  184 秒高压路线与同进程 A→B→A 换图行为检查；换图严格分析器因 Reset 请求现在合并两次而判
  未通过，按稳定 epoch 复核为每次切换只应用一次（详见 `docs/RELEASE_1.22.02.md`）。
- 这一个 DLL 没有玩家实机反馈；AMD/Intel 未实机验证；天气预览无画面/性能验收；菜单换图、
  D3D9 Reset、长时高压仍未验收。

### 不包含

64 位渲染宿主与其诊断/采集开发选项、未完成的 Water 分支、原版模型自动点光接管和未验收的
剔除实验。

## v1.22.01 - 2026-09-20

内存维护修复版。用户对相同源码候选完成一轮试玩并反馈未见问题；正式构建另更新产品/JAPI版本
与匹配的版本探针，不添加新优化。Shader API 1.2.0、JASS wire v1不变。

### 动态预算与安全回收

- 快照/Arena统一检查实际显存堆预算、含分配器缓存的物理后备占用及32位进程地址空间余量。
  保留安全余量；预算下降时阻止继续扩页，不抢回在途资源。驱动预算不可用时保守回退。
- 快照池在可信预算下默认最多512 MiB，显式配置上限仍有效，不支持预算时回退384 MiB。
  Arena仍为每代384/总1152 MiB。额度不是预分配，更不是整张显卡的显存上限。
- 同类页中的少量存活切片不再必然阻止整页剩余区间复用：缓存、排队复制和实际消费者共同保留
  切片租约，最后使用者释放后才能复用空洞。覆盖阴影、轮廓、GPU输入取证和同步Shader回调。
  不移动存活字节、不削减必需caster；元数据耗尽或不连续碎片仍有保守回退。
- Arena在已完成的代际切换点，依据需求窗口逐步释放空闲尾页。DXVK/驱动物理缓存可能稍后才下降。
- 内存压力下同帧重复失败扩页采用负结果节流，避免每个被拒请求都查询驱动；较小请求、下一帧
  以及已有合法尾部/空洞不因此被永久阻断。Render Stats补充最近扩页额度、复用量与拒绝次数。

### 分配失败与截图维护

- 补齐VkImage创建成功后、allocation接管前的异常清理；普通/导入图像在初始化完成后再登记，
  避免构造失败残留句柄或登记。设备丢失不被吞成普通预算拒绝。
- D3D9内存块保留小于4 KiB的非零尾段；零长度及对齐溢出提前拒绝，异常路径保留正确所有权。
- 无截图请求时不预分配三槽映射读回缓冲；完成后的空闲槽由Present所有者回收自身引用，
  不提前回收Submitted/Quarantined数据。2560×1440下可避免42.1875 MiB逻辑读回槽预热，
  这不是整进程或整张显卡的实测节省量。

### 验证与保留边界

- 对应候选：断言开启CPU测试99/99、静态脚本275/275、切片/预算生产组件23,965检查；
  玩家单轮试玩反馈良好。正式版本标识构建和包身份另行核验，不把旧DLL摘要挪作新DLL验收。
- 未承诺新增FPS比例、所有GPU永不OOM、长时压力及同进程跨地图全部稳定。Issue #8继续回归。
- 诊断跨attempt的Recovered归因与同步慢磁盘关闭仍待后续修复；不把它们描述为本版已解决。
- 不包含64位渲染产品、未完成Water、自动原版模型灯或未批准剔除实验。

## v1.22.00 - 2026-09-20

本版集中改善帧吞吐、大地图阴影资源恢复、蒙皮来源交接和诊断可用性。产品/JAPI显示版本为
1.22.00；Shader API仍为1.2.0，JASS协议仍为warvk:v1。Froxel High、局部雾与方向Guide
继承自1.21，不重复列为新增功能。用户完成RC试玩并授权发布；最终另含有界的统计显示修正。

### 普通帧同步与异步截图

- 对已验证、无像素消费者的原生帧尾同步路径，跳过无用后缓冲读回，解除等待GPU的阻塞。
  这不是删除真实资源fence或Present同步，也不依赖性能日志是否正在录制。
- 原实现每帧请求LockRect，即使随后不读取像素，DXVK仍需准备可读数据并等待GPU完成。
  曾观测到的约4.7ms是资源就绪等待，不是暴雪按FPS算出的固定sleep，也不是单纯复制成本。
  跳过无消费者读回让CPU准备与GPU绘制重新重叠，提高流水线吞吐；不等于着色器少算或输入延迟必然下降。
- 历史同DLL、同图、隔离2560×1440 ABBA：Present均值13.154779→7.840445ms，间隔减少
  40.40%，倒数吞吐76.018→127.544帧/秒（+67.78%）。这些是历史策略对照，不是正式
  v1.21→v1.22普遍FPS同比；玩家另报告高压图约40%提升，不外推其他配置。
- 真正截图改为有界异步队列、三槽GPU复制、精确完成信号后后台像素处理与文件保存，保留TGA。
  不通过“两三帧后肯定完成”的猜测映射数据；满队列/失败、Reset和设备丢失保持显式处理。
- 不再因普通诊断输出自动弹出控制台；修正管道线程与性能TLS退出期处理，避免已知卸载路径异常。

### 大地图快照内存与阴影恢复

- position/UV/index快照按长期、短期与未知保留意图优先分组装页，减少少量长期缓存钉住
  整页已过期临时切片。受限时仍可使用合法页尾，不增加默认384MiB，也不删必需caster凑通过。
- 失败捕获不再刷新成功缓存寿命，解除不再使用的backing/UV引用并改进内存账户。
- 加固buffer初始allocation失败、完全初始化前注册与构造异常清理；设备丢失不被吞成容量回退。
- 玩家此前复现的“走过其他区域后特定地点持续无影”在修复候选复测中未再观察到；预算仍有上限，
  不承诺任意大工作集都能容纳，不以此结论销账所有历史闪退或同进程跨地图问题。

### 短时阴影撕裂／细长暗条（Issue #8）

- 这不是显示器扫描撕屏。坏帧顶点、索引、蒙皮组与矩阵输入已复算出异常拉长三角形；
  同一错误世界角点可同时进入surface和volume-sun，解释了体积雾里也出现异常暗影的现象。
- 修复当前槽位无效时重读记忆旧槽位并冒充新数据的路径；严格路径采用当前身份、帧、槽位及
  发布代际匹配的复制快照，冷/热缓存都检查矩阵组数覆盖。
- 矩阵与实际来源、坐标空间及有效期一起交接；替换后复核，避免世界空间矩阵重复叠乘对象变换。
  无法证明时拒绝本次使用，不钳制骨骼编号、不截短异常边或关闭全部动态投影来隐藏问题。
- **异常输入及相关代码缺陷已定位，修复纳入本版，间歇性视觉问题继续回归。** 阶段性玩家未见
  撕裂不等于所有地图完全根治；原生槽位具体重分配所有者、逐像素归因等仍未全部证明。

### JASS与体积效果

- 修正太阳关闭语义：停止直射及太阳阴影，环境/自发光保留，而非仅撤销WarVK覆盖后恢复原生太阳。
- 修正1.27a LoadInteger/LoadReal typed carrier签名，保持精确检查与字符串协议回退。
- 延续局部雾三形、8槽上限、Froxel Medium/High及Guide，并补限定场景参数启停/修改/销毁验证。
  历史83断言覆盖49个公开函数的限定用例，不冒充全部109个命令的运行效果验收。
- 作者包保留能力查询与明确UnsupportedFeature语义；原版模型灯接管研究接口不作为本版支持承诺。

### Render Stats与工程收尾

- Ctrl+F1 Render Stats由占位改为4Hz按需读取快照页、Arena、预算、进程VA及生产/回放/接收状态。
- 修正帧统计清零但未分配的缓存命中帧显示“快照0MiB”；所有scene轮转重取存活池统计，回收时
  同步更新页内占用。真实空池仍为0，不用历史最大值掩盖真实释放。
- Arena显示上一提交代使用量、当前代瞬时量与保留容量；明确其高水位页不会自动缩容。
  仅改统计，不修改allocation、fence或caster策略；不同来源仍不构成一致事务快照。
- 加入同根DataCollection调用树及主线程帧时间线，区分执行/等待/未覆盖区间；不是全线程采样栈分析器。
- 加固所有者线程推进、工作指针与代际绑定、按值进度发布；共享palette内核、复用输出容量及公共shader逻辑。
- 正式默认关闭重型帧取证，保留蒙皮正确性合同；版本/探针一致，MinHook从固定源码构建，冻结测试
  参考字节不再被Git自动换行破坏。长期M3/M4、跨Pass资源所有权及所有剔除工作未宣称完成。

### 已知限制与排除项

- 一次新进程只进入一张地图；同进程换图不承诺稳定。
- 有限快照/Arena预算、Arena暂不自动缩容；极端Froxel请求可回退Legacy，细小轮廓仍需视觉评估。
- 不包含未完成Water改造、原版模型自动点光接管、64位渲染产品及未验收Consume实验。
- 本轮玩家接受属于实际试玩反馈，不伪造新组合全量GPU/长时/API/性能同比数据；旧失败证据保留。

## v1.21.00 - 2026-08-14

本版本开始采用 `1.小版本.修复版本` 编号：`1.x` 是当前大版本架构系列，`1.21` 是功能小版本，
末尾 `00` 表示该小版本的首个稳定发布。后续纯修复依次进入 `1.21.01`、`1.21.02`；下一组成组
功能或正式性能路线进入 `1.22.00`。此前的 `1.2003` 保留旧编号，不重写历史标签。

产品、DLL 资源、日志和 JAPI 显示版本统一为 **1.21.00**。外部 Shader API 数字版本仍为 `1.2.0`，
JASS 线协议仍为 `warvk:v1`，地图作者无需因产品版本号变化迁移已有脚本。

### 阴影正确性与画质

- 方向光 CSM 改为 compare-first PCF：先对每个 texel 执行深度比较，再过滤可见性；移除周期性
  世界坐标 Poisson 旋转，使用固定、零质心的对称核，并为可信 receiver plane 的每个 tap 修正
  比较深度。DirectInline 和 prepass 使用同一套有限性与整核回退合同。
- 全部方向级联默认使用相同 alpha cutoff。旧版逐级联增加阈值会让树叶等 cutout Caster 在级联
  blend/切换时改变轮廓；非零 far bias 现在只作为显式 opt-in。
- Stage11 exact producer 为当前 scene、同 epoch last-complete publication 和 GPU 在途 consumer
  引用建立受保护工作集；64 MiB 只作为非活跃静态缓存的 LRU 目标。可见树木/建筑不再因缓存
  自我淘汰、随后受每帧 32 次分配门补回而周期性整批闪烁。
- 新增 scene-stamped producer completeness：position/UV/index 分配预算、真实 allocation failure、
  fallback byte budget、Arena admission/freeze failure 都会显式标记缺失 Caster。未封印、stamp 不匹配
  或存在 required omission 的 scene 会在任何 clear/draw/异步 prepare 前被整份拒绝。
- Defrag/relocation 后 replay 在命令录制线程重新解析当前 logical buffer binding；validator、排序、
  hash 和最终 bind 使用同一份 resolved draw，不再持有 capture-time 的旧物理 `VkBuffer`。
- Warcraft Transparent Type0 建造附件继续使用子模型当前 draw、精确 VB/IB/UV 与完整 palette。
  用户前台复测确认不死族和暗夜精灵建造过程阴影连续。
- 点阴影统一径向 receiver-depth/bias 域。用户前台复测确认地面与单位上的摩尔纹/连续条带不再复现。

### 体积光与局部雾

- 新增最多 8 个 Sphere/Box/Cylinder 局部体积雾区域，可与全局介质独立组合；参数、句柄、数量、
  数值有限性和射线区间均保持有界。
- 新增 Froxel Medium/High，High 为默认体积后端；使用全视图 `[20,10000]` 对数 Z、64/128 层、
  独立 effect 网格 scene-depth 终止及有界的太阳阴影光学积分。
- 方向体积阴影新增独立 base/refined Guide：Integrate 写入方向遮挡证据，Composite 在全分辨率
  scene depth 上重建；小 Caster 阴影柱不再完全受 `1/4` effect 网格限制，几何断层与体积阴影
  边缘使用不同证据。
- Caster silhouette 使用 2x2 comparison-first gather；体积阴影 Guide 按真实 half-texel footprint
  拆分区间，减少动态 Caster 整格跳变。
- Froxel effect、base guide 和 refined guide 采用事务式创建与独立 layout ownership。资源、格式或
  shader-work admission 失败时整套回退 Legacy。1080p 默认请求可进入；1440p/4K 最坏路径允许
  fail-closed 回退，不提交无界工作。

### Vulkan 终态与 TDR 诊断

- 修复 D3D9 CS phantom sequence：device lost 时未派发 chunk 不再留下永远无法完成的等待序号。
- Submission/finish/presenter/frame worker 在全局 terminal latch 后停止新的 Vulkan/WSI work，仍会
  exactly-once 完成 command object、frame tracker、signal 和 CPU retirement，避免 waitForIdle 或
  worker join 永久卡住。
- D3D9 CreateShader、ResetEx 和 AdditionalSwapChainEx，以及 pipeline compiler 的 enqueue/dequeue
  边界都会在 terminal loss 后 fail-stop，不尝试在不可恢复的旧 VkDevice 上重新创建资源。
- 为 command buffer、pipeline、query、event、waitForIdle、fence/keyed-mutex 等规范允许返回
  `VK_ERROR_DEVICE_LOST` 的真实调用补齐 provenance；synthetic CS loss 不会伪装成 driver fault。
- 支持时一次性采集有界 `VK_EXT_device_fault` description/address/vendor text。查询不在 submission
  drain 上运行，不启用 vendor binary；基础 incident 先落盘，完成后最多追加一份关联 enrichment。

### CPU 性能与内存

- exact-owner publication 在 DirectGrouped 构建 packet 前排除 earlier producer 已完成的记录；
  同场景 99% 以上的重复 CurrentDraw 候选不再走 BuildEligible。
- resolved replay 快照由 directional、volume-sun 和 point-shadow consumer 共享，删除每个 consumer
  对约 160 个大 draw 结构的重复复制与引用计数。
- 同场景 A-B-B-A：主线程 CPU `6.135 -> 5.778 ms`（`-0.357 ms / -5.82%`），Populate
  `-76.27%`、DirectGrouped `-87.42%`、BuildEligible `-96.38%`。这是生产者 CPU 收益，不能
  外推为所有地图的绝对 FPS 增幅。
- 32 位性能历史统一钳制到 4000 帧，防止扩展后的逐帧诊断容器耗尽 Warcraft III 地址空间；累计
  workload、预算和错误计数仍覆盖完整运行。
- 提前联合剔除、Persistent Package、ReBAR、CPU-MT 蒙皮和 Canonical Queue Takeover 继续默认关闭。
  1.21.00 不会把未通过完整正确性/性能门的 Consume 路线作为发布默认。

### 验证

- 当前合并候选通过 216/216 静态脚本、50/50 Win32 runnable、Fresh Win32 Release `-j2` 构建、
  DLL exact-target no-work 和 `git diff --check`。
- 体积光测试图隔离桌面 smoke：3901 帧/62 秒，shadow incomplete、budget exceeded、partial、Arena
  overflow、device lost 和新 GPU Event 153/4101 全为 0。该数据只证明稳定性，不代表前台绝对 FPS。
- “生与死”低视角 5x5 巡航 603 秒，峰值 1196 Caster/4784 级联 draw，Arena 峰值约 328.7 MiB，
  未提高 384 MiB/代际上限；TDR、Arena overflow、partial publication 和新 GPU incident 全为 0。
- 用户前台已确认建造动画、点阴影及当前组合画面基本正常；正式 GitHub Release 仍须在发布前审核
  本更新日志、README、最终 1.21.00 DLL 哈希和两个发行包。

### 已知边界

- 同进程跨地图仍未完成正式发布验收，建议退出地图后完整退出并重启 Warcraft III；继续由
  [#6](https://github.com/CallDisaster/War3VK/issues/6) 跟踪。
- Issue #5 的提前联合剔除尚未成为 Release Consume。当前版本修复了确认的 producer 重复开销、
  活跃缓存颠簸与 partial publication，但不宣称所有 terrain/static/skinned 前端剔除已经完成。
- 极细树叶、草线和远距离 alpha silhouette 仍可能存在少量亚像素变化；本版不以无条件 TAA 历史
  或额外模糊掩盖剩余运动。
- 1440p/4K 最坏 Froxel 请求可能按 admission 回退 Legacy；这是设计内的安全边界。

## v1.2003 Hotfix 3 - 2026-08-09

本版本开始采用 `1.2MHH` 编号：`1.2` 是大版本系列，`M` 是功能小版本，末两位
`HH` 是热修复序号。因此本轮正确性修复为 **1.2003**；完成剔除并形成正式性能更新时，
版本将进入 **1.2100**，而不是继续增加热修复号。

### 阴影正确性修复

- 修复不死族与暗夜精灵建筑建造过程中的动画附件阴影缺失或周期闪烁。Stage11 的
  Transparent Type0 现在保留父建筑的语义所有者身份，同时使用子 runtime model/scene node
  的真实 draw identity；固定功能蒙皮附件从同一绘制帧冻结精确 VB、IB、UV 与完整矩阵调色板，
  不再因为父子 `renderablePart` 不同而被误判为陈旧或静态对象。
- 该兼容路线不是恢复全局旧式 VB/IB 跨帧缓存。几何只在当前 Type0 绘制边界内捕获，仍须通过
  map/device epoch、资源代际、范围、索引域、owner 和最终 replay 验证；证明不足时继续
  fail-closed。
- 修复点阴影地面和单位表面的摩尔纹/条带。可信 receiver plane 的全部 PCF tap 统一使用同一
  精确径向深度域；单个 tap 不再在 exact plane 与中心深度之间混算。没有可靠平面的表面使用
  有界、单调的斜率回退。

### 运行时安全修复

- 发布构建在编译期关闭旧式 `warvk:cmd` 字符串命令入口，不提供环境变量绕过；专用开发测试构建
  即使开启该入口，也会拒绝未知命令、未发布 feature、非有限数、溢出及尾随字符。公开的强类型
  WarVK JAPI 和 `warvk:v1` 协议不受影响。
- JASS VM 重建只清理地图作者的 CPU 状态，不再由 Hook 线程释放渲染线程拥有的 Lightning 纹理；
  完整 GPU 资源清理继续由 Present 所有者在地图事务安全点执行。
- 异步渲染设置改为互斥 mailbox 与不可变 `shared_ptr` 帧快照，修复设置撕裂、对象析构后访问、
  settings/PointLight 锁序反转及递归自锁风险。
- 删除 active device/pipeline 的裸指针旁路；设备构造发布、调用事务、析构撤销和 settings 生命周期
  现在由同一发布锁闭合。
- `Reset`/`ResetEx` 的 device epoch 迁移只允许 Present 所有者提交：先关闭 producer、quarantine
  旧资源并推进 fence，再按命令流顺序失效 receiver。GPU-skin 重绑失败时保持无阴影，不会错误
  重新开放旧资源。
- 地图 epoch 变化时会在所有早退路径之前清理语义注册表、SceneCollector 的裸指针/handle TLS
  与关联 CPU 身份，避免 Map A 地址别名进入 Map B。该修复增强 fail-closed 边界，但本版本仍不
  宣称完整跨地图游玩已经通过物理验收。

### 发布冻结

- Hotfix3 强制关闭尚未通过发布门的 Compact WorkTable、Producer Claim Ledger、联合/Bounds
  剔除、Persistent GPU Package、GPU-skin 实验模式、persistent point-shadow worker、资源
  census、deep hook timing、旧 VB cache 和 source-fingerprint reuse。即使启动器遗留旧
  `DXVK_WAR3_*` 环境变量也不能重新打开这些路径。
- 保留 Type0 当帧捕获、点阴影修复、Arena fence、epoch 隔离和最终 replay 验证等正确性合同。
  普通 `Ctrl + F1` 性能报告仍可使用。

### 验证与已知边界

- 用户前台物理验收确认：不死族/暗夜精灵建造动画阴影连续，点阴影摩尔纹不再复现。
- Hotfix3 冻结合同、相关阴影/点阴影及运行时安全静态测试 76 个脚本/581 个用例、Win32 runnable
  20/20、Win32 DLL clean build、
  `ninja -n` no-work 与 `git diff --check` 通过。
- 高压低视角下的 CSM 安全预算与提前剔除问题仍由 [#5](https://github.com/CallDisaster/War3VK/issues/5)
  跟踪；超过预算时仍可能出现阴影闪烁或暂时消失，以避免提交可能触发 TDR 的超量工作。
- 同进程跨地图仍不宣称修复，继续由 [#6](https://github.com/CallDisaster/War3VK/issues/6) 跟踪。
  1.2003 仍建议一次启动只游玩一张地图，换图前完整重启游戏。

## v1.2.0 Hotfix 2 - 2026-08-07

这是面向高单位密度地图的第二个稳定性热修。建议 `v1.2.0` 和
`v1.2.0-hotfix.1` 用户更新。DLL 内显示版本仍为兼容的 **1.2.0 Release**，
JAPI、YDWE Catalog 和 `warvk:v1` 协议没有变化。

### 稳定性与正确性修复

- 默认关闭高压测试中被证明不安全的 exact-index compact trim 实验路线。该路线只能证明 CPU
  可读 IB 的索引代际，却无法同时证明稍后复制的动态 REAL position backing 属于同一份不可变内容；
  正式路径继续使用完整 exact source 合同，避免把不配套的 VB/IB 证明提交给 GPU。
- Direct packet geoset 缓存命中现在必须同时匹配当前 map epoch 和权威
  immutable-model generation，旧地图资源或同地址替换不能命中陈旧快照。
- DirectGrouped、exact producer 和 replay 统一携带实际索引域、full-domain fallback 与
  BaseVertex 合同；最终验证失败仍整份 fail-closed，不放宽 VB/IB 范围与代际检查。
- receiver 的终态 CSM publication 改为独立终态记录。后续 pre-receiver 或 command-tail
  快照不能再把本帧已经完成的阴影状态覆盖成零，地图/设备会话重置时会同时清除该终态。
- 修复 [#4](https://github.com/CallDisaster/War3VK/issues/4) 中单位选择圈不显示的问题：原生
  ListB 的 type 1/2 UI decal 与 type 4 UberSplat 现在会被保留，而旧单位 blob 阴影和建筑静态
  阴影仍由精确 producer gate 拒绝，不再用整层屏蔽误伤选择反馈。用户实机复测确认选择圈恢复，
  本轮也未再观察到报告中的树木闪烁。
- 扩充 CSM 各 cascade、点阴影各 light/face、receiver、volume、TAA、submit/present 的
  GPU flight breadcrumb，以及最后一个 replay offender 的对象、索引域和 buffer 范围信息。

### 自动化与性能计量

- AutoTest 的高压测试现在只绑定自身启动的默认可见桌面 War3 进程和窗口；isolated desktop
  路径继续拒绝。加入相机快照、低视角、全图视野、世界边界和 5×5 蛇形巡航控制。
- GPU profiler 使用 root interval union 统计嵌套区间，避免把同一段 GPU 时间重复累计。
- generation-backed index-slice cache、Compact WorkTable、Persistent Package 与联合剔除的
  Consume 均未达到正式收益门，继续默认关闭；HotFix 2 不用实验性性能路线换取表面帧率。

### 验证

- 静态合同 508/508、Win32 runnable 16/16、Win32 DLL 构建、`ninja -n` no-work 和
  `git diff --check` 全部通过。
- 在默认可见桌面、4096 CSM 下完成“生与死”DirectInline 三轮各 10 分钟，以及 TAA v2
  一轮 10 分钟；四轮均未记录 AV、device lost、Event 153/4101、Arena/replay 异常或 GPU incident。
- 上述结果证明当前候选满足本机单地图 HotFix 发布门，但不宣称所有硬件、极端镜头或跨地图路径
  已经根治 TDR。

### 已知问题与下一阶段

- 高密度区域压低镜头时，CSM 候选、蒙皮和四级联工作量仍可能超过安全预算。为避免把超量工作
  提交给 GPU 并触发 TDR，不完整 candidate 会被拒绝发布，因此可能表现为阴影闪烁或暂时消失，
  同时仍产生准备成本。该问题将尽量在下一个小版本中通过保守剔除和工作复用解决，跟踪见
  [#5](https://github.com/CallDisaster/War3VK/issues/5)。
- 同进程跨地图生命周期问题继续跟踪于
  [#6](https://github.com/CallDisaster/War3VK/issues/6)；点阴影残留摩尔纹跟踪于
  [#7](https://github.com/CallDisaster/War3VK/issues/7)。
- HotFix 2 发布后进入性能优化阶段：优先补齐可信 terrain/model/skinned-geoset bounds，采用
  receiver 驱动的保守 per-cascade caster volume，在蒙皮、freeze、Arena reservation 和
  packet build 之前剔除无贡献工作，并让多个阴影消费者共享同一份姿态和持久几何。

## v1.2.0 Release - 2026-08-05

这是自 GitHub `v1.1.0` 以来的第一个正式大版本。此前文档中的
`1.2.0-math-curves`、`1.3.0-polyline-curves`、`1.4.x-typed-transport/lighting-clock`
只是尚未公开发布的内部能力里程碑；本次统一归入产品版本 **WarVK 1.2.0 Release**。
`warvk:v1` 线协议和公开 JASS 函数名保持兼容。

### 阴影正确性

- 将太阳阴影默认分辨率固定为 4096；只有显存/主机资源无法安全分配时才锁存回退到 2048，
  不再因场景负载在 4096/2048 间反复重建。
- 收紧普通 PCF 与稳定墙面过滤半径，改善旧版本阴影边缘过度模糊的问题。
- 重建 Stage11/12 当帧 exact source 所有权：树木 alpha-test、普通刚体、蒙皮单位与建筑
  的最终 caster 必须匹配当帧资源、代际、材质和姿态，禁止其他 producer 回填陈旧表示。
- 修复树木方块阴影、蒙皮/未蒙皮部件交替闪烁、单位阴影周期性缺失、世界原点巨型三角/矩形
  阴影和低频单帧裂口。
- 彻底阻止路径/LOS 阻断器及 Warcraft 原生建筑静态阴影、旧单位 blob 阴影进入 WarVK CSM。
- 新增 final-caster、alpha、blocker、source-generation 与 backing/content 追踪，以便在低频错误
  发生时保留有限、可回溯的证据。

### 点光源、点阴影与体积效果

- 恢复点阴影专用径向深度写入与 cube face 渲染，避免把方向光深度合同误用于点光。
- 点阴影加入 receiver-plane/slope bias、texel footprint、texel-center 采样和深度写后同步，
  显著缓解地面与单位表面的严重摩尔纹、条带和伪影，但未消除所有表面与观察角度的残留。
- 点阴影 CPU plan 与准备任务增加 frame/light/settings/history/caster seal，陈旧结果当帧拒绝。
- 接通体积太阳光、体积点光与全局高度雾；高度雾可独立开关，不会连带关闭光源散射。
- 修复体积 pass 覆盖主 CSM 发布统计、深度插值与 coverage/blocker 组合不一致等问题。

### TAA v2 与后处理

- 新增可选 Temporal/TAA v2：3×3 亮度方差裁剪、reactive feedback、双线性历史采样和
  current-only 历史重建。
- ImGui 选择拥有运行时最终控制权；环境变量只作为启动初值，资源重建不再重置用户选择。
- 模式切换只失效一次历史，并公开 requested/effective/shader mode、history generation 与
  最后失效原因。正式版默认仍为 DirectInline。
- 保留并整理 FXAA、SMAA、Bloom、曝光、色彩与单位描边等既有后处理控制。

### GPU 生命周期与跨地图稳定性

- Shadow Arena 改为 64 MiB 页、逐 caster 事务式 bundle reservation；position、blend、UV、
  IB 任一失败都会整体回滚，不会提交半份 caster。
- Arena 代际使用专用 GPU completion fence 证明可回收，移除只按 `frameIndex % 3` 覆写在途
  数据的危险路线；总预算保持有界，溢出时 fail-closed。
- 引入进程单调 map/device epoch，跨地图统一隔离 Manifest、current-draw、freeze、persistent
  geometry、GPU skin、point worker、TAA 与 receiver 状态。
- 地图退出只提出 reset 请求；GPU 资源切换在 Present 安全点合并执行。旧 session 资源进入
  fence 驱动的延迟退役队列，不再由 JASS/退出线程直接清空。
- 新增统一 replay 验证器，覆盖 VB/IB 范围、index type/domain、BaseVertex、blend/UV、有限矩阵、
  GPU-skin palette/source generation 和 map/device epoch。
- CSM 改为完整 candidate 原子发布。不完整帧不会覆盖 last-good，也不会出现“全灭后逐个 caster
  补回再全灭”的可见循环；新地图没有完整图时安全显示无阴影。
- 修复 full-vertex-domain fallback 被重复施加 BaseVertex 所造成的整屏/半屏错误阴影。

### CPU 性能与受控优化基础

- 对已通过 allocation/generation 验证的 write-combined IB 采用有界顺序 bulk read，消除逐索引
  uncached 读取带来的高压 CPU 回归；同 DLL ABBA 中 ShadowCapture/PostGate 开销显著下降。
- 优化语义缓存查找、去重、临时分配、诊断原子计数与重复 replay 构建等热路径。
- 新增 generation-sealed Compact WorkTable、联合消费者剔除、Persistent GPU Package、持久
  点阴影 worker 与 CPU-MT 蒙皮合同。
- 未完成消费者 last-use/收益证明的 Package Consume、联合剔除 Consume 与 CPU-MT 默认仍关闭，
  不以实验路线冒充正式性能收益。

### WarVK JAPI 与 YDWE 作者工具

- 将 clean-room WarVK JAPI 正式内置到 DXVK `d3d9.dll`。通过 Warcraft stock native carrier
  转发 `warvk:v1`，不声明额外 Native，也不依赖 `war3map.dll` 提供接口。
- 发布修订移除了作者包中的 AI/Lua Loader、`WarVK.dll` 与伪装 `.blp` DLL carrier；正式版只支持
  在游戏启动前安装代理 `d3d9.dll`，地图侧初始化仅检测 bridge，不再请求运行时加载。
- 新增可选强类型 Hashtable 数据面：验证 `SaveInteger/SaveReal/LoadInteger/LoadReal` 的
  Game.dll 签名后，以私有表、序号、操作码和 commit/query 事务传递高频数值；其他 Hashtable
  调用无条件转发原函数。
- 新增点光创建/移动/颜色/强度/半径/点阴影控制，体积光与全局高度雾控制，以及独立光照时钟、
  天体轨迹和时间色温曲线。
- 新增闪电模板、连续 Ribbon、分支、贴图、脉冲/滚动/辉光、公式曲线与 2..1024 点 polyline。
- 新增有界 MathProgram/Curve 运行时，支持 scalar/vec2/vec3 表达式、参数、坐标模式、端点锁、
  实数/整数求值、有限差分导数与弧长查询。
- YDWE Catalog 按功能分类；CSM 级联、点阴影分辨率、时钟、闪电渲染、曲线坐标/分量和整数舍入
  均提供 Trigger Type/Params 下拉选项。加入 WarVK 分类图标与简要参数说明。

### 诊断、自动化与发布工程

- `runtime_status.json` 增加 CSM/TAA、Arena、queue、map epoch、replay validator、point worker、
  package 和资源驻留诊断。
- 加入 240 帧 GPU flight recorder、GPU incident JSON、崩溃转储、低磁盘 final-caster trace 和
  attach-only 跨地图记录器。
- AutoTest 增加阴影、点阴影、TAA、Arena、跨地图、JAPI、数学曲线、YDWE Catalog 与性能合同；
  后台性能测试可只关闭 Warcraft 自身 idle-sleep，不再依赖全局 `Sleep` Hook。
- 统一 Meson、DLL 资源、外部 Shader API、JAPI 显示与文档版本为 `1.2.0 Release`。

### 兼容性与已知边界

- 当前构建请求 Vulkan 1.3。请更新到最新官方显卡驱动；仅暴露 Vulkan 1.2 的驱动不满足要求。
- 目标游戏版本为 Warcraft III 1.27a x86；未知 `Game.dll` 签名会 fail-closed。
- TAA v2 仍为可选项，DirectInline 是发布默认值。
- 点光源开启点阴影后，部分地面与观察角度仍可能出现摩尔纹或带状伪影；1.2.0 尚未完全修复。
- 同一 Warcraft III 进程中退出地图后再进入另一张地图，仍可能发生持续性能下降、阴影异常及
  其他资源生命周期问题。1.2.0 的推荐方式是一次启动只游玩一张地图，切换地图前完整重启游戏。
- 跨地图连续游玩与剩余点阴影摩尔纹均延期到后续版本处理，不将隔离桌面结果表述为这些问题已解决。

## WarVK 静态阴影解决版 - 2026-07-08

### 重点更新

- 解决 Warcraft III 原生建筑静态阴影残留问题：默认在 `CUnitUIManager_RecordSetStructureShadow` 写入 `buildingShadow(+0x50)` 时阻断阴影文件名进入 UnitUI 类型记录。
- 保留并默认移除 `TerrainShadow_RenderListB` 旧版单位黑色圆影，让画面不再叠加原版 blob 阴影。
- 退役 `WriteMaskRegion / StaticStampPath / RegisterImage / DoodadStamp` 等历史静态阴影实验默认路径，保留为证伪资料和专项诊断入口。
- 整理静态阴影研究文档，明确 `CUnit+0x50` 不是阴影字符串，真正生产点是 UnitUI type record `+0x50 = buildingShadow`。

### 验证结果

- 实机日志确认 `DXVK War3Hook: CUnitUI buildingShadow BLOCK calls=768 blocked=768 mode=0 ... name=ShadowTreeofLife`。
- 用户实机确认建筑阴影完全不可见。
- `ninja -C build32` 通过。

## v1.1.0 - 2026-04-05

### 重点更新

- 修复了路径阻断器被错误渲染进魔兽争霸3场景的问题，避免非目标几何污染主渲染与阴影链路。
- 内置整合 `StormBreaker`，为项目提供更稳定的内存管理与运行时基础能力。
- 更新 `GPU Arena`，继续推进阴影捕获、几何预算与运行时资源管理。
- 接入第一阶段缓存机制，目前只对静态模型启用；动态单位、飞行单位、蒙皮多边形仍保持非缓存路径，避免阴影静止或姿态错误。

### 当前状态

- 静态模型缓存可用。
- 动态姿态接管仍在推进中，目标是后续改为“静态模型资源 + 每帧 Pose/Palette 更新”。
- 当前版本重点仍是稳定性与链路铺设，而不是完全接管动态模型顶点计算。
