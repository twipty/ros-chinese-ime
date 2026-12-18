# 悬钩子 RosXingMa rubus-v0.2.3 — 标准提交通道 + 查询式锚点

悬钩子产品线第五个正式版本，2026-12-18 从本 tag 源码构建。本版随共享
`imfw` Win32/IMM32 平台层与 UI 同步两项修复，形码核心、码表与 Scheme
能力缝未改。拼音线同日发布 `pipa-v0.2.3`，两条线各自独立构建、独立发布。

## 本版内容

### DEF-030：提交改走 `WM_IME_COMPOSITION/GCS_RESULTSTR` + 查询式锚点（共享层）

- `ImeToAsciiEx` 将 UTF-16 提交串写入输入上下文组合串缓冲区，只返回一条
  `WM_IME_COMPOSITION(GCS_RESULTSTR)`；失败/超长回退旧 `WM_IME_CHAR`。
- 锚点优先发送 `WM_IME_REQUEST/IMR_QUERYCHARPOSITION` 查询应用字符坐标
  （`anchor_from_caret=3`），未应答再回退 `GetCaretPos()`/鼠标。
- 该修复直接惠及 RosXingMa 在 Firefox/Chromium/GTK/SDL/AWT/Tcl/Tk/Qt 等
  只认标准组合提交的应用中的上屏与定位。

### DEF-028：软键盘「其他」类别单击误选末项（共享 UI）

- 「其他」下拉改为抬起左键且仍在同一格时弹出，单击不再自动选中最下排
  「希伯来」键面。

## 资产

| 文件 | 用途 |
| --- | --- |
| `rosxingma.ime` | IMM32 输入法模块（32 位，MinGW i686 构建） |
| `install-rosxingma.exe` | CLI 安装器（不含码表数据） |
| `rosxingma-table.exe` | 码表管理 CLI（list / import / pack install / …） |
| `rosxingma-config.exe` | 码表配置 GUI |
| `setup-rosxingma.exe` | 自包含 GUI 安装器（四份 RCDATA 载荷 + miniz；内嵌 RoseSymbol 字体自动注册） |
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
并自动把 RoseSymbol 字体写入 `%SystemRoot%\Fonts\ROSESYM.TTF`。两个 Shape
数据包为可选，安装器先枚举自身目录下命中白名单的 `*.zip` 并导入；未命中才
回退远端固定 URL。CLI 路径见 `xingma/README.md`。

Shape86 的同目录发现白名单 SHA-256（与 v0.2.1/v0.2.2 一致，数据包未换代）：

```
3f0edf50f770c75391ef51b5640f6b3d251b4b4800c7007451ce92ad2d1f735c
```

远端兜底仍固定指向历史 `Rubus-v0.1.0` 的 Shape86 v1.0.0 资产（同一份 zip，
本 release 也附带）；这里刻意不用 `latest`，避免后续非数据包版本改动悄悄改掉下载目标。

## 已知限制

- 字体强依赖：`[全]` 模式需文津 P0/P2/P3 三片，不随包分发；
- 姓名冷僻字可达性为形码候选深度的固有取舍（见 HANDOVER §3.3）；
- 6081 nightly 交叉验证留待 VNC 复核（`COMPATIBILITY-TEST-PLAN.md`）。
