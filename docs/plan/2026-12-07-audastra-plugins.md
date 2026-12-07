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

| 方面 | 现有 | 插件化的接缝 | 工作量 |
|---|---|---|---|
| 渲染后端 | 带版本的 C 函数表：`structSize`，只在末尾追加的可选槽，能力位，加载失败退回 D3D11（`WorldViewport.cpp:36`, `:232-253`）。ABI 头文件在外部仓库 War3RenderCore（锁定 0.1.29 / `e1436f25`） | 把两值枚举 `RenderBackend`（`WorldRenderAdapter.h:31-40`）换成"清单 + 后端 DLL 列表" | 小到中 |
| 界面 | `ModuleRegistry`（模块切换器，静态列表在 `QtApp/EditorParts.cpp:47-66`）；`Services::CommandRegistry`（运行时可增删，接命令面板）；`AgentSettingsDialog::AddApplicationPage`；地图设置用内部 `addForm()` | 插件贡献模块、命令、设置页和地图设置页。菜单、工具栏、页头还是手写的，要补贡献接口 | 中 |
| 设置 | 编辑器设置是 QSettings 注册表 `HKCU\Software\CallDisaster\Audastra[-<profile>]`，键平铺无命名空间；地图级是编辑器自有的存档成员 `EditorProject::OwnedMemberSpec`（`EditorProject.h:413`） | 每个插件一个键前缀；把 `OwnedMemberSpec` 推广成插件声明的成员 | 小 |
| 保存 | `MapSaveService::Run` 分 14 个阶段；补文件靠 `task.replacements`/`removals`；已有两个可串联的钩子 `prepareFinalDerived`（脚本之后、发布之前）和 `beforePublish`（最后否决），调用方已经按 `previous = std::move(...)` 串起来（`MapSaveRun.cpp:66`, `:389`; `HLua/Build.cpp:261`） | "保存参与者"注册表：补文件、串钩子、交诊断 | 中 |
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
3. **项目目录 `<地图项目>\.audastra\plugins\`**：团队共享。每个文件夹单独确认是否信任。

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
| 项目级 | `<项目>\.audastra\settings\<id>.json` | 项目设置 | 不进 |
| 地图级 | 插件声明的存档成员（推广后的 `OwnedMemberSpec`），WarVK 就是 `audastra\warvk.ini` | 地图设置 → <名字> | 进撤销栈 |

- schema 支持的类型：bool、带范围的整数和实数、枚举、颜色、方向、字符串、文件，以及对象列表（如点光）。
- 字段可以标成"实时"：一改就通知视口和联动。
- 每份 schema 自动得到一对 MCP 工具 `plugin_settings_get` / `plugin_settings_set`，参数里带插件 id。WarVK 现有的 `map_warvk_get/set` 留作别名，名字和返回格式都不变。
- schema 带 `version`，迁移函数由插件提供。读到旧格式先迁移再显示。
- 今天的设置对话框在提交时按名字认页面，把值抄进固定结构 `ApplicationServicePreferences`。插件页要走一条通用的提交路径。

### 4.4 保存

**保存参与者**挂在 `MapSaveService` 已有的阶段上：

| 插件阶段 | 对应今天的阶段 | 能做什么 |
|---|---|---|
| validate | `script-build` 之前（和 Preflight 一起） | 返回诊断：代码、级别、位置、说明。`error` 级挡住保存，可点到出错处。WarVK 现有的 `WARVK_*` 错误码搬到这里 |
| scriptSections | `script-build` 内部 | 为声明过的脚本段提供内容（见下） |
| contribute | `final-derived`（串在 `prepareFinalDerived` 上） | 往 `task.replacements` 写自己声明过的成员；别人的成员不能碰 |
| transform（要 `archive-transform` 权限） | `before-publish` 之前 | 拿到即将写出的整张文件表，可以改写，用于压缩、加密、混淆、签名。按 before/after 排序，冲突时让用户选 |
| veto | `beforePublish` | 最后否决，例如外部校验器不通过 |
| after | `archive-readback` 之后 | 通知：复制到测试目录、生成报告 |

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
| 同版本 Qt 插件 | 复杂的原生界面 | 无；只在编辑器构建号完全相同时加载 | 只限和编辑器同一次构建出来的官方插件 |

原生 C 接口沿用渲染插件的做法：

- 编辑器交给插件一张带 `structSize` 和版本号的宿主函数表，插件交回自己的函数表。
- 跨边界只有 C 类型、句柄和 UTF-8 字符串，不传 Qt 或 STL 对象。
- 新增函数只往末尾加，可选槽用前先查 `offsetof + sizeof` 和是否为空。

"同版本 Qt 插件"是给 WarVK 过渡用的：

- WarVK 的点光表、材质面板这些原生界面，在 P2 时可以原样搬进插件 DLL，不必先重写成声明式。
- 代价是这个 DLL 只能配同一次构建的编辑器。
- P3 时，WarVK 能改成公开接口的部分都改掉，剩下的就是公开接口还缺的东西，列成清单逐项补。

## 6. 版本、兼容和安全

- **接口版本**：语义化版本。小版本只加不删，大版本可以并存一段时间。插件的 `api` 范围对不上就不加载，插件管理器里写明原因。
- **数据版本**：插件的成员和设置都带 schema 版本。读到比插件更新的数据时只读、不改、不删。
- **缺插件时**：地图里属于未安装插件的成员、脚本段、对象字段和设置节都原样保留。打开地图时提示一次，例如"此地图用到了插件 WarVK（未安装），它的数据会原样保留"。
  - 脚本段的处理：保存时不重新生成，也不删除，沿用地图里已有的那段。今天的 `MapSaveScriptPreservation` 已经有类似的保留逻辑，可以接着用。
- **安全模式**：命令行 `--safe-mode`，或者上次启动时有插件崩溃，就只加载内置插件。
- **崩溃归属**：进程内插件的每次调用都记下插件 id 和贡献点，崩溃报告能写明是谁、在哪。连续出问题的插件自动停用，下次启动时询问。
- **权限**：
  - 文件访问默认只能碰地图、项目目录和插件自己的目录；
  - 网络、启动进程、原生代码、改写整个存档（`archive-transform`）都要在清单里声明，首次启用时由用户确认。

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
| P0 | 加载器和注册表：扫描插件目录、解析清单、版本检查、插件管理器（只读列表）。注册表包括存档成员、保存参与者、脚本段、MCP 工具、命令、模块、设置页、渲染后端、测试运行。编辑器内置的部分先登记进去 | 行为不变；现有测试全过；一组地图保存逐字节相同 |
| P1 | WarVK 改走注册表，代码仍编进编辑器。§7 表里每一行都改成通过注册表登记 | 同一组地图（含 warvk.ini、点光、远景、材质的）保存逐字节相同；MCP 工具名和返回不变；界面无变化；`WarVKFeaturesShown()` 只剩"注册还是不注册"一处 |
| P2 | WarVK 搬出编辑器二进制，成为插件包：`war3-render-vulkan.dll`，加一个同版本插件 DLL。预览版带，正式版不带；去掉 `AUDASTRA_WARVK_FEATURES`；补齐缺插件时的数据保全 | 没装插件时打开 WarVK 地图并保存，插件数据逐字节保留；装上后功能完整；预览版行为与今天相同 |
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
