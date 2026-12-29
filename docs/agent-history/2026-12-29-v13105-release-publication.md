# v1.31.05 发布事务回执

## 远程结果

2026-12-29T08:38:06Z（台北 16:38）正式公开：Release ID 502091581，draft=false、prerelease=false、latest=v1.31.05。
[下载页](https://github.com/CallDisaster/War3VK/releases/tag/v1.31.05)。用户原话：“准备 1.31.05”；看过验收结果、知道测速还没有
可靠数字之后：“那就不管啦，我们能不能直接发布呀？”。

- 标签 `v1.31.05` 是附注标签，标签对象为 a18ba0dfa4a931b1aa1ec0eaf12bc526a576c783，指向
  973b695eba8a0ccc07334c95ea10f516a787332d。
- main 从 38b6806 快进到 973b695，与标签一起用 `--atomic` 推送，没有 force。本地工作分支是 `warvk-1.31.05-release`
  （工作树 `D:/Work/warvk-1.31-release`）。旧标签未改动。
- 推送范围共 6 个提交（8efd194、a8f5bf2、898797a、db38fc8、9afaee9、973b695）、32 个文件（+1058/−171）。提交身份统一为
  qilin；扫描全部提交的新增行，没有个人邮箱或凭据，没有删除文件。

| 附件 | 字节 | SHA-256 |
| --- | ---: | --- |
| d3d9.dll | 22,728,459 | `8773CCA8E5690ADD6A5522F82CE5F7FEF5840E33A60D7AD43B8BCA4F1E036F68` |
| WarVK-1.31.05-win32.zip | 12,436,993 | `6FB365F95C398B9558BD42FB3A94661D6D60619277B56CE41F9C158A62DA9787` |
| WarVK-1.31.05-author-kit.zip | 110,218 | `745870A26D719E0FDC52A45EA1F1432BCE1020A8918C1D5E2D432DA7EA682AD4` |
| SHA256SUMS.txt | 260 | `A5AF183830D48876B678FD97EB28168B4A2C6E0E56EBF29899050898495B8A42` |

先推送 main 和标签，再以已存在的标签（`--verify-tag`）建草稿；草稿阶段核对远端四个附件的 digest 与本地一致，正文与
`docs/RELEASE_NOTES_1.31.05.md` 相同，然后公开并设为 latest。公开后不登录从公开链接下载四个附件，与本地逐字节相同。

## 本地核验

- 构建根 `D:/WarVK-Builds/v1.31.05-release-20261229`。冻结清单链：`source-manifest.json`（9afaee9，验收用的程序）→
  `source-r2.json`（973b695，只多了文档）。
- 转发层为打包器固定的 `2DC00DEF…814598`，和 1.31.04 相同。64 位渲染进程为冻结源码里的全新构建 `host-build-13105`
  （未剥离 `D90BF7A9…D0B264`，包内 `8C13CB13…B8D13D`）。未剥离 d3d9.dll `D9F1F69F…16F946`。输出 `package-r1/`，
  `release-audit.json` 为 ok=true，sourceCommit 973b695。
- 验收用的是打包前同样剥离的三个程序（`pre/player`），和包里的逐字节相同。
- 验收与边界见 `docs/RELEASE_1.31.05.md`。没覆盖的：反馈玩家的地图、真人打完的一整局、联机、Intel/AMD 显卡和核显、战役存档
  读档，以及空闲电脑上的新旧速度对比。

## 现场与边界

- 作者本机游戏目录 `E:\Work\War3` 里是 13:16 装的 1.31.04，没有换成这一版。
- 下一版可以做：画面外的悬崖和山坡（地面块）的影子；电脑空闲时补一轮新旧交替的测速。
