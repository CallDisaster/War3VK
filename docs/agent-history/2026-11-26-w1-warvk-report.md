# W1 · WarVK 镜头与编辑器联动 · 2026-11-26

**结论：x86 候选已构建，Sonne 和 Echo Isles 的游戏内验收仍开放。** 地图可以请求当前镜头的距离、远面上限和近面。五个 S3 视场测点用同一公式复算，最大偏差 0.091°。联动假编辑器在真实 Windows 管道上以 60 Hz 发送 600 次镜头更新，收齐 600 个回执，最后一次读回在松手后 22.7 ms 到达。

本次两次隔离桌面预检都在创建限制令牌时返回 Win32 87，32 位桌面探针尚未启动。没有创建游戏实例，也没有本次候选的游戏截图。下文分别标明 1.27a 反汇编、作者的 S3 实机记录、本次离线图像测量和 x86 夹具结果。高 ZOFFSET 黑屏及 far_06 在特定方向整块消失，尚未定位到运行时的首个失败判断。[预检回执](D:/Video/GurreLieder_Cinema/astra_w1/runs/desktop-w1-f2fd0af3dd79/receipt.json)

## 交付物

| 项目 | 本次已验证 | 待实机验证 |
|---|---|---|
| B1 / B2 | 版本与指令校验、参数定位、范围修改、近面读回、失败回滚、地图与编辑器恢复路径；真 Game.dll 的只读映射和 x86 事务测试 | 地图 init 当场生效、退图还原、4/10/25 的近景与远山深度冲突 |
| B3 | 镜头矩阵构造公式、D3D 视口换算、五点拟合 | Sonne 各镜头实际矩阵和窗口布局 |
| B4 / B5 | 高机位原图像素与几何复投影；地形格、对象包围盒、六平面到 RenderQueue 的原生路径；仅改模型总体边界的对照地图 | 高机位消失的第一道判定、不同转向的实际地形格与远山去向、可用于生产的分块规则 |
| A | 配对、主线程执行、命令合并、对象映射、邮箱恢复、换图代数、镜头字段与矩阵协议、控制管道加固；假编辑器双进程往返 | Echo Isles 点光画面在 0.5 s 内跟随、真实拖动帧耗、实际重进恢复和玩家移动镜头回读 |

候选 DLL 为 **23,474,176 字节**，SHA-256 为 `794C75E987EF25FDBFA5DB951F4DF796AF6B79DCF9ED92A9BC15B85BEAA1A12A`。包内前端和 x64 宿主以及其他 WarVK 配套文件逐文件与指定的 gC 包核对。x64 宿主 SHA-256 为 `19D61B28718AC2B60D2970BD58090856A27190AA7289912857789CF3654099E3`。构建、八张测试地图和大文件在 D 盘，本次未部署到玩家目录。[候选 DLL](D:/Video/GurreLieder_Cinema/astra_w1/packages/794c75e987ef25fd/d3d9.dll) · [身份回执](D:/Video/GurreLieder_Cinema/astra_w1/w1-verified.json)

## B1 · 当前镜头的距离与远面

以下地址按 Game.dll 首选基址 `0x6F000000` 书写。实现在运行时使用模块基址加 RVA。沙盒原件为 i386 PE32，时间戳 `0x56BD0E1C`，SHA-256 为 `E04D1716603C075EB0C8E1E21CF1093A664ADC5249EFAB396BFA08D7B09D0C3A`。

* `0x6F3428E0` 是镜头实例的虚拟初始化路径。`0x6FA538B4` 是距离的 10000，`0x6FA538BC` 是远面的 10000。第三处 `0x6FA538F4` 属于另一字段。产品检查三处原始值，只改变活动实例上距离和远面的两处上限。
* `0x6F1F4170` 的游戏原生入口先取 UI，再从 `UI+0x254` 取当前镜头。`0x6F345760` 按字段派发。`camera+0xFC/+0x114/+0x12C` 分别是距离、远面、近面的参数引用。引用经双池索引和序号解析，实际夹取范围在参数对象 `+0x80/+0x84`。`0x6F33FDD0` 构造控制器，UI 的安装、替换、释放路径可见于 `0x6F34A3FD/0x6F3557F9/0x6F352A50` 一带。复制上限的时机属于**镜头实例初始化**；尚未实测不同重进流程会创建几次实例。
* 地图命令在调用时解析当前控制器。检查 PE、原始模板、指令见证、控制器虚表、三条引用的序号、现有上下限和目标页。两个可写字段都经 `VirtualProtect` 并恢复原保护。若第二次写入或近面读回失败，撤回已做的写入。镜头身份或预期值不符时拒绝。原始 Game.dll 文件和进程共享的只读模板都不需要改写。
* 首次成功时保存原距离、远面和近面。JASS 会话切换和地图退出恢复同一控制器并核对参数引用；已经换代的对象不会被旧地址写入。联动临时抬高上限时另存地图的原上限与近面，断开或 reset 时归还。地图随后显式设置范围可接管这个值。

地图作者在 init 触发器中先执行以下 JASS，再运行自己的镜头编排。第一项是上限，第二项是要立即采用的近面。均为 War3 世界单位，两项必填。协议拒绝非有限值和越界值。可用 `GetLocalizedHotkey("warvk:v1;system.lastErrorCode")` 或 `GetLocalizedString("warvk:v1;system.lastError")` 查询上一条命令的结果。

```jass
call Preloader("warvk:v1;camera.setLimits;r:300000;r:4")
call SetCameraField(CAMERA_FIELD_FARZ, 300000.0, 0.0)
```

上限闭区间为 10000–400000，近面为 1–100。未发命令、未从联动请求扩展范围时，地图走原有镜头范围。S3 在私有 Game.dll 副本改模板后多画出远景及约 17 MiB x86 增量是作者原有证据；本次未测候选的内存增量。

## B2 · 近面与深度精度

`0x6F342A91` 在初始化写入 100.0。近面是字段 7，setter 分支在 `0x6F345850`，getter 在 `0x6F343091`；两者走同一参数引用。原版近面参数的范围已容纳 4、10、25。命令通过游戏自己的 setter 设值并通过 getter 立即核对。投影路径 `0x6F341EA0` 还保证远面至少为近面加一小段间距。

下表是固定 far=300000 时，相邻可表示深度还原到视空间的距离差，单位为 War3 单位。按普通前向 D32F 的投影系数，用 float32 的相邻值计算。x64 的 D3D9 后端已有 D32_SFLOAT 路径。**这张表不能给出实际 z-fighting 像素数。**

| 视空间深度 | near 4 | near 10 | near 25 |
|---:|---:|---:|---:|
| 500 | 0.00373 | 0.00149 | 0.00060 |
| 5,000 | 0.373 | 0.149 | 0.060 |
| 70,000 | 72.94 | 29.18 | 11.68 |
| 135,000 | 271.47 | 108.46 | 43.43 |
| 200,000 | 593.74 | 237.92 | 95.32 |

在 40 单位/米的场景，near 4、深度 135000 时一个间隔约 6.8 米。近花需要 4 时值得逐镜头检查相邻山面的间距。若实测远山争深度，x64 要改善这一端，需要把世界深度投影、清零、比较方向、写入偏置、深度重建及读世界深度的水和效果同步改为 reversed Z；单换 D32 格式不能解决。游戏 CPU 在提交前丢掉的物件另有原因。[计算与测量数据](D:/Video/GurreLieder_Cinema/astra_w1/camera-audit.json)

## B3 · 视场和抬高的投影中心

`0x6F368480 → 0x6F346980 → 0x6F190210` 准备世界镜头，`0x6F190279` 调用 `0x6F0D31D0` 构造透视矩阵。设输入字段为弧度 F，游戏传入的矩形为 r，定义

```text
a = (r[3] - r[1]) / (r[2] - r[0])
v = F / sqrt(1 + a*a)
t = tan(v/2)
P00 = 1/(a*t)      P11 = 1/t
horizontalFOV = 2*atan(a*t)
cx = viewport.X + viewport.Width/2
cy = viewport.Y + viewport.Height/2
```

这里的 r 是游戏内部矩形。把客户区的 1902/963 直接代入 a 会产生误差。矩阵的离轴中心项为零。世界 viewport 与整个窗口的中心不同；编辑器以实际返回的 viewport 做 NDC 到像素的变换。作者的 S3 全景拟合给出 `cy=392.5`，客户区中心为 481.5，正好高 89 像素。这个像素差属于那次布局，不能用作其他窗口的固定偏移。此轮没有实际读取该次录像的 viewport 原始四元组。

| F 字段（度） | S3 实测水平角 | 用一个 a=1.785897 复算 | 差（度） |
|---:|---:|---:|---:|
| 40.000 | 34.2 | 34.191 | −0.009 |
| 51.774 | 43.6 | 43.677 | +0.077 |
| 71.422 | 58.7 | 58.609 | −0.091 |
| 74.342 | 60.7 | 60.724 | +0.024 |
| 85.290 | 68.4 | 68.403 | +0.003 |

a 是五点共同拟合值。反汇编确定矩阵构造，实测矩阵才确定某次 UI 布局的精确 a。[投影及深度审计](../../AutoTest/w1_camera_audit.py)

## B4 · 高 ZOFFSET 时世界全黑

字段 6 使用 `camera+0x1B4`，模板 `0x6FA538EC` 的值为 4096。初始化 `0x6F342C7C..0x6F342C8C` 一侧取负，得到参数级的 ±4096。作者观察到的有效范围与单个参数对象的范围可能不同。没有证据表明将这个界限拉高能恢复世界。

我复查 S3e 的 `t018/t026` 原图。在避开文字和界面的右侧 ROI（x 1260–1849，y 48–689）内，任一 RGB 分量大于 8 的像素占比从 **62.70% 降到 0.00%**；黑帧上 UI 仍在。用当时 F2 几何、归档地形、脚本给出的倾角与推算眼位，CPU 保守投影预测同一区域覆盖 **49.08% / 26.51%**。这个对照同时改变了俯角，眼位也是推算值。它只能说明按脚本拟定的视锥内还有几何。尚未判明黑帧是实际眼位、可见地形格、原生提交还是后续渲染的结果，本次未修改 ZOFFSET 行为。[旧图复核](D:/Video/GurreLieder_Cinema/astra_w1/s3-high-z-review.jpg)

## B5 · 远山整块消失

沿 1.27a 指令查到**候选表先于提交形成**：

1. `0x6F75DDF0` 清空 `CDoodads+0x40` 的候选数。`0x6F75DC40 → 0x6F7524D0` 把扫描范围转成地形网格坐标并夹在有效格内。扫描在 `0x6F75DEC2` 检查地形 sector（步长 0x94）的 `+0x4E & 1`，只有通过的格才遍历其物件索引。物件注册范围也调用虚表槽 82 后将两个角映射到格子（`0x6F7533F6/0x6F75340A/0x6F75341D`）。
2. 槽 67 许可后，`0x6F753A00` 用物件原点、实际缩放和模型局部界限生成世界盒。主模型创建后，`0x6F756F9C → 0x6F1392D0` 从模型资源拷角点。槽 82 的低角来自 entry+0x74，高角来自 +0x68。水平短边跨度大于 0.1 时会按长短边之比放大短轴；乘法围绕模型原点。对原点远离网格本体的模型，这也会移动包围盒中心。
3. `0x6F6EFEF0` 做严格 XY 矩形重叠测试；准备主模型后，`0x6F6EFF30` 对包围盒选角做六个平面测试。通过后 `0x6F75E068..0x6F75E06D` 写入索引。提交路径 `0x6F363020 → 0x6F76F060` 的 selector 4 进入 CDoodads，`0x6F75AC10` 还检查载入状态、显示状态与 entry 分组位，再于 `0x6F75AC66` 提交主模型。
4. 当前图中 `far_04=L04Y`，`far_06=L050`。按原 MODL 角点、单位缩放和实际原点，far_06 的槽 82 世界 XY 盒约为 **[−19076,118427] × [−260947,−123444]**。GU 地形为 193×129 个顶点，南沿为 y=−8192。这个盒映射到地形后，y 两端落在同一条边界格行。far_04 的计算也落在南沿。两个模型的盒在七个 line 机位的离线六平面测试中都能通过。这解释了正确的模型 extents 为何仍无法保证整块出现，也说明单靠“超出地图”解释不了二者的差异。
5. 作者的 `Yp25` 上 far_06 预期像素 44319，实画率 100%，中位深度 135295。`Ym25` 上预期 42978，实画率 0%，中位深度 132012。两次眼位相同。还缺两个角度下的实际**注册格、格可见位、最终索引和世界矩阵**，因此不能把具体失败归到某条比较上。[原生筛选指令](D:/Video/GurreLieder_Cinema/astra_w1/doodad-disassembly.txt) · [模型与机位复算](D:/Video/GurreLieder_Cinema/astra_w1/camera-audit.json)

**用于判因的最小地图实验已备好。** `line-wide` 保留 `line` 的脚本、放置、顶点、材质、动画及可玩区域。只给两个远山 MDX 的 MODL 设置以当前原点为中心的正方形 XY 界限，保留原 Z 并更新包围球。far_04 的局部 XY 均为 ±167424，far_06 为 ±186880。这样真实顶点和全部可玩地形都在总体 XY 边界内，并消除了槽 82 的长短轴修正。副本已重新打开并逐模型校验。此规则只在这两个模型上作诊断：若它恢复画面，再根据真实覆盖的格子收紧方盒并测提交成本。把所有装饰物的边界都扩大，会使游戏每帧检查更多对象。[对照图及模型哈希](D:/Video/GurreLieder_Cinema/astra_w1/maps/w1-sonne-line-wide.json)

新运行的 `receipt.json → observer.samples[].doodads` 记录这两个类型的实际角点、分组、有无主模型、扫描格数、其中地形可见的格数、是否进入提交表，同时记录所有扫描格中的可见格总数。观察器只读本次隔离游戏进程，表头或世代在读取期间变化则弃样。采样约一秒一次，适用于脚本停住镜头后的若干连续样本。零个可见注册格、与有可见格但未入表、以及已经入表而画面仍缺失，可在同一组截图中区分。

**画面对照的来源。** 我看过作者的 GU 与 StageG 旧对照片。大轮廓可辨，近景遮挡和水面差别明显。这张图只用于定位镜头，不能证明 W1 的像素或近面质量。新包没有产生可供比较的帧。[旧六镜头对照](D:/Video/GurreLieder_Cinema/claude/sonne_maps/s3/gfilm/cmpu_sheet.jpg) · [StageG 宿主原图](D:/Video/GurreLieder_Cinema/astra_mountain/StageG/review/host)

## A · 编辑器端可以对接的协议

* 按设计的开关、128 位随机管道名和 PEER PID 配对。当前用户 SID 与 SYSTEM 的受保护 DACL、`PIPE_REJECT_REMOTE_CLIENTS`、独占首实例、单连接、内核提供的客户端 PID 和持有的编辑器进程句柄共同限定对端。关闭时不启动联动线程。已有控制管道也使用本机限定和私有 DACL。
* 每包为 uint32 小端字节数及 UTF-8 JSON，最多 1 MiB。单向队列最多 128 条、约 2 MiB，单批最多 256 项。协议超限或无法保持队列上界时断开。管道线程收发；游戏主循环核对线程身份、合并同一 id 的同一设置和连续镜头，在游戏线程调用原有 JAPI 表。相机使用与测试入口共用的原生调用。
* 每条修改消息携带 `seq` 和 `mapEpoch`。稳定对象 id 是十进制字符串。创建返回的 WarVK id 属于该代，后续设置在执行前重映射。不同种类或不存在的对象会收到逐项错误。首次改邮箱字段时保留原值，reset、断连和换图销毁联动对象并还原相应字段。时钟修改还会推进 revision。显式 reset 遇到尚不能完成的对象或邮箱清理时返回错误，并在后续主循环重试。
* `welcome` 报告实际客户区尺寸、游戏 PID 和地图代数。`epoch` 等到新世界矩阵出现才发。`cameraState` 包含 JASS 实际字段、客户区、世界 viewport 及真实 D3D VIEW/PROJECTION。代理路径在 Present 取该帧选中的世界镜头；进程内路径在主地形阶段结束读设备变换。发送限频 10 Hz 且去重。镜头字段在游戏线程采样，矩阵来自最近发布的世界绘制，两者在运动中是否精确落在同一逻辑帧尚无实机核对。未核实的地图文件名省略。
* 旧控制管道的 `capture_final_frame` 只接受当前游戏 `WarVK\Temp` 下的 BMP。逐层检查目录，固定路径节点直到编码完成，拒绝目录跳出、重解析点、ADS 和多硬链接文件。已有本地文件投递式取证仍依原合同输出，S3 采集器使用的是这个入口。
* [设计附录](../plan/2026-11-25-w1-live-link.md) 已补充可复制的消息、字段、单位和局部雾范围。球半径 0.5–100000，坐标各轴 ±1000000，密度 0–2，羽化 0–1，盒边全长和圆柱全高 1–200000，旋转角绝对值最多 360000°。

## 验证和复跑

在仓库根目录用 PowerShell。构建和游戏包装器各自检查 `PAUSE_HEAVY` 并以 `astra-rt` 获取相应租约，构建为 BelowNormal、`ninja -j2`。构建目标限定到 W1 x86 产品和相关测试。

```powershell
$b = 'D:/Video/GurreLieder_Cinema/astra_w1/build32_w1_20261126'
$targets = 'src/d3d9/d3d9.dll','src/d3d9/war3_camera_limits_test.exe','src/d3d9/war3_live_link_test.exe','src/d3d9/war3_japi_v1_protocol_test.exe'
python -B AutoTest/w1_build.py @targets
meson test -C $b --no-rebuild --print-errorlogs war3_camera_limits war3_live_capture_destination war3_live_link_off war3_japi_v1_protocol
& "$b/src/d3d9/war3_camera_limits_test.exe" E:/Work/War3_AutoTestSandbox/Game.dll
python -B AutoTest/w1_editor.py
python -B AutoTest/w1_camera_audit.py
python -B AutoTest/w1_maps.py stock 4 10 25 highz line line-wide echo
python -B AutoTest/w1_game.py package
```

**本次运行结果。**

| 检查 | 实际结果及失败条件 |
|---|---|
| 产品构建及第二次构建 | 成功；同目标第二次 `ninja: no work to do`。独立工作目录、全程使用构建锁。 |
| Meson | 四项全过。相机事务对正常设置及还原断言；故意把第二个上限改成 9999、让近面 setter 忽略一次写入，均被拒绝，已写上限恢复。真实沙盒 DLL 的额外检查返回 `transaction=0 genuine image=checked`。 |
| JAPI 协议 | 即使没有 renderer 也能解析地图 init 命令进入测试后端；400001 上限和零近面报范围错误。 |
| 截图和开关 | 检查 ACL 的两条允许主体、合法文件、硬链接、越界路径与 ADS；关闭联动时启动测试保持关闭。移除相应校验将使负例断言失败。 |
| 假编辑器 | 真实 x86 服务端、另一个进程连接请求遭拒。正式配对后创建/改色/改半径，拒绝错 id；600 次请求全部 ACK，实际调用 585 次，发出 93 个 cameraState，松手至最终读回 22.7 ms。重置、模拟地图代数 1→2、旧代数拒绝、重发及断连清理通过，回调错误线程计数 0。夹具替换 JASS、设备及邮箱后端，发送的 VIEW/PROJECTION 是测试矩阵。 |
| 相机审计和制图 | PE 常数与五点 FOV 容差通过；合成双地形格样本区分未入表与进入可见格，并拒绝错误虚表。七张脚本图通过 pjass 与 MPQ 脚本读回；第八张继承 line 脚本并校验两份修改后的模型本体。 |
| 游戏 | 限制令牌预检失败。Sonne、Echo 的新游戏画面、实际拖动帧耗、进图/退图恢复、远端机器连接实验、玩家操作回读、两种地图运行时的联动像素等价本次均无实测。 |

[Meson 日志](D:/Video/GurreLieder_Cinema/astra_w1/build32_w1_20261126/meson-logs/testlog.txt) · [假编辑器回执](D:/Video/GurreLieder_Cinema/astra_w1/editor-test.json) · [构建日志](D:/Video/GurreLieder_Cinema/astra_w1/build.log)

**实机续验顺序。** 先跑第一条；只有预检成功才继续。每个 `--survey` 都在单独隔离实例内运行，配对客户端只读镜头，地图脚本拥有镜头控制权。包、八张图、各自的 SHA 回执已在 D 盘。镜头布置使用提供的 `scene_gu`，保留原地图可玩区与镜头范围。

```powershell
python -B AutoTest/w1_game.py preflight
python -B AutoTest/w1_editor.py --survey stock
python -B AutoTest/w1_editor.py --survey 4
python -B AutoTest/w1_editor.py --survey 10
python -B AutoTest/w1_editor.py --survey 25
python -B AutoTest/w1_editor.py --survey highz
python -B AutoTest/w1_editor.py --survey line
python -B AutoTest/w1_editor.py --survey line-wide
python -B AutoTest/w1_editor.py --game
```

* 所有路径在 `D:/Video/GurreLieder_Cinema/astra_w1/` 下。逐次启动的记录在 `runs/va-auto-w1*/receipt.json`，图在 `captures/<run>/t*.bmp`，镜头字段和矩阵在 `survey-<arm>-*.jsonl`。应核对 stock 的 10000 上限，以及命令臂的实际 FARZ、nearZ 和同一镜头中的近岩/远岭像素。highz 对齐画面黑下来的时点，line 与 line-wide 只对稳定机位做逐对象比较。
* Echo 模式在起始目标点上方放灯，通过受限控制管道抓红灯、改色加大半径后的蓝灯、以及重进重发后的图。证据在 `echo-pictures-*/`，完整成功另写 `editor-echo.json`。改色门要求中心世界 ROI 至少 100 像素的蓝减红差增加 12 级，并在 0.5 秒内取得对应截图。另检查 10 秒拖动的最终读回和全部回执。图片及误判可能性需要人工对照；这些是已备的复跑门槛。
* 沙盒预检若再次给出 `CreateRestrictedToken failed: Win32=87; no privilege/fallback change allowed`，该次接续仍停在游戏启动前。本次没有遗留 W1 游戏实例。

## 本次改动文件

以下按仓库相对路径列出。工作树原有的其他修改不属于此次 W1。

| 目录 | 文件 | 用途 |
|---|---|---|
| `src/d3d9/` | `meson.build` | 产品源与 x86 测试目标 |
| `src/d3d9/war3/game/` | `war3_camera_limits.h`、`war3_camera_limits.cpp`、`tests/war3_camera_limits_test.cpp` | 活动相机的版本/身份检查、范围所有权、近面、事务与二进制测试 |
| `src/d3d9/war3/japi/` | `war3_japi_v1.h`、`war3_japi_v1.cpp`、`tests/war3_japi_v1_protocol_test.cpp` | 地图命令、载体查询、生命周期及协议断言 |
| `src/d3d9/war3/hooks/` | `war3_hook_lifecycle.cpp`、`war3_hook_render.cpp`、`war3_jass_command_bridge.h`、`war3_jass_command_bridge.cpp` | 游戏主线程消费、进程内世界矩阵、共用读写镜头入口 |
| `src/d3d9/war3/platform/` | `war3_proxy_frame.cpp`、`war3_runtime_bootstrap.cpp` | 代理路径已选世界矩阵、地图退出恢复 |
| `src/d3d9/war3/tools/` | `war3_live_link.h`、`war3_live_link.cpp`、`war3_live_transport.h`、`war3_live_transport.cpp` | 协议、命令归并和恢复、线程间传送及配对 |
| 同上 | `war3_local_pipe.h`、`war3_capture_destination.h`、`war3_control_plane.cpp`、`war3_frame_capture.cpp`、`tests/war3_live_link_test.cpp` | 本地访问控制、截图目的地、生命周期及 x86 夹具 |
| `AutoTest/` | `w1_build.py`、`w1_maps.py`、`w1_ring_bounds.ps1`、`w1_game.py`、`w1_editor.py`、`w1_camera_audit.py` | 带锁构建、地图副本、边界对照、隔离运行/观测、编辑器对端、离线测量 |
| `docs/plan/` | `2026-11-25-w1-live-link.md` | 对接字段与 fog 数值附录 |
| `docs/agent-history/` | `2026-11-26-w1-warvk-report.md` | 本回执 |

构建、地图和包合计约 1.06 GiB，位于 D 盘。E 盘只保留源码、测试与文档；制图用的临时 MPQ 在校验后移除。没有改动或重建 f8 前端、线协议和 x64 宿主，没有提交。
