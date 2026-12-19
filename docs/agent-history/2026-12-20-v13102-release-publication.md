# v1.31.02 发布事务回执

## 远程结果

2026-12-19T18:04:44Z（台北 12-20 02:04）正式公开：Release ID 489320076，draft=false、prerelease=false、
latest=v1.31.02。[下载页](https://github.com/CallDisaster/War3VK/releases/tag/v1.31.02)。用户原话：
“准备1.31.02并且改一下PCSS让玩家能直观地修改得到软阴影的效果并且默认关闭PCSS使用PCF吧。”（候选包做好、验收后）
“发布 1.31.02”。

- 标签 `v1.31.02` 是附注标签，标签对象为 e1e1c7dc3a81e8ff466fc9f121f475444d4b03d7，指向
  7bece5d7041042a2ff7ecac8adce377f8cf96c1a。
- main 从 68d0312 快进到 7bece5d，与标签一起用 `--atomic` 推送，没有 force。本地工作分支是
  `warvk-1.31.02-release`（工作树 `D:/Work/warvk-1.31-release`），推送用显式 refspec `7bece5d…:refs/heads/main`。
- 旧标签未改动：v1.31.00 标签对象仍为 3d5b976，v1.31.01 仍为 7180212。
- 推送范围共 6 个提交（4753ac1、562b1bc、a7ac75d、2c0cf59、ed6fb36、7bece5d）、34 个文件（+662/−144）。
  提交身份统一为 qilin；扫描新增行没有邮箱、凭据或二进制文件。

| 附件 | 字节 | SHA-256 |
| --- | ---: | --- |
| d3d9.dll | 22,601,386 | `E31C6399676955FD9ACDBEC6D0C63BAEBFB5934D179F7C2A218C939BA1830D46` |
| WarVK-1.31.02-win32.zip | 12,340,275 | `CC052A402BADB69BAB97B230A5C3DBB6C0B7BAEE1F4A867F561472A232C5B1AE` |
| WarVK-1.31.02-author-kit.zip | 109,712 | `783D77171B69BC4996FF5D5EDDB611498A4E17A9A335ACC5CA460077314F43C8` |
| SHA256SUMS.txt | 260 | `17908DA1224A4370EDBDD543F5769226158ADD67F9710A5F660ABB599901F917` |

先推送 main 和标签，再以已存在的标签（`--verify-tag`）建草稿。草稿阶段核对了两项：远端四个附件的 digest 与本地
一致，正文与 `docs/RELEASE_NOTES_1.31.02.md` 逐字相同（只把 CRLF 换成 LF）。然后公开并设为 latest；公开后读取
latest 复核附件 digest，远端标签 ref 指向 e1e1c7d，main 指向 7bece5d，公开下载链接返回 200。

## 本地核验

- 构建根 `D:/WarVK-Builds/v1.31.02-release-20261219`。冻结清单链：`source-manifest.json`（a7ac75d 首次冻结，
  4938 个文件）→ `source-final.json`（协议测试的 Lighting 偏移，2c0cf59）→ `source-final-r2.json`（发布范围文档与
  发布说明，7bece5d；4939 个文件）。运行时源码与构建输入始终未变。
- 打包命令：`package_v122_release.py --manifest source-final-r2.json`，前端为打包器固定的 `F2AA2CA1…A6718A`
  （12-19 由 4753ac1/562b1bc 的源码构建；冻结源码里再构建只差 6 个时间戳字节），宿主回执为冻结源码里的
  `AutoTest/artifacts/host-build-13102/receipt.json`（未剥离 `E0FB02B7…942E77`）。未剥离 d3d9.dll
  `D88B0442…5040FC92`。输出 `package-r3/`，`release-audit.json` 为 ok=true，sourceCommit 7bece5d。
- **RC1 与正式包。** RC1（`package-r2/`，sourceCommit 2c0cf59；第一次打包 a7ac75d 的产物逐字节相同）用于全部验收。
  正式包只因发布范围文档和发布说明多了两个提交而重新打包：玩家包 16 个成员、作者包 18 个成员中都只有
  manifest.json 不同；d3d9.dll、前端、宿主、dxvk.conf 逐字节相同，所以 RC1 的验收对正式包同样有效。两个 ZIP 的
  testzip 都通过。
- 验收与边界见 `docs/RELEASE_1.31.02.md`；没覆盖的：Ctrl+F1 面板里的新滑块没在自动化里截图；真实的驱动崩溃只用
  测试开关模拟；Intel/AMD 显卡。

## 现场与边界

- 作者本机游戏目录 `E:\Work\War3` 里装的是 RC1 的运行时文件，与正式包逐字节相同；之前的 1.31.01 运行文件备份在
  `D:/WarVK-Builds/v1.31.00-dev/backup-before-13102-rc-1220`。用户的 `WarVK\settings.ini` 没有存过 `Shadows.Pcss`，
  所以默认显示 PCF。
- Audastra 不需要随之更新：0.6.0 的说明写的是“需要 WarVK 1.31.00 或更新”。编辑器自己的光照核心
  （`src/war3_lighting_core`）PCSS 默认仍为开，与游戏的新默认（PCF）不同，留给编辑器那边决定。
