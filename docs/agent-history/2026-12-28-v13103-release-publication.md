# v1.31.03 发布事务回执

## 远程结果

2026-12-28T07:21:07Z（台北 15:21）正式公开：Release ID 500493075，draft=false、prerelease=false、latest=v1.31.03。
[下载页](https://github.com/CallDisaster/War3VK/releases/tag/v1.31.03)。用户原话：“准备 1.31.03”；看过候选版、按意见改完、
再次验收后：“发布 1.31.03”。

- 标签 `v1.31.03` 是附注标签，标签对象为 ca506b083c80a457d0949913f453daeef5e46140，指向
  0295cef2ba51044ebaadc3052fa9ce5e1bcf12de。
- main 从 2f45905 快进到 0295cef，与标签一起用 `--atomic` 推送，没有 force。本地工作分支是 `warvk-1.31.03-release`
  （工作树 `D:/Work/warvk-1.31-release`）。旧标签 v1.31.00、v1.31.01、v1.31.02 未改动。
- 推送范围共 11 个提交（fcc1730、aaf4eb1、2b27176、a0de163、333855d、6bab50f、b7a5ccd、d9df8a2、9e36325、26f12da、0295cef）、
  50 个文件（+1802/−88）。提交身份统一为 qilin；扫描全部提交的新增行，没有个人邮箱、凭据或二进制文件。

| 附件 | 字节 | SHA-256 |
| --- | ---: | --- |
| d3d9.dll | 22,617,770 | `B33384F0856CEA21D5759372C2947B7B972FAB1665DB8E1CCED1FA9DB0436105` |
| WarVK-1.31.03-win32.zip | 12,362,501 | `BFDC9C4A9D45FF7AA41438FE770C1A6FA78E9B803B208B7327470A38B08D1712` |
| WarVK-1.31.03-author-kit.zip | 109,892 | `CF8DBA74D917575490602E32E8DA81990EE307BFDA583A5AC2E12CC8700B0042` |
| SHA256SUMS.txt | 260 | `EED84EE3612A6748DB60E6CDD5094E086AE2E025D0D9F901EC99539E28401197` |

先推送 main 和标签，再以已存在的标签（`--verify-tag`）建草稿；草稿阶段核对远端四个附件的 digest 与本地一致，正文与
`docs/RELEASE_NOTES_1.31.03.md` 逐字相同（只把 CRLF 换成 LF），然后公开并设为 latest。公开后四个附件都从公开链接下载回来，
与本地逐字节相同。

## 本地核验

- 构建根 `D:/WarVK-Builds/v1.31.03-release-20261228`。冻结清单链：`source-manifest.json`（6bab50f 首次冻结）→
  `source-final.json`、`source-final-r2.json`（文档）→ `source-final-r3.json`（26f12da，地面和悬崖进倒影）→
  `source-final-r4.json`（0295cef，文档）。d3d9.dll 的构建输入从首次冻结起没有变过。
- 前端为打包器固定的 `F2AA2CA1…A6718A`（和 1.31.02 相同）。64 位渲染进程为冻结源码里的全新构建 `host-build-13103-r3`
  （未剥离 `CCAB51DD…749A25`，包内 `F4B571A7…C05499D`）。未剥离 d3d9.dll `11AC0236…DC97F9`。输出 `package-r4/`，
  `release-audit.json` 为 ok=true，sourceCommit 0295cef。
- `package-r3/`（26f12da）用于最后一轮验收；`package-r4/` 只多了验收文档，两个 ZIP 里都只有 manifest.json 不同。
- 验收与边界见 `docs/RELEASE_1.31.03.md`。没覆盖的：真人打完的一整局、联机、Intel/AMD 显卡和核显、战役存档读档。

## 现场与边界

- 作者本机游戏目录 `E:\Work\War3` 里的运行时文件与正式包逐字节相同；1.31.02 的运行文件和 `settings.ini` 备份在构建根的
  `backup-before-13103-rc-1228`。发布前用户用最终的程序文件又玩了一局（15:15～15:19，23,012 帧，日志 0 错误）。
- 下一版要处理：转发层等渲染进程第一个回答的上限只有 5 秒，电脑很忙时游戏可能刚启动就退出（1.31.00 起就有，已写进发布说明）。
