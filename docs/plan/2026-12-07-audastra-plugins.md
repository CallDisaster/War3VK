# Audastra 插件系统，WarVK 做第一个插件 · 2026-12-07

用户 12-07 的设想（原话）：

> 请你继续推进WarVK在Audastra的插件化适配，有用户反馈想要Audastra支持插件，或许我们可以将WarVK作为第一个插件示例。在Audastra兼容完毕之后我们再准备我们的Sonne项目，请你继续吧，请你将我的设想转告给另一个线程还有就是除了我们图形化项目的插件，其他各方面建议也要适配插件可自定义，界面、保存、设置、甚至自定义一整套编译流程...

用户随后补充：

> 我所说的这些方向只是示例，不代表全部，我建议你还是让Audastra线程自己想一下还有哪些方面需要开接口的。

所以本文的贡献点清单只是起点。完整的接口清单由编辑器线程对照全部代码自己盘点（见 §9），本文按它的结果修订。

接着 `2026-11-29-w3-viewport-lighting.md`（W3 视口光影）和 `2026-11-25-sonne.md`。Sonne 等本计划的 P2 完成后再开。

## 1. 目标

- 用户和第三方能给 Audastra 写插件。插件能扩展五个方面：**界面、保存、设置、编译流程、视口渲染**，另加 MCP 工具和测试运行。
- **WarVK 是第一个插件，也是 SDK 的示例。** 今天散在编辑器里的 WarVK 功能（约 60 个文件，8 个模块）全部改走插件接口。WarVK 走得通，接口才算够用。
- **装不装插件，地图都不坏。** 没装某个插件时，地图里属于它的数据原样保留，保存时不丢也不改。
- **正式版是否带 WarVK，只取决于是否打包插件。** 这一条取代今天的 CMake 选项 `AUDASTRA_WARVK_FEATURES` 和 `WarVKFeaturesShown()`。预览版照旧带。

不做的事：

- 不把 Qt 的 C++ 类开放成第三方接口。编辑器锁定 Qt 6.8.3，所有 `QtModules/*` 都是静态库，Qt 控件接口一变，第三方插件就全坏。
- 不让地图自动运行编辑器插件。地图里只能带数据，以及游戏端模块（见 §4.11）。
- 不在本计划里做在线插件市场。

## 2. 原则

1. **先声明，后代码。** 能用清单写清的就不写代码，比如设置项、文件、菜单、外部命令的编译步骤。大部分用户插件应当只有一个 `plugin.json`。
2. **内置功能也走同一套接口。** 编辑器自己的保存阶段、脚本段、设置页和 MCP 工具都登记成"内置贡献"。插件用的接口就是编辑器自己在用的接口，不另开后门。
3. **输出必须确定。** 同样的输入，保存出来的字节必须一样，否则无法回归测试。
4. **插件出错只影响它自己。** 校验失败、超时或崩溃的插件会被标出来并停用，编辑器照常保存，并提示哪个插件没跑成。
5. **数据归插件所有，由编辑器保管。** 插件的地图文件、脚本段和对象字段都登记在清单里，编辑器认得出它们属于谁。

## 3. 现状（12-07 只读调查，Audastra main 8a087bf2，几处已抽查）

**Audastra 没有通用插件系统。** 编辑器侧唯一从 DLL 加载的代码是渲染后端。下面几处已经是好用的接缝（路径相对 Audastra 仓库根）。

**完整盘点以编辑器线程的为准：** Audastra 仓库 `internal/docs/PLUGIN_INTERFACE_SURVEY_2026-12-07.md`（本地，未提交）。它列了 107 个候选、"明确不开放"清单，以及对本节的更正。本节下表已按更正改过保存一行，其余更正见那份文档的 §2：

- `OwnedMemberSpec` 只是读规格，推广时要同时改五处；
- `RenderSupport` 以 PUBLIC 方式链接 `WarVKLighting`；
- `WarVKFeaturesShown()` 有 17 处引用；
- `provider.json` 里没有 SHA；
- `RegisterTool` 同名会静默覆盖；
- "插件"一词至少有 6 种意思。

| 方面 | 现有 | 插件化的接缝 | 工作量 |
|---|---|---|---|
| 渲染后端 | 带版本的 C 函数表：`structSize`，只在末尾追加的可选槽，能力位，加载失败退回 D3D11（`WorldViewport.cpp:36`, `:232-253`）。ABI 头文件在外部仓库 War3RenderCore（锁定 0.1.29 / `e1436f25`） | 把两值枚举 `RenderBackend`（`WorldRenderAdapter.h:31-40`）换成"清单 + 后端 DLL 列表" | 小到中 |
| 界面 | `ModuleRegistry`（模块切换器，静态列表在 `QtApp/EditorParts.cpp:47-66`）；`Services::CommandRegistry`（运行时可增删，接命令面板）；`AgentSettingsDialog::AddApplicationPage`；地图设置用内部 `addForm()` | 插件贡献模块、命令、设置页和地图设置页。菜单、工具栏、页头还是手写的，要补贡献接口 | 中 |
| 设置 | 编辑器设置是 QSettings 注册表 `HKCU\Software\CallDisaster\Audastra[-<profile>]`，键平铺无命名空间；地图级是编辑器自有的存档成员 `EditorProject::OwnedMemberSpec`（`EditorProject.h:413`） | 每个插件一个键前缀；把 `OwnedMemberSpec` 推广成插件声明的成员 | 小 |
| 保存 | `MapSaveService` 的 `Execute` 是约 21 道写死的关卡，没有阶段表；补文件靠 `task.replacements`/`removals`；只有两个函数槽 `prepareFinalDerived`（脚本之后、发布之前）和 `beforePublish`（最后否决），调用方靠 `previous = std::move(...)` 的约定手工串联（`MapSaveRun.cpp:66`, `:389`），没有任何东西强制（`HLua/Build.cpp:261` 是直接赋值） | "保存参与者"注册表：四个明确挂点，每个挂点上是有序列表 | 中 |
| 脚本和编译 | 脚本生成是写死的 C++：`MapScriptInputs` 里有固定的 `warvk` 字段，各段列在 `MapSections.h`；工具链阶段 inject/preprocess/wave/template/vjass/jasshelper/check/pjass，引擎只有 `Builtin/External` 两值；模板库是 if/else 写死的；`profiles/` 和 `module-loaders.json` 都在配置期转成 C++，运行时不读文件。HLua 的 Test/Build/Dist 实际上是第二条写死的编译流程 | 脚本段注册表、模板库注册表、可插拔的编译步骤（以 HLua 为样板）；测试运行用 `MapTestArtifact::gameEnvironment` | 中到大 |
| MCP | `McpServer::RegisterTool(ToolDefinition)` 运行时可注册，带权限位 Query/Edit/Save/External；实时编辑器里的 `LiveWarVKTool` 记录已经是一种"贡献"格式；`ExternalMcpManager` 已能接外部 stdio/HTTP MCP 服务 | 插件交 `ToolDefinition`；外部进程插件可以直接是一个 MCP 服务 | 小 |
| 清单和加载 | 游戏侧已有两种清单：外部依赖的 `provider.json`（schema、abi、SHA-256），JAPI 2.0 的模块清单加 `PinnedDllLoader`（只加载 SHA 在信任列表里的 DLL）。两者都是 x86 游戏侧的 | 编辑器侧照搬：清单、`structSize/abi`、分阶段生命周期、SHA 固定 | 中 |
| 通用加载器 | 没有（无 `QPluginLoader`，无插件目录扫描） | 新写：扫描、清单、版本检查、生命周期 | 中到大 |

**另有两个容易踩的坑：**

1. **"插件"一词在仓库里已经有三种意思。** 分别是渲染插件 DLL、KKWE/YDWE 游戏插件（`MapTestRuntimeLayout::PluginConfig`），以及 YDWE 框架编译插件（`ScriptProfileUnsupportedPlugin`）。
   - "模块"也有三种意思：`EditorModule`、游戏运行时模块、`CapabilityRegistry::Modules()`。
   - 建议界面上叫"插件"，代码里统一用 `EditorPlugin` 前缀和 `src/Plugins/` 目录，不和上面这些混用。
2. **"Audastra-Pre"不是一个构建。** 它只是设置档名（`--settings-profile`）。预览版和正式版只差几处：`AUDASTRA_WARVK_FEATURES`、`AUDASTRA_DEV_SOURCE_FALLBACKS`、版本号后缀、更新通道。

## 4. 插件包和贡献点

### 4.1 插件包

```
<插件根>/
  plugin.json          清单（必需）
  schemas/             设置的 JSON Schema
  lua/                 Lua 代码（可选）
  bin/                 原生 DLL（可选，x64）
  tools/               外部程序（可选，编译步骤或外部插件进程）
  ui/                  声明式界面：页面、表单布局
  i18n/zh-CN.json      文案
  game/                游戏端模块，保存时按清单打进地图（可选）
```

搜索位置：

1. **安装目录 `plugins/`**：内置插件，随安装包发布，SHA 固定（照 `PinnedDllLoader` 的做法）。
2. **用户目录 `%APPDATA%\Audastra\plugins\`**：用户自己装的插件，首次启用时确认权限。
3. **项目目录 `<地图项目>\.audastra\plugins\`**：团队共享，**只能是纯声明**（12-07 定）。
   - 要跑 Lua、外部程序或 DLL 的插件，必须先装到用户目录。
   - 项目插件里的编译步骤只能引用已安装插件提供的程序，不能自带可执行文件。
   - 这样打开一个下载来的地图文件夹，不会自动执行任何东西。

### 4.2 清单（示意，字段名以 P0 定稿为准）

```json
{
  "id": "warvk",
  "name": "WarVK 光影",
  "version": "1.0.0",
  "api": "^1.0",
  "runtimes": { "native": "bin/audastra-warvk.dll", "lua": "lua/main.lua" },
  "activation": ["onMapMember:audastra/warvk.ini", "onCommand:warvk.*", "onRenderBackend:vulkan"],
  "permissions": ["native-code", "test-run", "named-pipe"],
  "contributes": {
    "mapSettings": [{ "id": "warvk", "member": "audastra/warvk.ini", "format": "ini", "schema": "schemas/map.json", "page": "地图设置/WarVK" }],
    "mapMembers": ["audastra/warvk.ini", "WarVK/materials.ini"],
    "scriptSections": [{ "id": "AudastraWarVKInit", "language": "jass", "generator": "native:WarVKInitSection" }],
    "objectFields": [{ "id": "warvk.far", "types": ["doodad", "destructable"], "kind": "bool", "label": "远景" }],
    "viewport": { "renderBackends": [{ "id": "vulkan", "abi": "War3RenderV2", "dll": "bin/war3-render-vulkan.dll" }] },
    "mcpTools": [{ "name": "map_warvk_get", "permission": "query", "handler": "native:McpWarVKGet", "schema": "schemas/mcp_get.json" }],
    "testRun": { "prepare": "native:PrepareLiveLink", "collect": "native:CollectLiveLink" }
  }
}
```

- `api` 是插件接口的版本范围，跟编辑器版本号（今天 0.5.14）无关。编辑器可以同时提供几个接口大版本。
- `activation` 决定插件何时加载，避免启动时把所有插件都拉起来。
- `permissions` 在首次启用时列给用户看。没声明的能力，运行时一律拒绝。

### 4.3 设置

三层设置都按 schema 自动生成界面，插件不用写界面代码：

| 层 | 存在哪 | 界面 | 撤销 |
|---|---|---|---|
| 编辑器级 | QSettings 里插件自己的前缀 `plugins/<id>/...`，跟着 `--settings-profile` 走 | 设置 → 插件 → <名字>（经 `AddApplicationPage`） | 不进 |
| 项目级（暂不做：`.w3x` 没有项目目录；`.forge` 工程的插件段放 P3） | `<项目>\.audastra\settings\<id>.json` | 项目设置 | 不进 |
| 地图级 | 插件声明的存档成员（推广后的 `OwnedMemberSpec`），WarVK 就是 `audastra\warvk.ini` | 地图设置 → <名字> | 进撤销栈 |

- schema 支持的类型：bool、带范围的整数和实数、枚举、颜色、方向、字符串、文件，以及对象列表（如点光）。
- 字段可以标成"实时"：一改就通知视口和联动。
- 每份 schema 自动得到一对 MCP 工具 `plugin_settings_get` / `plugin_settings_set`，参数里带插件 id。WarVK 现有的 `map_warvk_get/set` 留作别名，名字和返回格式都不变。
- schema 带 `version`，迁移函数由插件提供。读到旧格式先迁移再显示。
- 今天的设置对话框在提交时按名字认页面，把值抄进固定结构 `ApplicationServicePreferences`。插件页要走一条通用的提交路径。

### 4.4 保存

**保存参与者**有四个明确的挂点（12-07 按编辑器线程的修订稿定）。每个挂点上是有序列表，不再靠 `previous` 闭包手工串联。每个参与者要声明自己的写集合，写集合以外的成员一律由宿主拒绝：

| 挂点 | 位置 | 能做什么 |
|---|---|---|
| Validate | 预检（今天 Preflight 的位置） | 返回诊断：代码、级别、位置、说明。`error` 级挡住保存，可点到出错处。WarVK 现有的 `WARVK_*` 错误码搬到这里 |
| ContributeMembers | 今天 `prepareFinalDerived` 的位置 | 写自己声明过的成员 |
| Verify | 今天 `beforePublish` 的位置 | 只读，只能否决 |
| AfterSave | 回读之后 | 只发通知 |

- 脚本段（P1）在 `script-build` 内部，另算一个挂点。
- 今天串起来的那几个 lambda（小地图、DIS 图标、运行库、WarVK）原样登记成 `core` 参与者，顺序不变。
- 初稿里改写整包的 transform 取消：
  - 原地保存要求不受影响的成员逐字节不变，改写整包和这一点矛盾；
  - 加密或混淆以后，编辑器自己就打不开这张图了，回读核验也失去意义。
  - 改成"导出目标"：正常保存成功以后，另外生成一个文件。

**另外两类贡献：**

- **脚本段。**
  - 把 `MapScriptInputs::warvk` 这种写死的字段换成脚本段注册表：每段带插件 id、插入位置（全局区、main 开头、某个玩家初始化之后……）和生成函数。
  - 编辑器自己的各段（`MapSections.h`）也登记进去。
  - 插件的设置改动会触发脚本重建，这一点今天写死在 `MapScriptRebuild.cpp:189`。
- **保存目标。**
  - 插件可以提供另一种存法：按文件夹存项目、导出成别的游戏版本、另存一份发布包。
  - 内置的 `.w3x` 写出器（`archive-in-place` / `archive-candidate`）也登记成一个保存目标。

**验收：** 同一张图，插件化前后保存出来的地图逐字节相同。

### 4.5 编译流程

今天有两条写死的流程：

- **地图脚本**：`script-build` 里依次是 inject、preprocess、wave、template、vjass、jasshelper、check、pjass。
- **HLua**：Test、Build、Dist 三个目标。

两条流程都改成由"步骤"组成的图，内置流程就是默认的那张图。

每个步骤要声明：

- `id`；
- 输入和输出：有名字的产物，如 `script.jass`、`script.lua`、`objects`、`archive`；
- 执行方式：内置、Lua、原生，或外部程序；
- 缓存键：输入的哈希加上步骤版本。

插件能做三件事：

- **加步骤**：插在某步之前或之后。例如在 vjass 之后跑一个自己的检查器。
- **换步骤**：替换某一步的实现，例如换一个 jasshelper。两个插件换同一步时让用户选。
- **整套流程**：提供一整条新流程，称为"编译方案"。在 地图设置 → 编译 里按图选用，不选就用默认流程。HLua 的三个目标就是第一个内置编译方案。

模板库和编译配置（今天在配置期转成 C++）改为运行时注册。插件可以带自己的模板库和编译配置。

外部程序是最省事、也最安全的写法，任何语言都能写：

```json
{ "id": "mytools.preprocess", "after": "vjass",
  "run": { "process": "tools/jpp.exe", "args": ["${in:script.jass}", "-o", "${out:script.jass}"] },
  "diagnostics": "gcc" }
```

- 外部程序在临时编译目录里运行。
- 退出码决定成败。
- 输出按 `file:line: message`（或每行一个 JSON）解析成诊断，在编译面板里能点。

编译方案可以导出，团队共用同一条流程。

### 4.6 界面

- **命令**：直接用 `Services::CommandRegistry`，它已经支持运行时注册，也已经接进命令面板。插件只是多了一个来源。菜单、页头、工具栏和右键菜单都只是命令的摆放位置；今天是手写的，要补"摆放贡献"接口。
- **模块**：插件可以往 `ModuleRegistry` 加一个模块（切换器里的一页）。今天已经有一个 `PlaceholderModule("ai")`。
- **面板和页面**：停靠面板、地图设置页、对象编辑器分组、世界页侧栏、状态栏项。
  - 第三方先用声明式布局：`ui/*.json`，用 QtUiKit 的控件按数据生成，由 Lua 驱动。
  - 原生 Qt 控件只给"同版本插件"用（见 §5）。
- **主题、键位、布局预设**：都是纯数据贡献，布局今天存在 `shell/layout-v1`。内置面板可以隐藏或移动，但不能被插件替换。
- **事件**：打开或关闭地图、选择变化、撤销栈变化、视口镜头变化、保存和编译的进度。

### 4.7 视口

- **渲染后端。**
  - War3Render V2 接口原样变成 `renderBackends` 贡献点。
  - `ValidApi` 的检查、能力位和"不兼容就退回 D3D11"的逻辑都保留。
  - `war3-render-vulkan.dll` 进 WarVK 插件包；D3D11 后端留在编辑器里，作为永远可用的保底。
- **叠加层**：在视口里画标记、线框和图标，如点光标记。插件给世界坐标，编辑器负责画。
- **工具**：鼠标交互模式，如点击放置点光。编辑器给出拾取结果（地面点、选中对象），插件返回要做的编辑，编辑进撤销栈。

### 4.8 对象数据

插件可以给某类对象加字段，如 WarVK 的"远景"。

- 字段值存在插件声明的成员里，不写进游戏的对象数据格式（那个格式里没有它的位置）。
- 对象编辑器里显示为一个分组。

### 4.9 MCP

- 插件交 `ToolDefinition`（名字、说明、参数 schema、权限位、处理函数）。实时编辑器照今天 `LiveEditorTools::AddTool` 的做法，统一补上身份、版本和写锁检查。
- 工具名要带插件前缀；WarVK 的旧名字保留。
- 没装插件时，这些工具不出现。
- 调用失败只返回插件的错误码，MCP 服务不会掉线。
- **外部进程插件可以直接是一个 MCP 服务。** 现成的 `ExternalMcpManager` 负责拉起进程和转发，清单里只需多写几项：它贡献哪些命令和编译步骤。

### 4.10 测试运行

- **prepare**：在 `PrepareMapTest` 里调用。插件可以往 `MapTestArtifact::gameEnvironment` 加环境变量、准备文件、开管道。WarVK 的联动（`WARVK_LIVELINK`、`_PEER`、`_PIPE`）就挂在这里。
- **collect**：游戏退出后调用，返回的结果放进 `map_test_result` 里以插件 id 为键的一节。现有的 `warvk_live_link` 就是这一节。

### 4.11 游戏端模块

- 插件可以声明随地图分发的游戏端文件，保存时由 contribute 阶段打进地图。
  - 例子：WarVK 的 `warvk_modules\*.dll`，模块 ABI 见 `2026-10-23-warvk-generic-module-loader.md`；
  - 例子：sdk/japi 的模块和 `provider.json`。
- 编辑器只负责打包和校验（SHA），不负责在游戏里加载。

## 5. 运行方式

| 方式 | 适合 | 隔离 | 谁能用 |
|---|---|---|---|
| 纯声明（只有 plugin.json） | 设置页、菜单、外部程序的编译步骤、主题、键位 | 不跑代码 | 所有人 |
| Lua（进程内，按权限开放 API，每个插件一个 Lua 状态） | 校验、脚本段生成、小工具、MCP 处理函数 | 沙箱，有超时 | 所有人 |
| 外部进程（JSON-RPC / MCP） | 编译器、语言工具、重计算 | 进程隔离，崩了不影响编辑器 | 所有人 |
| 原生 C ABI DLL | 渲染后端、编解码、性能敏感的工作 | 无 | 内置插件；用户插件需明确同意 |

原生 C 接口沿用渲染插件的做法：

- 编辑器交给插件一张带 `structSize` 和版本号的宿主函数表，插件交回自己的函数表。
- 跨边界只有 C 类型、句柄和 UTF-8 字符串，不传 Qt 或 STL 对象。
- 新增函数只往末尾加，可选槽用前先查 `offsetof + sizeof` 和是否为空。

初稿里的第五种"同版本 Qt 插件"取消（12-07）。

- 原因：编辑器自己的库全部是静态库，只有渲染后端是 DLL。插件 DLL 只要用到 `EditorProject`、`ThemeManager` 这些类，就得把静态库再链一份进去，单例和缓存都会变成两份。
- 替代做法：WarVK 的原生界面（点光表、材质面板、世界页工具栏）在 P1 和 P2 期间留在编辑器二进制里，作为 builtin 贡献登记，**只在 WarVK 插件包已安装并启用时激活**。这和今天正式版"代码在、不显示"的实际情况一样。
- P3 用公开接口（SchemaForm、对象列表表单、叠加层、工具会话）逐步替换这些界面；替换不了的列成清单，逐项补接口。

## 6. 版本、兼容和安全

- **接口版本**：语义化版本。小版本只加不删，大版本可以并存一段时间。插件的 `api` 范围对不上就不加载，插件管理器里写明原因。
- **数据版本**：插件的成员和设置都带 schema 版本。读到比插件更新的数据时只读、不改、不删。
- **缺插件时**：地图里属于未安装插件的成员、脚本段、对象字段和设置节都原样保留。打开地图时提示一次，例如"此地图用到了插件 WarVK（未安装），它的数据会原样保留"。
  - 脚本段的处理：保存时不重新生成，也不删除，沿用地图里已有的那段。今天的 `MapSaveScriptPreservation` 已经有类似的保留逻辑，可以接着用。
- **安全模式**：命令行 `--safe-mode`，或者上次启动时有插件崩溃，就只加载内置插件。
- **崩溃归属**：进程内插件的每次调用都记下插件 id 和贡献点，崩溃报告能写明是谁、在哪。连续出问题的插件自动停用，下次启动时询问。
- **权限**：
  - 文件访问默认只能碰地图、项目目录和插件自己的目录；
  - 权限用固定词表，和 MCP 的四档对应：`map.read`、`map.edit`、`map.save`；`process`、`network`、`native` 属于 External 档，另加首次确认；`game.env` 表示可以往测试局加环境变量和游戏端载荷。

## 7. WarVK 迁移成插件

| 今天 | 位置 | 改成 |
|---|---|---|
| 产品开关 | `ProductFeatures.h:9`，CMake `AUDASTRA_WARVK_FEATURES` | 插件是否安装、是否启用 |
| warvk.ini 地图设置 | `WarVKMapSettings.h:16`、`ProjectWarVKSettings.cpp:16`、`MapWarVKPage.*`、`MapSettingsModule.cpp:705` | `mapSettings` + `mapMembers`；页面 P2 原样搬，P3 改成 schema 生成 |
| 点光表、点光面板、点击放置 | `WarVKPointLightTable.*`、`WorldPointLight*`、`WorldModule.cpp:411` | 地图设置里的对象列表 + 视口叠加层和工具 |
| `AudastraWarVKInit` 脚本 | `MapScript.h:86`、`MapWarVKInit.cpp:66`，调用写死在 `MapGlobals.cpp:135`、`MapPlayers.cpp:281/286/344`；`omitWarVKObjects` 一路传到 `ScriptSavePreparation.cpp:345` | `scriptSections` |
| 远景复选框 | `ObjectWarVKFar.cpp` | `objectFields` |
| 世界页工具栏（WarVK 光照、时间、太阳阴影、阴影分辨率）和材质、点光停靠栏 | `WorldPanels.cpp:268`、`WorldModule.cpp:411` | 命令 + 工具栏摆放 + 停靠面板 |
| 渲染后端选择 | `WorldRenderAdapter.*:31-92`、`WorldEffectsSettingsPage.cpp:64` | `renderBackends` 列表 |
| Vulkan 光影实现 | `Render/WarVKLighting/`、`Backend/Vulkan/VulkanSunShadows*`、`VulkanPointLights*`、`VulkanModelShadows.cpp` | 随 `war3-render-vulkan.dll` 进插件包 |
| 表面材质 `WarVK\materials.ini` | `SurfaceMaterialTable*`、`ProjectSurfaceMaterials.h`、`LiveEditorSurfaceMaterialTools.cpp` | `mapMembers` + MCP |
| 联动 | `WarVKLiveLink.cpp`、`WarVKLiveLinkController/Actions`、`MapTestActions.cpp:151`、`MapTestSettingsPage.cpp:162` | `testRun` + 编辑器级设置 |
| MCP | `LiveEditorWarVKTools.*`（`LiveWarVKTool`）、`McpToolWarVK.cpp` | `mcpTools`，旧名保留 |
| 命令行探针 `--probe-world-warvk-lighting` | `Main.cpp:181`、`WorldProbeActions.cpp:58` | 插件贡献的命令行命令 |
| 状态栏 | `MainWindowChrome.cpp:339` | 状态栏项 |

**不搬：** 下面几个名字带 `warvk`，但属于界面运行时，不是 WarVK 光影，留在编辑器核心：

- `warvk_loader_raw.ai`（`MapRuntimeBoot.cpp:14`）
- `warvk_runtime_module.dll`（`RuntimeModuleBoot.cpp:24`）
- `warvk_runtime.blp`（`MapRuntimePackage.cpp:223`）
- `WarVKAIInit`

其余零散处（如 `ModelGameLimits.cpp:40`、`WorldTerrainBuild.cpp:159`）由编辑器线程在 P1 开工时列全。

## 8. 阶段和验收

| 阶段 | 内容 | 验收 |
|---|---|---|
| P0（12-07 收窄） | `War3MapPlugins` 库：清单解析、`api` 检查、扫描插件目录（只列出，不加载第三方代码）、通用注册表模板、`core` 伪插件。三个注册表：自有成员、保存参与者、MCP 工具（重名拒绝，两个出口共用）。命令表和模块表加来源字段。设置命名空间 `plugins/<id>/`。只读插件管理页、`editor_plugins_list`、`--safe-mode` | CTest 全过；`tools/list`（两个出口）、命令面板和设置键集合，改造前后快照相同；测试机 8 组地图各做三种操作（不改另存、固定修改后另存、准备测试副本），逐成员 SHA 和整文件 SHA 都相同；对比前先用旧构建做两遍，确认结果确定 |
| P1 | WarVK 改走注册表，代码仍编进编辑器。§7 表里每一行都改成通过注册表登记 | 同一组地图（含 warvk.ini、点光、远景、材质的）保存逐字节相同；MCP 工具名和返回不变；界面无变化；`WarVKFeaturesShown()` 只剩"注册还是不注册"一处 |
| P2 | WarVK 插件包：`war3-render-vulkan.dll`、清单、Skill、函数库包、数据。原生界面留在编辑器里，按插件是否启用来激活。预览版带插件包，正式版不带；去掉 `AUDASTRA_WARVK_FEATURES`。补齐缺插件时的数据保全（含脚本段缓存，见 §11）和错误报告里的插件归属 | 没装插件时打开 WarVK 地图并保存：插件数据逐字节保留，唯一允许多出来的是脚本段缓存成员；装上后功能完整；预览版行为与今天相同；Vulkan 视口和游戏的光影对比照 W3 的标准再过一遍 |
| P3 | 公开 SDK：清单 schema、Lua API 文档、C 头文件，加三个示例插件（纯声明、Lua、原生 = WarVK）。WarVK 能改的部分改走公开接口。插件管理器可以启用、停用、看日志 | 按文档从零写的示例能装能用；接口版本检查生效；WarVK 剩下的私有接口列成清单 |
| P4 | 可自定义编译流程：步骤图、外部程序步骤、整套编译方案；HLua 改成内置编译方案；模板库和编译配置改为运行时注册 | 默认方案的产物和改造前逐字节相同；示例"外部 JASS 预处理"能挂进流程；诊断能点 |
| P5（以后） | 安装包格式（zip）、签名、插件索引 | 另立计划 |

Sonne 在 P2 之后开始。到那时，WarVK 已经是一个可以单独安装的完整插件。

## 9. 分工

- **编辑器线程**：
  - 实现全部 Audastra 代码；
  - **自己盘点哪些地方需要开接口。** 范围是 Audastra 的全部功能，不限于本文列的几项。每个候选写清四点：用户想改什么、今天写死在哪、接缝在哪、优先级。本文没覆盖的方面举几个：
    - 地形和放置工具；
    - 触发器编辑器和 GUI 动作库；
    - 对象数据和导入管理；
    - 模型和贴图格式的导入导出；
    - 小地图；
    - 测试平台（KK、YDWE 等）；
    - 地图格式和游戏版本；
    - 本地化；
    - AI 助手；
    - 更新通道；
  - P0 开工前对照代码给出接口修订稿，尤其是清单字段、注册表的 C++ 形状和命名；
  - 分支名不带 `claude/` 前缀；推送前等我回复。
- **我**：
  - 审接口和每阶段的验收；
  - 管 WarVK 一侧：渲染 ABI（War3RenderCore）、联动协议、游戏端模块；
  - 准备逐字节比较用的地图组，并在沙盒里验证 WarVK 地图的保存和画面；
  - 用 `gh api` 核对远端提交。

## 10. 待定

- 清单格式：倾向 JSON。schema 工具多，MCP 和 `provider.json` 也都是 JSON。
- 声明式界面：要看 QtUiKit 现有控件能否按数据生成。不能的话，P3 先只做设置表单。
- Lua 运行时：复用 HLua 的运行库还是独立建 Lua 状态。插件之间要隔离，倾向每个插件一个状态。
- War3RenderCore 的版本锁：插件包里的渲染 DLL 和编辑器锁的 War3RenderCore 版本要对得上。用 `apiVersion` 加能力位，而不是要求同一个提交。

## 11. 12-07 晚的决定（审过编辑器线程的盘点之后）

编辑器线程在 §9 列了五件要我定的事：

1. **缺插件时的脚本段：缓存，不拒绝保存。**
   - **缓存成员：** `audastra\<id>\script-sections.json`，WarVK 的就是 `audastra\warvk\script-sections.json`。
     - 只在插件有脚本段时写出。
     - 内容必须确定：键排序、LF 换行，不带时间戳，也不带编辑器版本。
   - **每段记录：** 锚点、语言、生成的文本、插件版本，以及每个输入的哈希。
     - 输入包括插件自己的成员，以及它声明依赖的编辑器数据。
     - 例如 WarVK 的云海依赖由 w3e 求出的地面范围（`MapScriptInputs::warvkGround`），所以要声明 `terrain.ground`。
   - **不在 war3map.j 里加标记注释。** 缓存才是依据。注释会被优化器去掉，还会让每张 WarVK 图的脚本字节都变一次。
   - **插件不在时，按输入的情况处理：**
     - 输入都没变：按锚点原样插回去，报一条提示。
     - 编辑器数据变了（如改了地形）：照样插回去，报警告，写明是哪个插件、哪项输入变了，例如"云海范围可能过时"。
     - 插件自己的成员被外部改过：拒绝保存。插件不在时，它的成员在编辑器里是只读的，正常操作改不到它们。
     - 没有缓存（P2 之前存的图），这次改动又需要重建脚本：拒绝保存，提示先装插件，或者装着插件存一次。这是唯一的拒绝情形。
   - **时间：** P2 开启。P2 的验收只允许 WarVK 图多出这一个成员。
2. **WarVK 原生界面：同意编辑器线程的替代做法。**
   - 留在编辑器里，只在插件包已安装并启用时激活；"同版本 Qt 插件"取消（见 §5）。
   - 17 处 `WarVKFeaturesShown()` 在 P1 收口成"登记还是不登记"这一处。
3. **P0 范围：同意收窄（见 §8）。** 附两条：
   - **两项修复各自单独提交。** "独立 MCP 不经过 WarVK 开关"的修复会改变正式版独立出口的 `tools/list`，`RegisterTool` 拒绝重名也可能改变行为。所以这两项要在 P0 快照对比通过之后单独提交，各有自己的前后快照，不混进"行为不变"的验收。
   - **重名先查后修。** 如果今天就有重复注册的工具名，先当作一个缺陷列出来，再改。
4. **MCP 工具名：`<id>_<name>`，同意。** 附两条：
   - **id 只用小写字母和数字：** `[a-z][a-z0-9]{1,31}`，不要连字符和下划线。
     - 有连字符，环境变量前缀 `<ID>_` 就不合法。
     - 有下划线，`foo_bar_x` 既像插件 `foo` 的，也像插件 `foo_bar` 的。
   - **保留现有前缀：** map、world、editor、object、trigger、project、script、hlua、lua、ui、test、game、mcp、plugin、core、audastra。凡是现有工具名和命令名用到的前缀，都不能拿来当插件 id。
   - WarVK 的旧名通过 `legacy` 保留。
5. **第 8 组地图：已放到测试机 `C:\Audastra\warvk-plugin-p0\maps`，附 README 和 SHA256SUMS。**
   - 三张图都用 Audastra-Pre 0.5.14（8a087bf2）的 `archive-member-add` 写入，`script-build` 都能通过：
     - `g8a_warvk_full`：Echo Isles 加 materials.ini（含 4 张 PNG），warvk.ini 里每个键都有。共 5 盏点光，id 不连续，其中两盏投影。保存时应有警告 `WARVK_SUN_COLOR_OVERRIDDEN`（12-07 晚更正：它只进问题列表和设置工具的回复，保存回执只转发两种警告，见 §12）。生成 39 条 warvk:v1。
     - `g8b_warvk_main_min`：`timing=main`，一个远景类型，一盏点光。生成 5 条。
     - `g8c_pl3_shadow_lights`：编辑器 11-30 存的 M2 图（145 MB），带 pointShadow，3 盏点光，没有材质表。生成 15 条。
   - 操作 (b) 在 g8a 和 g8b 上要顺带改一项 WarVK 设置，让脚本段和自有成员的写入路径都跑到。

对盘点的其他意见：

- **项目目录插件的外部步骤：** 盘点 §6.7 允许项目目录插件带"外部步骤的定义"。但执行外部步骤就是运行程序，所以只能引用已安装插件提供的程序（见 §4.1）。
- **其余接受：** `requires`、`legacy`（只限官方插件）、`activation` 推迟、两层库（`War3MapPlugins` 和 `War3MapQtPlugins`）、由 id 推导归属、Lua 以 `LuaTemplateSandbox` 为基础、光照提供者一次只有一个生效，都照编辑器线程的修订稿。

## 12. P0 验收（12-07 晚）

编辑器线程交回 P0，本地分支 `plugins-p0`，接在 8a087bf2 上：

| 提交 | 内容 |
|---|---|
| 7170baed | 插件宿主库、自有成员表、保存参与者 |
| 4edf303f | 只读插件页、`editor_plugins_list`、`--safe-mode` |
| f47650ca | 同名 MCP 工具登记改为拒绝（单独提交） |
| f17daedd | 独立进程只在显示 WarVK 功能时登记 `install_generated_warvk_module`（单独提交） |

**验收结果（编辑器线程报告，我复核）：**

- **测试：** 全量 542 项，各阶段都通过。
- **确定性：** 基线两遍，25 个输出逐字节相同。
- **地图对比：**
  - 基线和 P0 的 25 个整文件 SHA 相同。
  - 12372 个成员逐个比较，0 个不同。我用自己的脚本复核过成员清单，本地留存的 19 个文件也重新算过哈希。
  - g8 三张图 (a) 的输出等于原图。g8a 的 (b) 改到了 warvk.ini、war3map.j 和派生文件。
- **接口快照：**
  - GUI 的 `tools/list` 是 124 → 125 个，只多了 `editor_plugins_list`。
  - 独立进程 145 个，没有变化。
  - 设置键相同。
  - 命令面板没能导出，接受代码论证。
- **两个观察都是预期写错了：**
  - 保存回执只转发几何体超限和强签名两种警告。
  - WarVK 对象只在联动测试、`omittedObjects > 0` 时才省略，所以 MCP 测试副本和候选另存逐字节相同是对的。

**决定：** 同意 fast-forward 推送到 main。推送后我用 `gh api` 核对远端 SHA。

**留给 P1 的事：**

1. **反馈隔离补丁：** `SetProductToolHost` 不能再吞掉 `SetToolHandler` 的失败，换不上就以 2 退出，并补测试。放在 P1 第一个提交。
2. **保存参与者登记表：**
   - 登记时核对写入成员的归属，core 除外。
   - 同一个 (插件, id) 重复登记要拒绝。
   - 同一挂点的执行顺序要确定。
3. **保存回执的警告：** 参与者产生的警告（包括 AfterSave 降级来的）带上插件 id 进回执，不靠扩大代码白名单。单独提交。
4. **联动测试的省略路径：** 加一个 `omitWarVKObjects=true` 的脚本生成测试，搬迁前后逐字节相同。
5. **函数槽：** `prepareFinalDerived` 和 `beforePublish` 里与 WarVK 相关的部分改成参与者，留在 core 的列出原因。
6. **命令列表导出：** 先单独提交一个不走 MCP 的只读导出（例如 `--dump-commands`），用它取基线。
7. **补覆盖缺口：**
   - 第 6 组用新建图启用界面运行库来做。
   - HLua 和 LNI 有条件就补。
   - 雪月旧图接受缺口。
8. **WarVK 关闭构建：** P2 验收必须有。做法是在 claude 槽原地切 `AUDASTRA_WARVK_FEATURES=OFF`，只会重新生成一个文件；快照两个出口后再切回。

## 13. P1 验收（12-08）

**推送与分支：**

- P0 已推到远端 main，提交 f17daedd。我用 `gh api` 核对过，content-scan 通过。
- P1 在本地分支 `plugins-p1`，接在 f17daedd 上，共六个提交：

| 提交 | 内容 |
|---|---|
| b4eda6e7 | 只读的 `--dump-commands`，基线 59 条命令 |
| 163fe422 | `SetProductToolHost` 要么全换、要么一个都不换，失败时退出码 2 |
| 0acb6b58 | `SaveParticipantRegistry`：核对归属（core 豁免）、拒绝重复、顺序固定 |
| 98721d79 | 先在旧代码上钉住 WarVK 脚本的金哈希（普通和联动各一个） |
| 43931705 | WarVK 托管初始化挪进插件脚本段登记表（锚点 Globals、Functions、MainBegin、MainEnd），金哈希不变 |
| 9b16b7fe | 回执警告带插件名：subsystem 写成 `plugin:<id>/<原值>`，回执里多一个 `plugin` 字段 |

**我的复核：**

- 金哈希测试在 98721d79 之后没被改过一行。
- 地图对比：
  - p0 与 p1base 的 25 个共同输出逐字节相同。
  - 四个标签两两比较，12390 个成员里只有 g5 的 `audastra/editor/lua-folder.json` 不同。它记的是外部文件夹路径，每轮工作目录名不同。
- 回执：只有 g8a-b 多出一条 `WARVK_SUN_COLOR_OVERRIDDEN`，带 plugin=warvk。
- 快照：两个出口的 `tools/list`、命令清单、设置键，四个标签的整文件哈希都相同。

**WarVK 和两个函数槽：** WarVK 在 `prepareFinalDerived` 和 `beforePublish` 里本来就没有逻辑，留在 core 里的钩子都属于地图本体或核心链路。生产代码目前还没有插件参与者。

**决定：** 同意推送。预览版要不要更新，按编辑器线程那边用户定的流程走，不由我决定。

**P1b（已同意）：**

- 内容：
  - 界面贡献登记：设置页、世界面板、物编字段组。
  - 用"插件是否启用"的查询收掉 16 处 `WarVKFeaturesShown()`。
- 硬规定：在 P2 的脚本段缓存做出来之前，"WarVK 未启用"只能关掉界面、MCP 工具和命令。warvk.ini 这个自有成员、脚本段、保存参与者照常工作。测试要证明：未启用时 g8a 的 (a)、(b) 输出和启用时逐字节相同。
- 顺带修四件事：
  1. 回执的 32 条上限里，核心白名单的两种警告先放，插件警告另外限量。
  2. subsystem 前缀改变了问题列表和保存被拒回执里的来源，要查一遍按原字符串精确匹配的地方，并写进更新说明。
  3. `TerrainGround` 换成核心类型，在 P3 定 SDK 之前完成。
  4. 每轮验收用同一个工作目录名。
- 验收：
  - 启用状态下的快照和地图对比与 P1 相同。
  - 新增一份界面贡献清单的只读导出。
  - 用运行时开关关掉 warvk 后再取一份快照，作为 P2 编译关闭版的预期。

**覆盖缺口：**

- g6：P2 时在私有 YDWE 副本上补"保存成功"这条路。
- g4 HLua、LNI、g2：作为缺口记下。

## 14. P1b 验收与 P2 范围（12-08）

**P1 状态：** 已推到远端 main 9b16b7fe，content-scan 47867389535 通过。

**P1b 内容：** 本地分支 `plugins-p1b`，接在 9b16b7fe 上，共四个提交：

| 提交 | 内容 |
|---|---|
| bda4a505 | 核心的 `MapData::TerrainGround` |
| 8a9adcc6 | 回执警告分两组：编辑器白名单和插件各 32 条，超出的写进 `warnings_omitted` |
| 211544a0 | `PluginEntriesShown(id)` 收掉全部 16 处判断；界面贡献登记 `UiSlot`（6 种槽位，WarVK 登记 7 项）；设置 `plugins/disabled` 和 `--disable-plugin`；只读的 `--dump-ui-contributions` |
| 5ce2f8f2 | 只改一行注释 |

**我的复核：**

- 数据路径（ScriptBuild、Services、脚本段、自有成员）不看开关。
- 下面三组的 26 个输出逐字节相同：
  - P1 对 P1b；
  - P1b 两轮之间；
  - 停用 warvk 对"启用但跳过 WarVK 编辑"。
- 停用 warvk 后：GUI 工具少 12 个（`map_warvk_*`、`map_test_prepare_warvk_link`、8 个 `world_surface_material_*`），独立进程少 `install_generated_warvk_module`，命令和设置键不变，界面导出只有 shown 和 disabled 不同。

**决定：** 同意推送。

**P2 范围：**

1. **"停用"和"不存在"分开：**
   - 停用 = 构建里带着这个插件，用户关掉了。数据路径照跑，缓存照写。
   - 不存在 = 编译关闭，或没装插件包。这时才走脚本段缓存。
2. **缓存成员 `audastra\warvk\script-sections.json`：** 按锚点记下生成的文本和依赖输入的哈希。依赖输入是 warvk.ini，有云海时还有地形地面。
   - 插件存在时每次保存都写这个成员。验收只允许 WarVK 图多出它，其他逐字节相同。
   - 插件不存在、有缓存：原样插回，war3map.j 要和插件存在时完全相同。
   - 插件不存在、输入变了：只给警告，带 plugin=warvk。
   - 插件不存在、没有缓存、又要重建脚本：拒绝保存。用 P2 之前存的 g8a 测：a 步允许，b 步被拒。
3. **编译关闭版快照：** 在 claude 槽原地切 OFF，和 p1boff 比；地图跑三种情况。
4. **g6：** 在私有 YDWE 副本上补"保存成功"这条路。
5. **设置档：** 查独立进程和编辑器读的是不是同一个设置档里的 `plugins/disabled`。

**留到 P3：** 插件警告在插件之间分配名额。

## 15. P2 开工前的决定（12-08）

**P1b 状态：** 已推到远端 main 5ce2f8f2，content-scan 47904189017 通过。

P2 在分支 `plugins-p2` 上做。编辑器线程的方案我同意。

**插件状态改成三态** `PluginState`：不存在、停用、启用。
- `PluginEntriesShown` = 启用。界面、工具、命令看它。
- `PluginPresent` = 停用或启用。数据路径只看它。
- 自有成员表描述的是地图格式，不随插件在不在变。

**缓存成员** `audastra\<id>\script-sections.json`：
- 格式：UTF-8，LF 换行，键排序，不带时间戳，也不带编辑器版本。
- 内容：按锚点存原始字节，以及输入的哈希（warvk.ini；有云海时还有 terrain.ground）。

**插件不存在时：**
- warvk.ini 和缓存对不上、缓存坏了、Lua 地图带着缓存：拒绝保存。
- 只有地形地面变了：照样插回，给警告，带 plugin=warvk。
- 输入都一样：插回，只给 Info 级提示。
- 没有缓存：沿用原脚本时允许保存，要写新脚本时拒绝。

**三点决定：**
1. 内置插件的 `plugin_version` 固定写 `"builtin"`，外部插件写清单里的版本。
2. 验收按逐成员"只多一个"来判。另外要报告：(listfile) 正好多一行；(attributes) 条目正好 +1，其他条目不变。
3. 不一律拒绝没有指令的图，改写空记录：图里有这个插件影响脚本的成员时就写缓存，没有指令就写空段；这类成员都没有了才删缓存。这样只有从来没有缓存的图会被拒。

**补充要求：**
1. 缓存机制做成通用的：插件登记脚本段时，登记表自动替它登记缓存成员。
2. 插件不存在时，缓存要和其他脚本输入在同一个只读快照里读；插件存在时，脚本输入的指纹不能变。
3. 格式钉死：
   - 遇到不合法的 UTF-8，要么用 base64 存，要么不写缓存并给警告，选一种，加测试；
   - 地面的五个数用确定的格式转文本（`to_chars` 最短往返，或十六进制位）。
4. 编译关闭版的输出里，warvk.ini、WarVK\materials.ini 和缓存本身逐字节不变。
5. g6 的 AudastraUI 如果只能在界面上装，就按编辑器源码里的安装逻辑用脚本放进私有副本；共用目录只读。
6. 测试机磁盘：复制前报余量，验收后删 editor-off；切回 ON 后要确认构建真的回到了 ON。

**设置档：** `war3-map-mcp` 也接受 `--settings-profile`，统一走 `OpenEditorSettings(profile)`。单独提交。


## 16. P2 验收（12-08）

**分支 `plugins-p2`**，基于 5ce2f8f2，6 个提交：f4cc189e（独立 MCP 认 `--settings-profile`）、4ea26b13（脚本段缓存，"不存在"和"停用"分开）、6ca8ca8b、a1ff1911（钉缓存金哈希）、325bea9d、a972bb09（关闭版测试）。我已同意快进推到 main。

**我自己核对的**（证据在 `D:/tmp/claude-work/p0acc/p2*`，用自己的脚本）：
- p2s1 和 p2s2 的 26 个输出整文件相同；不带 WarVK 的 17 个和 p1bs1 相同。
- g8a、g8b、g8c 的 b、c 步只多 `audastra/warvk/script-sections.json` 一个成员，a 步和 P1b 相同。
- (listfile) 23 → 24 行，只多这一行，原顺序不变；两边都没有 (attributes)，所以 §15 里"条目 +1"那条不适用。
- 缓存字节就是键排序、缩进 1、LF、末尾换行的规范写法；`plugin_version` 为 builtin。
- 关闭版：17 个输出和开启版相同；没缓存的旧图 a 步允许，b、c 步以 `PLUGIN_SCRIPT_SECTION_UNAVAILABLE` 拒绝；接口快照和 p1boff 相同，只差界面入口里 warvk 的 built/disabled。
- 地形提醒：关闭版给 `PLUGIN_SCRIPT_CACHE_INPUT_CHANGED`，缓存不动，war3map.j 只差云海那一行，插回的是缓存里的旧值。

**和 §15 的出入（接受）：**
- 缓存成员总是随脚本输入一起捕获，所以插件在时，带缓存的图的捕获快照也包含它。但它登记为不影响脚本，重建判定（MapScriptRebuild 看 AffectsScript）不受影响。
- 不改直接另存是原样复制，不补缓存。没缓存的旧图只在要重建脚本时被拒。
- 遇到不合法的 UTF-8：不写缓存，给警告，删掉旧缓存（`PLUGIN_SCRIPT_CACHE_NOT_UTF8`）。

**报告要更正的两处**（不挡推送）：
- 第一轮 w 步，同一条压低命令，关闭版压下的深度正好是开启版的两倍，wpm 也只有关闭版改了。两边脚本相同。原因待查；如果是地形工具本身不确定，另开分支。
- 带缓存的几轮里，b 步的导入都失败了（输入图已有那个导入），所以关闭版缓存轮没覆盖导入。

**P2.1 加固**（单独提交，我审过再推）：
- 插件不在、目标是 Lua 时，缓存里只要有非空锚点就拒绝。Lua 生成不走锚点，现在会静默丢掉。
- 缓存段的 inputs 必须覆盖本编辑器登记的同 id 段的全部输入；缓存里出现没登记的段 id 也拒绝。现在 inputs 为空的缓存会跳过 warvk.ini 核对。

**留给 P3：**
- 外部插件不在时，登记表里没有它的段，要扫描 `audastra\<id>\script-sections.json` 才能发现；
- 各插件之间分配警告名额；
- 更新说明里写明诊断来源改成 `plugin:<id>/…`。

**P2.1（12-08）：** 单个提交 712a25a9，基于 a972bb09，我审过，同意推送。
- 解析时拒绝带锚点文本的 lua 段。
- 插件不在时，缓存里的段必须和本编辑器登记的段一一对上，每段的 inputs 要覆盖登记的全部输入，否则以 `PLUGIN_SCRIPT_CACHE_INVALID` 拒绝。
- 开启版、关闭版各跑一次 plugins-host 和 script-map-overlay，都通过。
- w 步那处差异已查清：两轮的笔刷力度不同（默认 32 对 64），不是程序问题。以后比较不同构建的地形时，必须用同样的参数。

**P3 再加一条：** 能在 Lua 下写段的外部插件，要定缓存怎么处理。现在 Lua 下插件有实例时不写缓存，也不删旧缓存。

## 17. P3 开工（12-08）

**用户的决定：** 先做插件开发包（P3），Sonne 排在 P3 之后。

**0.5.15 正式版**（编辑器线程按自己的流程发布）带上了 P0–P2.1，WarVK 仍是编译关闭。
- 行为变化：P2 之前的关闭版会照常生成 WarVK 段；现在当作插件不存在。所以 a972bb09 之前存的 WarVK 图，在正式版里要重建脚本时会被拒绝。
- 发布说明写了解决办法：先用最新预览版打开保存一次。

**P3 的内容：**
- §8 原定的 SDK、示例和插件管理器；
- P2 原定但没做的打包：WarVK 插件包、预览版带包而正式版不带、去掉 `AUDASTRA_WARVK_FEATURES`。

**建议的切法**（编辑器线程可以改）：
- P3a 装载地基：
  - 包格式；清单 schema v1；api 检查；
  - 权限确认；安全模式；崩溃归属；
  - 第三方插件不在时的通用保全，包括扫描缓存成员；
  - 插件之间分配警告名额；
  - WarVK 打包。
- P3b：纯数据贡献；Lua 运行时；第一批 Lua 贡献点；按 schema 生成设置界面。
- P3c：文档；三个示例；WarVK 改走公开接口，剩下的私有接口列成清单。

**安全底线：**
- 用户目录和项目目录里的东西，未经确认不执行；项目目录插件只能是纯声明。
- Lua 不开放 io、os、load。
- 第三方原生 DLL 等 P5 有了签名再说。

**验收：**
- 没装第三方插件时，和 P2.1 逐字节相同。
- 装了 WarVK 包的预览版对 P2.1 开启版、没装包的正式版对 P2.1 关闭版，各自逐字节相同。
- 第三方插件不在时，它的数据保全。
- api 对不上不加载；没声明的权限，运行时拒绝。
- 文档验收：由一个只读文档的 agent 从零写一个示例插件，要能装能用。

编辑器线程先交范围和设计稿，我回复之前不写代码。

## 18. P3 设计稿的决定（12-08）

**设计稿：** 编辑器线程的 `internal/docs/PLUGIN_P3_DESIGN_2026-12-08.md`，基于 main c2c2bea2。

**切成四段：**
- P3a 装载地基；
- P3p WarVK 插件包；
- P3b 数据贡献与 Lua；
- P3c 文档、示例，WarVK 改走公开接口。

**API v1 给第三方 11 类贡献点：** 自有成员、两级设置页、命令、MCP 工具（只有 query、edit 两档）、保存检查、脚本段（只写 JASS）、函数库包（复制安装）、`branches=`/`callback=`、字段显示名、Skill。
- 只给安装目录：渲染后端和 legacy。
- 推后：C5、D1 多根、D3、D5、界面摆放、事件、编译流程、外部进程，都放 P4。

**§13 的 15 条全部同意。** 对 §8 表的修改：
- "C 头文件"改为"渲染后端合同说明，加指向锁定版本的头文件"。通用的原生宿主函数表随 P5 的签名一起设计。
- 外部进程（G4、D8）放 P4。

**我加的要求：**
- A. 项目目录插件只能贡献 ownedMembers、mapSettings、settings、strings。
  - 不能带 uiLibraries：它写工具链目录，还会把 JASS 带进以后保存的图。
  - 不能带 skills：防止提示注入。
  - 用户目录插件的 Skill 要在确认框里列出。
- B. 不在的插件缓存里的代码要看得见：开图提示写明行数，可只读查看、可移除；`PLUGIN_SCRIPT_CACHE_USED` 也写行数。
- C. "移除插件数据"之后，下次保存必须重建脚本。用 g9a 验收。
- D. warvk 不在时，它的旧成员（warvk.ini、materials.ini）同样只读、能移除，移除后同样强制重建。
- E. MCP、CLI、命令行参数都不能写 `plugins/grants|enabled|project`；不能有启用第三方插件的命令行参数。
- F. 拒绝提示里点不点 WarVK 的名字，跟发布说明的口径一致。
- G. 渲染 DLL 用完整路径加 `LoadLibraryExW`（`LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | DEFAULT_DIRS`），正式版先核对安装清单再加载，依赖能否找到要实测。
- H. 算指纹设上限：4096 个文件、64 MiB。
- I. WarVK 的 Skill 内容由我在 P3p 开工前提供。

**g9 测试图：** 在 `D:/tmp/claude-work/plugin-p3-g9/maps`，带 README 和 SHA256SUMS。
- g9base（eadfb216…）由 echoisles-material 去掉 5 个材质导入得到。
- g9a：demoa 带缓存。
- g9b：demoa 加 demob；demob 的 terrain.ground 哈希故意写错。
- g9c：data.json 和缓存对不上。
- g9d：democ 两个成员，没有缓存。
- 检查：五张都能用 `script-build --compile` 生成；两个插件的段插回后 pjass 通过。
- 各图的 war3map.j 是原图脚本，所以能看出一次保存有没有真的重建。

## 19. P3a 验收（12-08）

**推送候选：** `p3a-squash-check` = 79afd1ba，10 个提交，基于 c2c2bea2（远端 main 当时也是 c2c2bea2，快进）。树 f43dadca 和测试用的 790cc2a8 相同。我批准推送，推完再用 gh api 核对。

**我自己核过的：**
- 无第三方插件：p3a-on1、on2、off 的输出地图和 p3base 对应各轮逐字节相同，只有 job.log 不同。回执逐字段比，只差 binding_token、路径、project_identity。命令清单只多 `plugins.remove-data`。
- g9：
  - a 步五张图 = 原图哈希。
  - g9a 移除 demoa 后保存，war3map.j 是 93252526…。它和我本机用 0.5.15 CLI 对 g9base 跑 `script-build --compile` 得到的 6_vjass.j 相同，所以 C 成立。
  - g9b 各锚点里 demoa 在 demob 前。
  - g9d 移除 democ 后的脚本等于原脚本。
- 代码：A（项目目录规则）、E（没有任何 MCP 工具写编辑器设置，只有规则注释和判定函数）、H、撤销单元测试的两条断言都对。
- g9d 的"移除后撤销"由单元测试 `UndoingPluginDataRemovalRestoresMembersAndSourceCopy` 覆盖，因为 MCP 没有撤销工具。

**接受的行为：** 移除没有缓存的插件后保存，脚本照旧沿用原脚本。没有缓存，就认不出脚本里哪些是插件写的。确认框和回执要如实说明这一点（has_script_cache）。

**下一阶段第一组提交要做的（不挡 P3a）：**
1. 目录指纹要拒绝目录联接。MSVC 把联接报成 file_type::junction，is_symlink() 为 false，我预计它会被静默跳过。在测试机上用 mklink /J 验证。
2. 加载时用确认时核对过的那份字节，或者加载时重算指纹再比。
3. 插件 settings 放在固定前缀下，写入处过 IsProtectedPluginSettingsKey。
4. Lua 图里插件的段没有缓存。要留标记：插件不在、又要重建时，按 PLUGIN_SCRIPT_SECTION_UNAVAILABLE 拒绝。
5. 确认框的默认按钮改为"取消"。
6. MapScriptBuild.cpp:510 的 INPUT_CHANGED 正文不再点名 WarVK。

第 1～4 条必须在任何第三方插件真正加载之前落地。

**推送结果（12-08）：**
- P3a 推到远端 main = 79afd1ba，从 c2c2bea2 快进。content-scan run 48051581011 失败：PluginHostTests.cpp 第 771、774 行的示例路径 `D:/Users/A/AppData/...` 被判为本机路径。不是真实路径。
- 修复 eb7268f9 只改这两行，换成 `D:/Synthetic/Profile/...`。推送前测试机上 plugins-host、plugins-crash 都通过。
- 我用 gh api 核对过：远端 main = eb7268f9，父提交 79afd1ba，作者只有 noreply 地址；content-scan run 48061425080 通过。P3a 结束，下一步 P3p，第一组提交先做上面 6 条，加上无缓存时如实说明的文字。

## 20. P3p 第一组验收（12-08）

分支 plugins-p3p，6 个提交，基于 main 3b2f62e6。回执在 `D:/tmp/claude-work/p3/report-p3p-g1.md`。我审了 3b2f62e6..cd8cfb91 的全部改动。

| 条 | 提交 | 结果 |
|---|---|---|
| 0 移除没有缓存的插件 | 074cd8d5 | 确认框按有没有缓存分两种说法，MCP 回执加了 has_script_cache |
| 1 目录联接 | 53c851a7 | 只认普通文件和目录；符号链接和带重解析点属性的条目报 PLUGIN_FOLDER_LINK；测试机上用真的 mklink /J 夹具验证过 |
| 2 确认和加载之间的时间差 | cd8cfb91 | 新增 ReadPluginFolderSnapshot，指纹按读进内存的那份字节算，加载只用这份 |
| 3 设置写入点 | cd8cfb91 | 新增 PluginSettingsKey，返回 Result，键放在 plugins/settings/<id>/ 下；删掉了 P0 留下的不校验旧版 |
| 4 Lua 图里的段 | fc6badc0 | 改了做法，我同意：不留标记，Lua 目标下插件有段内容就按 PLUGIN_SCRIPT_SECTION_LUA 拒绝保存 |
| 5 确认框默认按钮 | 1fe932a6 | 与 1094a1e9 相同（range-diff 结果为 =） |
| 6 不点名 WarVK | b95c478d | 与 e21e0932 相同 |

**第 4 条不需要标记的理由：** WARVK_LUA_UNSUPPORTED 在 f3592035（11-27，WarVK 托管初始化的第一个提交）里就有了；P3 之前也没有第三方段。所以从来没有哪个版本能把段内容存进 Lua 图。外部工具伪造地图时，标记一样能伪造或删掉。

**推送前的测试：**
- 全量 ctest ON 546/546 通过，只排除了 SSH 下跑不了的 11 项，和以前一样。
- OFF 构建 6 项通过：script-build、script-map-overlay、plugins-host、plugins-crash、qt-plugins-page、qt-live-editor-tools。

**推送结果：** 我用 gh api 核对过：远端 main = cd8cfb91，从 3b2f62e6 快进，6 个提交的作者和提交者都只有 noreply 地址；content-scan run 48082585195 通过。

**留给 P3b（第三方插件真正加载之前必须做完）：**
- a) 加载时从快照里的 plugin.json 重新解析清单，拿 id 和权限去和授权比。原因：扫描时清单（PluginCatalog.cpp:60）和指纹（:89）是两次分开读的。
- b) 用户目录和项目目录的插件，所有文件只从 snapshot.files 取；require、dofile 不读磁盘，并加一条测试。
- c) 加载完释放快照字节（每个插件最多 64 MiB）。
- d) 给建议句传"插件目录扫描里有没有这个 id"，不再传 registered；MEMBER_CHANGED 处同样改；加一条"装了没启用"的断言。
- e) 小问题：没有缓存时，script_rebuild_on_save 改成等于 has_script_cache，或者加一句 note。

**下一步：** P3p 正文（WarVK 插件包，设计稿 §9/§12.2）。编辑器开工前先发改动范围和验收方式，我审过它才动手。

## 21. P3p 正文开工（12-08）

编辑器的计划在 `D:/tmp/claude-work/p3/p3p-plan.md`，分支 plugins-p3p2，基于 main cd8cfb91。我同意开工。

**它请我确认的三点，我都同意：**
- a) 只要有安装清单就核对，预览版也核对。
- b) 测试进程默认 warvk 不在，带 warvk 的情况用显式夹具测。
- c) Skill 只在带包时出现。

**我加的条件：**
- a 的补充：
  - 包目录用 ScanPluginFolder 遍历，遇到链接判 Invalid。
  - 提示文字只说"安装不完整或被改过"。这道核对不是安全边界。
- b 的补充：
  - 拿 p3base-on 的逐函数 PASS/SKIP 列表和新构建比，PASS 不能变成 SKIP。
  - 设置登记结果的入口只给测试用，必须在建工具宿主之前设好。
- c 的补充：SKILL.md 的 sha256 必须是 4d1631be…。我查过，文件里没有本机路径和邮箱。
- 崩溃归属：P3a 的模块路径归属以 InstalledPluginsDirectory 为根（EditorPluginReliability.cpp:149）。DLL 搬进 plugins/warvk/bin/ 以后，Vulkan 视口一崩溃就会停用整个 WarVK。我的建议：后端 DLL 崩溃只让视口退回 D3D11，并给提示。不管最后怎么定，都要写进设计稿，并在 plugins-crash 里测。
- 依赖：dumpbin 只能看到静态导入，所以要在 Vulkan 视口打开后列出实际加载的模块。加载后用 GetModuleFileNameW 核对路径。
- 启动时注册包（含算哈希）的耗时，在编辑器、MCP、CLI 里各量一次。超过 100 ms 先商量。
- 预览版的包坏了，启动时要给用户看得见的提示。正式版里拷进来的 warvk 不弹提示，只在插件页写原因。
- 回执里列出 legacy 清单：13 个工具、2 个成员、旧设置键。
- 第 8 项我在本机做：编辑器先交来一个 editor-pkg 便携目录，我用它看 Vulkan 视口，再到沙盒游戏里看光影。

## 22. 作者定的插件平台架构，和 WarVK 的位置（12-09）

12-09 凌晨，作者在编辑器线程里定下了以下几点（由编辑器线程转告）：
- 插件可以改编辑器本身，包括把界面整个重做。"对内靠依赖注入开放骨架的替换权，对外靠语义化的贡献点守住插槽契约。"
- 界面用 Blender 的做法：插件用脚本描述，编辑器用原生控件画。
- 开放危险的底层接口，所有底层模块都可以 hook。用危险接口的插件作者自己负责和别的插件兼容。
- Lua 是默认语言，Python 以后作为危险层的可选运行库，接口与语言无关。
- WarVK 要做"用了危险层、兼容性又做得好"的示范。

编辑器提的三层方案作者同意了：
- 标准层：语义插槽加标准库。
- 替换层：依赖注入，一个服务只有一个提供者，要过契约测试。
- 危险层：结构化 hook，在清单里声明，绑定测过的编辑器版本。

有四样东西不许 hook：
- 插件的加载、确认和安全模式；
- 自动备份；
- 崩溃和错误的归属；
- 更新和签名校验。

地图自带的插件永远不能用危险层。

这会改动 P3b 之后的排期，P3p 照常进行。

**我交的东西：** `D:/tmp/claude-work/p3/warvk-three-layers.md`，WarVK 在三层里各自要用到什么。
- 标准层 15 项。新的插槽需求有：通用的测试局上下文、游戏端能力档、叠加层、工具会话、E6、H1–H3。
- 替换层 3 项：`world.renderBackend`、`world.environment`（输出就是视口现有的四个 V2 结构，外加最小近裁剪面）、`world.sky`。光照提供者和后端互相独立。
- 危险层只 hook 3 处，都只在调用前或调用后挂，不包住整个调用：物编检查器、模型上限检查、每帧提交之后（只读）。每处都附一份插槽申请，等标准层有了对应插槽就撤掉。测试里带一个"捣乱插件"。
- WarVK 自己只开放数据级的插槽：材质包、光源预设、天空和调色预设。原因是 f8 前端和地图记录格式是冻结的。

**审新设计稿时我要看的：**
- 危险层插件有单独的确认框；
- 安全模式先停用危险层插件；
- "地图自带插件不用危险层"和"确认前不执行代码"写成不变量；
- 不装插件、只装 WarVK 这两种情况，保存结果逐字节相同；
- 每一版发布挂点清单。

## 23. 平台设计稿初稿的审查（12-09）

**设计稿：** `internal/docs/PLUGIN_PLATFORM_DESIGN_2026-12-09.md`（编辑器线程）。分期为：S1 服务表和插槽登记 → S2 受限 Lua 和标准层 → S3 替换层和危险层 → S4 SDK → S5 Python 和签名。

**审查意见：** `D:/tmp/claude-work/p3/review-platform-design.md`。结构同意。下面几条 [必须] 写进稿子以后，我再复审改动的部分，过了才开始 S1。

**[必须]：**
- 不可 hook 的范围加三样：
  - 让作者看得见的界面，由内核自己画；
  - 流程类服务的结果核对，以及原子替换落盘；
  - 安全模式的判定和受保护设置键的写入。
- 插件管理类工具不进标准库。
- 原生 DLL：插件目录里所有 PE 文件用"拒绝写入"的句柄打开，句柄一直拿到进程退出。
- 编辑器、CLI、MCP 三处保存的结果要一致。我倾向让流程类插件在三处都生效；来不及做时，CLI 和 MCP 遇到这类图就拒绝保存。
- 保存回执里写明这次保存被哪些插件替换或 hook 过。
- WarVK 脚本段搬进插件包以后，缓存仍写 builtin（或者列为有意的变化）。

**WarVK 部分：**
- 只用两个 hook，都不包住整个调用：`mapTest.prepare` 调用前；`world.viewport.frame` 调用后，只读。
- 另有两项替换：`world.lighting`，输出复用 V2 的四个结构，外加 minNearClip，崩溃时只退回；`world.sky`，同一时间只有一个提供者。
- WarVK 自己对外开放的插槽只给数据：材质包、光源预设、天空预设。

**复审（12-09）：** 我用 diff 对过，[必须] 的各条都已并入，复审通过，S1 可以开工。结论写在 `D:/tmp/claude-work/p3/reply-platform-rereview.md`，消息上次丢过一次，所以另存一份文件。
- WarVK 用两处 hook，都只挂调用的一侧，不包住调用：`mapTest.prepare` 调用前挂；`world.viewport.frame` 调用后挂，只读。`mapTest.environment` 和 `mapTest.channels` 放 S4，作为第一处 hook 的插槽申请。
- 名字统一成 `world.lighting`，结构名 `AudastraLighting*V1`。
- 清单里用 `extensionPoints` 这个键。
- S3 之前要定下来：安全模式第一级下 WarVK 的脚本段用什么实现。我倾向受限 Lua，数字要逐字节相同。如果用原生，第一级下它的成员一律只读。
- §8.5 新加的第 5～7 条等作者过目。

## 24. P3p 正文验收（12-09）

**分支 `plugins-p3p2`**，基于 main ce2c0217，5 个提交，头是 7fbaa984。前四个就是 c1cf68b3、5063ba95、4c2ca210、afcab757 变基过来的，range-diff 都是 `=`。第五个 7fbaa984 是新加的：设置里选的是 Vulkan、这次却没有这个后端时，状态行写明已用 D3D11。我同意快进推到 main。编辑器线程的回执在 `D:/tmp/claude-work/p3/report-p3p.md`，我的答复在 `reply-p3p.md`。

**我自己核对的：**
- 26 个带包输出对 p3base-on1、20 个不带包输出对 p3base-off：用 SHA256SUMS 比过，全相同。
- 便携目录：
  - 来源是 7fbaa984，干净构建；
  - 464 个文件逐个 SHA 都对，没有多出的文件；
  - Vulkan 后端 DLL 和 0.5.15 预览版那份逐字节相同。
- Vulkan 视口（§12.2 第 7 条前半）：用 g8a-b 拍四张，和本机 0.5.15 预览版对比。
  - 三张逐像素相同。
  - 第四张（光照预览 7 时）只在会动的路灯发光上有差别；预览版自己跑两次也有这种差别。
- 游戏里（§12.2 第 7 条后半）：沙箱跑 g8a-b 和 g8a-a。
  - g8a-b 是图里写的低角度暖色太阳、长影子，日月运行确实关了。
  - g8a-a 是默认的高太阳。
  - 两局都正常结束，实例已删。

**推送前要它确认的：**
- 0.5.15 预览版里有 22 个发版文档，这次的便携目录里没有。新预览版换上去之前，比新旧两份 manifest，允许的差别只有三类：
  - `plugins/warvk/**` 三个文件；
  - `bin/war3-render-vulkan.dll` 搬走；
  - 程序文件的哈希变了。
- 换之前把旧预览版留一份。

**留给 S1：** 视口截图在两次运行之间会有几十个像素的抖动。比较改前改后时，要么把动画时钟定住，要么每边各拍两次，只比两边都稳定的像素。

**已推送（12-09）：** main = 7fbaa984，从 ce2c0217 快进，5 个提交，作者都是 noreply。content-scan run 48159270342 成功。这些我都用 gh api 核对过。
- 编辑器线程确认，新的预览构建脚本照旧写发版文档。
- 本机发布脚本会先比新旧 manifest，只放行三类差别：`plugins/warvk/**` 三个文件、`bin/war3-render-vulkan.dll` 搬走、程序文件哈希变化。
- 旧预览版 ce2c0217 改名成 `.prev` 留着；被覆盖的是更早的 cd8cfb91 那份。
- 还在等预览版回执：manifest 比较结果和新预览版的 source_commit。

**预览版（12-09 06:00）：** D:\Apps\Audastra-Pre 换成了 7fbaa984。我在本机核对过：
- 486 个文件逐个 SHA 都对；
- 和 `.prev`（ce2c0217）比，差别只在放行的三类里：新增 plugins/warvk 下三个文件、Vulkan DLL 搬走（哈希相同）、8 个程序文件变了；
- 发版文档 27 个，一个不缺。

P3p 到此结束。P3 还剩 P3b 的 a–e 五条，没排进来。

## 25. 作者的答复和预览版反馈（12-09）

**作者的答复（编辑器线程转述，原话"同意那三项，WarVK 这样做没问题。"）：**
- 设计稿 §8.5 第 5–7 条同意。这三条是：让作者看得见的界面由内核自己画；流程类服务的结果核对和原子落盘；安全模式的判定和受保护设置键。
- WarVK 现在用的底层钩子是临时脚手架，以后换成正式接口，作为危险层的范例：同意。

**作者在预览版 7fbaa984 上的反馈，和我的答复**（全文在 `D:/tmp/claude-work/p3/reply-renderer-restart.md`）：
- **"WarVK 效果不存在"。** 原因是工具栏的 WarVK 光照默认关着。地图带 WarVK 设置、后端是 Vulkan 时，是默认打开还是只提示一句，交给作者定。WARVK_SETTINGS_INVALID 是旧提示没收起来，编辑器线程会修。
- **紫黑格子不是缺贴图。** 是编辑器的辅助模型 `CreateCheckerBlockerAsset`，路径阻断器和坏模型占位共用这一张贴图；作者截图里"路径阻断器"开着；D3D11 也会画。我在本机用冰冠之陨 1.0.232 EBONY_ 对比，默认镜头下 Vulkan 和 D3D11 平均只差 0.12/255。要改的是让这两种辅助模型看起来不一样。
- **改了渲染后端要能生效。** 编辑器线程要做两样：重启世界渲染器（`RestartRenderer`），和右下角的通知浮窗（服务 `shell.notifications`，不可替换、不开放挂钩）。我的条件：
  - 成功建过渲染器的后端 DLL，进程退出前不卸；
  - vulkan-1.dll 加载后钉住；
  - 重启时换一个新的原生窗口；
  - 本进程里 Vulkan 崩过、出过 device lost、或者初始化失败过，就只提示重启编辑器；
  - 用户主动重启不算崩溃。
- **探针：** D3D11→Vulkan→D3D11→Vulkan→D3D11 来回切，记下线程数、句柄数、内存、模块列表，另外 Vulkan 下浮出、再停靠世界面板三次。测试机跑完以后还要在本机跑一次：本机是 RTX 4060 Ti，注册了 OBS、ReShade、Steam 覆盖层、Fossilize、EOS 五套隐式层。只要有一轮失败，就退回只提示重启。
- **通知的规则：**
  - 合并用的键里带来源，插件的卡片不能压掉内核的卡片；
  - 这次只给内核和编辑器自己用；
  - 要动手的卡片淡出以后能找回来；
  - 不进 S1 的比对。

**P3b 的 a–e** 排在 S1 回执之后，开工前编辑器线程先说范围和顺序。

## 26. S1 验收（12-09）

**分支 `plugins-s1`**，头是 abc64b55，基于 7fbaa984，12 个提交（137 个文件，+6613/−449）。编辑器线程的回执在 `D:/tmp/claude-work/p3/report-s1.md`，我的答复在 `reply-s1.md`。

**我自己核对的：**
- 拿 `s1/base` 和 `s1/head` 比：外壳导出（没开图、开着 g7-new 各两次）、命令表、界面入口，抹掉临时目录名以后逐字节相同。
- 导出里记了图标哈希、提示文字、快捷键和它生效的范围、是否可勾。可勾选项真的点了一下，改前改后一样。
- 25 个插槽全部不开放。
- 每帧耗时：交替各跑 5 轮，在基线范围加减 2% 以内。启动耗时也过。

**推送条件：** 世界页和界面页的选中上报要在测试机交互桌面上实际跑一次，确认每次操作只发一次、count 和 ids 对、不崩不卡。看过结果才推。

**S2 开放插槽之前要改的：**
- `selection.changed` 加 `document_revision`。
- 写明标识哪些部分稳定：世界页认对象靠“文件种类 + 创建编号”，序号只是提示；触发器的标识只在这个修订下有效。
- `map.saved` 和 `test.finished` 改成 `outcome`。
- 方法清单还空着的服务，契约版本先标 0.x。
- `shell.events` 的 hook 到 S3 只许看。

**同意的偏差：**
- 方法清单留空；
- 今天没有显示位置的插槽先不定义；
- 世界页的两个插槽沿用旧名；
- 没迁的页头列进 S2 计划。

**教训：** Pillow 的 `getbbox()` 对 RGBA 图默认只看透明通道，颜色不同也报“相同”。截图比对要四个通道一起比，并且每边各拍两次，只比两边自己都稳定的像素。

## 27. 作者 12-09 的两个决定，和辅助模型改成 WE 的做法

**作者定的（编辑器线程转述）：**
- 带 WarVK 包、后端是 Vulkan 时，WarVK 光照默认打开（world-look-1209 的 87221b1f）。测量和探针照旧显式关掉光照，所以旧的测量结果仍可比。
- 阻断器按 WE 的做法分颜色。作者还说，我们阻断器的贴图比 WE 的糊。

**WE 的原版做法**（编辑器线程读本机 MPQ 查到的）：
- ClickHelper 用 InvalidObject 模型，坏模型用 Invalidmodel 模型。两个都是 128 单位的立方体、4×4 的黑白棋盘贴图（BTNtempW），只是 GEOA 颜色不同：ClickHelper 是品红，坏模型是绿。
- ClickHelper 缩放 0.4，ARGB 是 96,255,255,255。
- 阻断器的格子颜色来自它的 pathTex：品红 = 挡地面，青 = 挡空中，白 = 都挡。

**我的答复**（全文在 `D:/tmp/claude-work/p3/reply-helpers-we.md`）：
- **辅助模型现在就会投 WarVK 阴影。** Vulkan 里过滤方式小于 3 的层都投；混合层 alpha 不低于 4/255 就投。要加一个标记，带标记的不投太阳和点光阴影、不受光照。
- **坏模型占位改成 128 立方体：** 可以。要乘对象自己的缩放；点选时要能轮换到立方体里面的单位。
- **阻断器：** 每个 32 单位的格子一块方片，贴着这格的地形最高点，再抬 2 单位。不写深度。纯黑的格子不出几何。
- **烘焙：** 一个 geoset 出一个网格、只取一层，满足严格点选的条件。两个后端对这张贴图用同一种格式。

**12-09 补：不投影标志放进 RenderCore 接口。** 编辑器线程原来提的两个数字在锁定的核心（0.1.29 / e1436f25）里都已被占用：层标志 8 是 `WAR3_RENDER_MODEL_CULL_BACK`，能力 2 是 `WAR3_RENDER_MODEL_LAYER_CAP_SKY`。定下来的做法：
- 改用层标志 16（`WAR3_RENDER_MODEL_NO_SHADOW_CAST`）和能力 4（`WAR3_RENDER_MODEL_LAYER_CAP_NO_SHADOW_CAST`），核心升到 0.1.30；
- 编辑器线程写，我审；先推 RenderCore，后推 Audastra；
- D3D11 也报这个能力并接受这一位，这样两个后端收到的场景完全相同；
- 阻断器的板子放进 GROUND_DECAL_PREVIEW 层：本来就不投影、不写深度、不进点选。

**12-09 审查：不投影标志。** 核心 3d8345d（分支 render/no-shadow-cast-20261209）和 Audastra 90be34a7 都通过。
- 核心里所有校验层标志的地方都用掩码常量，没有写死 15 的。
- 编辑器的四条提交路径都按能力位处理：没报能力就去掉这一位，并发 MODEL_NO_SHADOW_CAST_UNSUPPORTED 警告。
- 要改一处测试：Vulkan 太阳和点光检查里的测试层只带 16，并断言这一层自己受的光照不变。
- 推送：核心等测试机的硬件检查过了才推，只推这个分支，main 不动；Audastra 照 S1 → notify → world-look 的顺序。
- 同一轮还审了 8868d247（同后端重启探针，按类型数句柄）和 7aaac802（补一个 include）。
