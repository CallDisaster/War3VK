# v1.31.00 发布事务回执

## 远程结果

2026-12-18T03:06:21Z（台北 11:06）正式公开：Release ID 487333889，draft=false、prerelease=false、
latest=v1.31.00。[下载页](https://github.com/CallDisaster/War3VK/releases/tag/v1.31.00)。用户原话：
“请你直接发布更新好了，那个黑屏问题我们后面再解决。你发布之后通知Audastra也可以发布，可以带上WarVK。”

- 标签 `v1.31.00` 是附注标签，标签对象为 3d5b976717a6019d7c7bba97f36caa528ad5d0f4，指向
  249b7a81364721c79df8ebab05521c4382a15503。
- main 从 aebc14b 快进到 249b7a8，与标签一起用 `--atomic` 推送，没有 force。本地工作分支是
  `warvk-1.31-release`（工作树 `D:/Work/warvk-1.31-release`），推送用显式 refspec `249b7a8…:refs/heads/main`。
- 旧标签未改动：v1.30.00 标签对象仍为 6b2ec4a，v1.22.03 仍为 1be15ea。
- 推送范围共 68 个提交、468 个文件（+50,241/−230）。提交身份统一为 qilin；不含凭据；StormBreaker gitlink
  没有提交。二进制文件只有 `src/war3_lighting_core/shaders/spirv/` 下 7 个 SPIR-V 着色器（光照核心与
  Audastra 共用的编译产物，4e820b4 起入库）。

| 附件 | 字节 | SHA-256 |
| --- | ---: | --- |
| d3d9.dll | 22,589,098 | `646FAE221A9FEC14D4D6A2FC5CB013C813EA102CFD3D28535583C049FDEAEC3D` |
| WarVK-1.31.00-win32.zip | 12,327,577 | `CDA4FE2A28E417C8F3F264E30D6CD5C4C9836CD9E053572882C5107B3E54C94D` |
| WarVK-1.31.00-author-kit.zip | 109,416 | `2A80575ED45A7BC380247701C0DA75F9B9518F4D3815917648C06A6A31BF7031` |
| SHA256SUMS.txt | 260 | `CC949B44570C8CC0E2E7FE68021DE2E4CF1A3264B897215840A7FC46F36A21D9` |

先推送 main 和标签，再以已存在的标签（`--verify-tag`）建草稿。草稿阶段核对了两项：远端四个附件的 digest
与本地一致，正文与 `docs/RELEASE_NOTES_1.31.00.md` 逐字相同（只把 CRLF 换成 LF）。然后公开并设为 latest；
公开后读取 latest 复核附件 digest，远端标签 ref 指向 3d5b976，main 指向 249b7a8。

## 本地核验

- 构建根 `D:/WarVK-Builds/v1.31.00-release-20261217`。冻结清单链：`source-manifest.json`（64a6af6 首次冻结，
  4932 个文件）→ `source-final.json`（far doodads 测试，3425ac1）→ `source-final-r2.json`（nextgen 静态测试
  按 UTF-8 读文件，7106172）→ `source-final-r3.json`（CHANGELOG、两份 README、两份发布文档，249b7a8；4933 个
  文件）。运行时源码与构建输入始终未变，打包器逐一核对了 `src/d3d9`、`src/dxvk`、`src/util`、
  `subprojects/war3fx`、`tools/render_host` 与仓库一致。
- 打包命令：`package_v122_release.py --manifest source-final-r3.json`，前端为 12-17 09:30 由发布分支构建的
  `5D7D832C…B573`（打包器固定值；冻结源码里再构建只差 PE 时间戳），宿主回执为冻结源码里的
  `AutoTest/artifacts/host-build-131/receipt.json`（未剥离 `9913CA2E…D4E1`）。输出 `package-r2/`，
  `release-audit.json` 为 ok=true，sourceCommit 249b7a8，meson 128、静态 303。
- **RC1 与正式包。** RC1（`package/`，sourceCommit 7106172，玩家包 `691ACC7A…79FB`）用于全部验收。正式包只改了
  文字：RC1 的 CHANGELOG 和 README 把阴影闪烁写成“少 68–84%”，并说 1.30 在 14° 以上已用新方式；1.30.00 没有
  斜向贴合（`v1.30.00` 源码里没有 `WARVK_CSM_OBLIQUE`），68–84% 是与开发版比的。改为与 1.30.00 的实测对比
  （Lost Temple 黄昏，约 12.5° 少约 29%，约 10° 少约 71%）后重新打包。逐成员对比：玩家包 16 个成员中只有
  CHANGELOG.md、README.md、README_CN.md 和 manifest.json 不同，作者包 18 个成员中只有 manifest.json 不同
  （其中只有 sourceCommit 和构建输入清单的哈希变了）；d3d9.dll、前端、宿主、dxvk.conf 逐字节相同，所以
  RC1 的验收对正式包同样有效。两个 ZIP 的 testzip 都通过。
- 验收与边界见 `docs/RELEASE_1.31.00.md`；没覆盖的：KK 实机上的阴影修复与开局全屏图（仍黑）、两台机器的
  混合联机、战役存档读档。

## 现场与边界

- 作者本机游戏目录 `E:\Work\War3` 里装的是 12-17 的 1.31 测试版（用户同意），本次没有再部署。
- StormBreaker 用户工作树的未提交修改保留，没有进入构建或提交。
- 已通知编辑器会话（Audastra 0.6.0）可以带 WarVK 发布，并请它核对 0.6.0 说明里的闪烁数字、随包的 WarVK 文件取自
  正式附件。
