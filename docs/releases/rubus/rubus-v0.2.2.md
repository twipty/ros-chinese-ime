# 悬钩子 RosXingMa rubus-v0.2.2 — 工具栏矢量图标重绘 + 软键盘字体交付链

悬钩子产品线第四个正式版本，2026-12-17 从本 tag 源码构建。相对 v0.2.1，
本版更新三项：① 工具栏 13 个图标全部换为 ArtCraft 矢量重绘版（六档位
18–288 px，与拼音线共享同一份光栅）；② GUI 安装器 `setup-rosxingma.exe`
内嵌 RoseSymbol 软键盘键面字体并自动注册（OFL 1.1）；③ DEF-011 字体卸载残留
修复（所有权快照前移 + CLI 统一清理）。形码核心、码表与 Scheme 能力缝未改。
拼音线同日发布 `pipa-v0.2.2`，两条线各自独立构建、独立发布，互不阻塞。

## 资产

| 文件 | 用途 |
| --- | --- |
| `rosxingma.ime` | IMM32 输入法模块（32 位，MinGW i686 构建；**工具栏图标为新矢量版**） |
| `install-rosxingma.exe` | CLI 安装器（不含码表数据） |
| `rosxingma-table.exe` | 码表管理 CLI（list / import / pack install / …） |
| `rosxingma-config.exe` | 码表配置 GUI |
| `setup-rosxingma.exe` | 自包含 GUI 安装器（四份 RCDATA 载荷 + miniz；**内嵌 RoseSymbol 字体自动注册**） |
| `RosXingMa-Pack-Shape86-v1.0.0.zip` | 可选第三方 86 键码表包 |
| `RosXingMa-Pack-Shape98-v1.0.0.zip` | 可选第三方 98 键码表包 |
| `RoseSymbol.ttf` | 软键盘符号字体（OFL 1.1；安装器自动注册，卸载按所有权清理） |
| `OFL.txt` | RoseSymbol 字体许可证（OFL 1.1） |
| `SHA256SUMS.txt` | 本 tag 实际资产的 SHA-256 清单，下载后逐项核对 |
| `INFO.txt` | tag、source commit 与 workflow run |

发布资产由 CI 的 `release-rubus` job 用**本次运行的构建产物**装配并上传，
下载后回验 `sha256sum -c SHA256SUMS.txt`。不要用旧版哈希或 `latest` 地址。

## 安装

优先双击 `setup-rosxingma.exe`：安装包已内嵌 IME、CLI、码表 CLI 与配置 GUI，
并自动把 RoseSymbol 字体写入 `%SystemRoot%\Fonts\ROSESYM.TTF`——软键盘
「卢恩/音标/纸牌」等符号键面开箱即用。两个 Shape 数据包为可选，安装器先枚举
自身目录下命中白名单的 `*.zip` 并导入；未命中才回退远端固定 URL。CLI 路径见
`xingma/README.md`。

Shape86 的同目录发现白名单 SHA-256（与 v0.2.1 一致，数据包未换代）：

```
3f0edf50f770c75391ef51b5640f6b3d251b4b4800c7007451ce92ad2d1f735c
```

远端兜底仍固定指向历史 `Rubus-v0.1.0` 的 Shape86 v1.0.0 资产（同一份 zip，
本 release 也附带）；这里刻意不用 `latest`，避免后续非数据包版本改动悄悄改掉下载目标。

## 本版内容

### 工具栏图标：ArtCraft 矢量重绘（xingma 线同步）

- 13 个工具栏图标以矢量源（`docs/icos/ui-icons/artcraft`）重绘，直出
  18/36/54/72/144/288 px 六档位图；悬钩子与拼音线共享同一份光栅
  （`framework/include/imfw/generated/ui_icon_raster.hpp`），本版起
  RosXingMa 的工具栏与 RosPinyin 一致为矢量新版（v0.2.1 仍嵌旧位图）。

### GUI 安装器集成软键盘字体

- `setup-rosxingma.exe` 内嵌 RoseSymbol 键面字体（1.39 MB，OFL 1.1），
  安装时自动注册，重启后软键盘符号键面直接可用；字体失败只警告不中断安装。

### DEF-011 卸载残留修复

- 所有权快照前移到写注册表之前，CLI 侧统一清理路径：卸载后 TTF /
  HKLM 值 / Owned 标记全清，重启不复活；不碰用户手工装入的同名字体。

## 已知限制

- 字体强依赖：`[全]` 模式需文津 P0/P2/P3 三片，不随包分发；
- 姓名冷僻字可达性为形码候选深度的固有取舍（见 HANDOVER §3.3）；
- 6081 nightly 交叉验证留待 VNC 复核（`COMPATIBILITY-TEST-PLAN.md`）。
