# v1.31.04 发布事务回执

## 远程结果

2026-12-29T05:02:32Z（台北 13:02）正式公开：Release ID 501891262，draft=false、prerelease=false、latest=v1.31.04。
[下载页](https://github.com/CallDisaster/War3VK/releases/tag/v1.31.04)。用户原话：“准备 1.31.04~”；看过验收结果和已知问题后：
“发布 1.31.04”。

- 标签 `v1.31.04` 是附注标签，标签对象为 4a39a9dd5a1553886c929afa9ce3d523542e3901，指向
  54168ae4784c46320dcfd6c832ce4a626f907956。
- main 从 a144991 快进到 54168ae，与标签一起用 `--atomic` 推送，没有 force。本地工作分支是 `warvk-1.31.04-release`
  （工作树 `D:/Work/warvk-1.31-release`）。旧标签未改动。
- 推送范围共 13 个提交（32a9c27、710d1ab、40779d1、7183629、17c7845、4841e21、f8a0269、da81401、b8ecdea、238fcd3、6601b11、
  ebe87c3、54168ae）、103 个文件（+5179/−270）。提交身份统一为 qilin；扫描全部提交的新增行，没有个人邮箱、凭据或二进制文件。

| 附件 | 字节 | SHA-256 |
| --- | ---: | --- |
| d3d9.dll | 22,712,040 | `B7BC3D140A4206462877D8F4A3E72E752ECABB3D17BEE7AEBFEFBB4C4A796FE0` |
| WarVK-1.31.04-win32.zip | 12,429,125 | `05DC693269DF8DC626765ED6543C3AC49C05FBB0B5075E6663D0C0984BEC9B72` |
| WarVK-1.31.04-author-kit.zip | 110,074 | `BAE07C90891403D2102572D74906BD35A48731D9A1AC1C6D9A5A058DC519B539` |
| SHA256SUMS.txt | 260 | `AC1460519B4233F160EF5C0E9F5E9CF1A4951DE0C8AD26C694F2520D5B07E798` |

先推送 main 和标签，再以已存在的标签（`--verify-tag`）建草稿；草稿阶段核对远端四个附件的 digest 与本地一致，正文与
`docs/RELEASE_NOTES_1.31.04.md` 逐字相同，然后公开并设为 latest。公开后不登录从公开链接下载四个附件，与本地逐字节相同。

## 本地核验

- 构建根 `D:/WarVK-Builds/v1.31.04-release-20261229`。冻结清单链：`source-manifest.json`（da81401 首次冻结）→ `source-r2.json` →
  `source-r3.json` → `source-r4.json`（ebe87c3，验收用的程序）→ `source-r5.json`（54168ae，只多了文档）。
- 转发层为打包器固定的 `2DC00DEF…814598`（这一版换过）。64 位渲染进程为冻结源码里的全新构建 `host-build-13104-r3`
  （未剥离 `326FAEB1…E8AE`，包内 `25E3FAA2…B0F209`）。未剥离 d3d9.dll `50277CCD…CF4A4C7`。输出 `package-r2/`，
  `release-audit.json` 为 ok=true，sourceCommit 54168ae。
- `package-r1/` 用于最后一轮验收；`package-r2/` 里的三个程序和它逐字节相同，只有 CHANGELOG.md 和 manifest.json 不同。
- 验收与边界见 `docs/RELEASE_1.31.04.md`。没覆盖的：真人打完的一整局、联机、真的 1.27b、Intel/AMD 显卡和核显、战役存档读档。

## 现场与边界

- 作者本机游戏目录 `E:\Work\War3`：发布时是 1.31.03（12-29 09:06 装的开发构建已经被换回去了，这份回执原先写成“仍是开发构建”，有误）。
  13:17 按用户的话装上正式包，16 个文件与 win32.zip 逐字节相同，`settings.ini` 未动；1.31.03 的文件备份在
  `WarVK/Backups/20261229_pre_13104`。
- 下一版可以做：单进程每次绘制都要付的内存可读检查（`IsReadableRangeFast`、`SafeCopy`）。
