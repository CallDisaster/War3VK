# v1.31.01 发布事务回执

## 远程结果

2026-12-18T15:58:49Z（台北 23:58）正式公开：Release ID 488131331，draft=false、prerelease=false、
latest=v1.31.01。[下载页](https://github.com/CallDisaster/War3VK/releases/tag/v1.31.01)。用户原话：
“准备 1.31.01”（候选包做好、验收后）“发布 1.31.01”。

- 标签 `v1.31.01` 是附注标签，标签对象为 7180212ee5437ca70409048979905936c8e7223f，指向
  9003e26e753f6c4085d9b0085315e81b7f90d255。
- main 从 6dab146 快进到 9003e26，与标签一起用 `--atomic` 推送，没有 force。本地工作分支是
  `warvk-1.31.01-release`（工作树 `D:/Work/warvk-1.31-release`），推送用显式 refspec `9003e26…:refs/heads/main`。
- 旧标签未改动：v1.31.00 标签对象仍为 3d5b976（指向 249b7a8）。
- 推送范围共 6 个提交（06573c7、eef5f94、f861b32、ad75a48、0981539、9003e26）、27 个文件（+289/−77）。
  提交身份统一为 qilin；扫描新增行没有邮箱、凭据或二进制文件。

| 附件 | 字节 | SHA-256 |
| --- | ---: | --- |
| d3d9.dll | 22,589,098 | `7BD7183875A33F7F9A6EB4CEF6EC288913126740E164295AEEEE51A1F55A89AC` |
| WarVK-1.31.01-win32.zip | 12,328,566 | `08A5AB1750790EF5442FD6E30332688AD98DEA51514965991B0D5BE50431A7CE` |
| WarVK-1.31.01-author-kit.zip | 109,486 | `08827314D442E818398941D8EE65EA629E1FAAC74A2F0EA8E1145AB975045CF3` |
| SHA256SUMS.txt | 260 | `20E556D53E0BAA9BB67746289BDA3E14E4731EC600C09602AC27335659355B05` |

先推送 main 和标签，再以已存在的标签（`--verify-tag`）建草稿。草稿阶段核对了两项：远端四个附件的 digest 与本地
一致，正文与 `docs/RELEASE_NOTES_1.31.01.md` 逐字相同（只把 CRLF 换成 LF）。然后公开并设为 latest；公开后读取
latest 复核附件 digest，远端标签 ref 指向 7180212，main 指向 9003e26。

## 本地核验

- 构建根 `D:/WarVK-Builds/v1.31.01-release-20261218`。冻结清单链：`source-manifest.json`（f861b32 首次冻结，
  4935 个文件）→ `source-final.json`（三个测试文件，ad75a48）→ `source-final-r2.json`（发布范围文档与发布说明，
  9003e26；4936 个文件）。运行时源码与构建输入始终未变，打包器逐一核对了 `src/d3d9`、`src/dxvk`、`src/util`、
  `subprojects/war3fx`、`tools/render_host` 与仓库一致。
- 打包命令：`package_v122_release.py --manifest source-final-r2.json`，前端为 12-18 由 eef5f94 构建的
  `6FFA9418…EB57B`（打包器固定值；冻结源码里再构建只差 4 个时间戳字节），宿主回执为冻结源码里的
  `AutoTest/artifacts/host-build-13101/receipt.json`（未剥离 `942ED435…8B8271`）。输出 `package-r3/`，
  `release-audit.json` 为 ok=true，sourceCommit 9003e26。
- **RC1 与正式包。** RC1（`package-r2/`，sourceCommit ad75a48）用于全部验收。正式包只因发布说明多了一个提交而
  重新打包：玩家包 16 个成员、作者包 18 个成员中都只有 manifest.json 不同；d3d9.dll、前端、宿主、dxvk.conf
  逐字节相同，所以 RC1 的验收对正式包同样有效。两个 ZIP 的 testzip 都通过。
- 验收与边界见 `docs/RELEASE_1.31.01.md`；没覆盖的：正式包本身没有在 KK 上再跑（同源构建在 KK 上通过两次），
  其他把界面挪到屏幕外的 KK 地图。

## 现场与边界

- 作者本机游戏目录 `E:\Work\War3` 里装的是 RC1 的运行时文件，与正式包逐字节相同（12-18 用户把机器交给本会话
  调试 KK 问题）；之前的 1.31 测试版备份在 `D:/WarVK-Builds/v1.31.00-dev/backup-before-13101-rc-1218`。
- Audastra 不需要随之更新：0.6.0 的说明写的是“需要 WarVK 1.31.00 或更新”。
