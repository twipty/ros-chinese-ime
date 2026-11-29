# 悬钩子 RosXingMa rubus-v0.1.0 — 首个里程碑

> 命名说明：本版历史上以 tag `Rubus-v0.1.0` 发布。自 2026-11-29 起，形码产品线
> 统一使用小写前缀 `rubus-`（家族名「悬钩子」），后续 tag 形如 `rubus-v0.1.1`、
> `rubus-alpha0.2.0`。本文件是规范化后的发布说明，对应同一份 0.1.0 资产。

形码家族的第一个里程碑版本，P3 VM 验收于 2026-11-29 完成。

## 资产

| 文件 | 用途 |
| --- | --- |
| `rosxingma.ime` | IMM32 输入法模块（32 位） |
| `setup-rosxingma.exe` | 自包含 GUI 安装器（四份 RCDATA 载荷 + miniz） |
| `install-rosxingma.exe` | CLI 安装器（不含码表数据） |
| `rosxingma-table.exe` | 码表管理 CLI（list / import / pack install / …） |
| `rosxingma-config.exe` | 码表配置 GUI |
| `RosXingMa-Pack-Shape86-v1.0.0.zip` | 可选第三方 86 键码表包 |
| `RosXingMa-Pack-Shape98-v1.0.0.zip` | 可选第三方 98 键码表包 |
| `SHA256SUMS.txt` | 上述资产的 SHA-256 清单，下载后逐项核对 |
| `INFO.txt` | tag、source commit 与 workflow run |

## 安装

优先双击 `setup-rosxingma.exe`：安装包已内嵌 IME、CLI、码表 CLI 与配置 GUI。
两个 Shape 数据包为可选，安装器先枚举自身目录下的 `*.zip`，按编译进白名单的
SHA-256 校验后导入；未命中才回退远端固定 URL。CLI 路径见
`xingma/README.md`。

## 数据包的唯一来源

发布构建中 `setup-rosxingma.exe` 固定指向本 release 的资产地址（不使用
`latest`）。Shape86 的本地发现白名单 SHA-256：

```
3f0edf50f770c75391ef51b5640f6b3d251b4b4800c7007451ce92ad2d1f735c
```

## 已知限制

- 本发布物本身不执行 VM 验收；验收需在 guest 内手工完成。
- P4 的 LRU / 延迟换表、P5 格式兼容性仍开放。
- Windows 真机安装仍走 CLI 路径；GUI 安装器的平台白名单当前仅 ReactOS。

## 验证口径

构建期：本地两轮干净重建产物字节一致；`ctest 9/9`；`-Wall -Wextra` 无告警。
发布期：CI 的 `release-rubus` job 用同次构建的产物装配，下载回验
`sha256sum -c SHA256SUMS.txt`。
