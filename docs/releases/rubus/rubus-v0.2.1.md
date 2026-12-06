# 悬钩子 RosXingMa rubus-v0.2.1 — 共享 UI 物理键映射修复

悬钩子产品线第三个正式版本，2026-12-06 从本 tag 源码构建。相对 v0.2.0，
这一版只修一处共享 UI 的物理键映射缺陷（DEF-010）；形码核心、码表与
Scheme 能力缝未改。拼音线同批发布 `pipa-v0.2.1`，但两条线各自独立构建、
独立发布，互不阻塞。

## 资产

| 文件 | 用途 |
| --- | --- |
| `rosxingma.ime` | IMM32 输入法模块（32 位，MinGW i686 构建） |
| `install-rosxingma.exe` | CLI 安装器（不含码表数据） |
| `rosxingma-table.exe` | 码表管理 CLI（list / import / pack install / …） |
| `rosxingma-config.exe` | 码表配置 GUI |
| `setup-rosxingma.exe` | 自包含 GUI 安装器（四份 RCDATA 载荷 + miniz） |
| `RosXingMa-Pack-Shape86-v1.0.0.zip` | 可选第三方 86 键码表包 |
| `RosXingMa-Pack-Shape98-v1.0.0.zip` | 可选第三方 98 键码表包 |
| `SHA256SUMS.txt` | 本 tag 实际资产的 SHA-256 清单，下载后逐项核对 |
| `INFO.txt` | tag、source commit 与 workflow run |

发布资产由 CI 的 `release-rubus` job 用**本次运行的构建产物**装配并上传，
下载后回验 `sha256sum -c SHA256SUMS.txt`。不要用旧版哈希或 `latest` 地址。

## 安装

优先双击 `setup-rosxingma.exe`：安装包已内嵌 IME、CLI、码表 CLI 与配置 GUI。
两个 Shape 数据包为可选，安装器先枚举自身目录下命中白名单的 `*.zip` 并导入；
未命中才回退远端固定 URL。CLI 路径见 `xingma/README.md`。

Shape86 的同目录发现白名单 SHA-256（与 v0.2.0 一致，数据包未换代）：

```
3f0edf50f770c75391ef51b5640f6b3d251b4b4800c7007451ce92ad2d1f735c
```

远端兜底仍固定指向历史 `Rubus-v0.1.0` 的 Shape86 v1.0.0 资产（同一份 zip，
本 release 也附带）；这里刻意不用 `latest`，避免后续非数据包版本改动悄悄改掉下载目标。

## 本版内容

- **DEF-010 物理键映射修复**：共享软键盘的扫描表首项原写 ASCII `L'`'`（0x60），
  而反引号键的真实 VK 是 `VK_OEM_3`（0xC0）；`physical_from_vk()` 不认 0x60，
  导致该键永不灰底高亮、R14 物理键直出不发符号。本版把完整 VK→物理键映射与
  唯一权威扫描序列表抽到 OS-free 头文件 `soft_keyboard_vk_win32.hpp`（沿用
  `key_char_win32.hpp` 模式），扫描首项修正为 0xC0。
- **防漂移门禁**：`soft_keyboard.cpp` 用 22 条 `static_assert` 把 OS-free 数值
  钉死到真实 Win32 VK 宏；宿主单测覆盖全键位映射、扫描序列每项可映射且有
  live slot、0x60 拒绝、反引号在扫描序列中；红绿验证确认测试能抓住回归。
- 其余能力（25 页键面、两排 9 格页签、CJK 字体回退、Scheme 两产品隔离、
  S0 三项裁决）与 v0.2.0 一致，未改动。

## 构建与验证口径

| 项 | 结果 |
| --- | --- |
| 宿主 ctest | 32/32 |
| `check_m1` | 137/137（新增 DEF-010 门禁） |
| `check_core` / `check_icons` / `check_docs` | 通过 |
| CI 同款全量语法检查（含 22 条 VK `static_assert`） | 通过 |
| DEF-010 红绿 | 回退 bug 时 3 项断言失败，恢复后通过 |
| 版本门禁 | tag、`xingma/ime/version.h` 与产物 FILEVERSION 一致（`0.2.1.0`） |

本版改动位于共享 UI 层，宿主红绿与语法门禁已闭环；guest 实机的灰底高亮/
反引号直出未单独复验（验收 VM 已关闭），按 L1 纪律留待下次 VM 会话确认。

## 已知限制

- R11/R14 优先级按 owner 裁决**维持 R14 优先**：软键盘可见时物理键直出键面
  符号，标点键此时不做中英标点转换。这是既定行为，不是本版缺陷。
- 窗口标题栏由系统窗口管理器字体绘制，应用侧无法控制；nightly 0.4.17-dev
  若缺 CJK 字体，标题栏中文仍可能显示方框。程序自身 UI 文本已按 v0.2.0 的 L1 修复。
- 本 release 不含字体。nightly 需要中文 UI 时请自行安装 CJK 字体（例如
  Noto Sans SC）；stable 0.4.16 自带 CJK 字体。
- P4 的 LRU / 延迟换表、P5 格式兼容性仍开放。
- Windows 真机安装仍走 CLI 路径；GUI 安装器平台白名单当前仅 ReactOS。

## 适用版本

ReactOS 0.4.16 stable 与 0.4.17-dev nightly；tag 版本不超过当前测试机的最高
ReactOS 版本（门禁实测 guest_max=0.4.17）。
