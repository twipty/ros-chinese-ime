# 悬钩子 RosXingMa rubus-v0.2.0 — 共享 UI 同步与字体回退修复

悬钩子产品线第二个正式版本，2026-12-06 从本 tag 源码构建。这一版把枇杷 M6 的
UI 能力同步进形码线，并通过 Scheme 能力缝把两个产品的窗口类名、标题与设置项
彻底隔离；同时修复了 nightly 下中文 UI 文字显示方框的问题。拼音线不受本版影响。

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

Shape86 的同目录发现白名单 SHA-256（与 0.1.0 一致，数据包未换代）：

```
3f0edf50f770c75391ef51b5640f6b3d251b4b4800c7007451ce92ad2d1f735c
```

远端兜底仍固定指向历史 `Rubus-v0.1.0` 的 Shape86 v1.0.0 资产（同一份 zip，
本 release 也附带）；这里刻意不用 `latest`，避免后续非数据包版本改动悄悄改掉下载目标。

## 本版内容

- **共享 UI 参数化**：工具条、软键盘、设置对话框的品牌文案与窗口类名改由
  `imfw::Scheme` 的能力缝提供，带默认实现；pipa 保留历史类名/标题/8 项占位，
  rubus 使用 `RosXingMaSoftKey` / `RosXingMaSettingsDlg` / `RosXingMa 设置`。
  两个 IME 同进程不再抢用同一窗口类名。
- **S0 三项裁决落地**：rubus 隐藏 Sentence 图标（6 枚按钮）、设置对话框使用空
  占位列表（5 个真实项）、框架新增 `SettingsStore` 接口与内存实现，两产品各自
  提供文件后端（rubus 为 `roxingma-settings.dat`）。
- **软键盘**：25 页键面数据、两排 9 格中文短名页签 +「其他」下拉 8 页；离屏位图
  缓存 + `show()` 预热 + `InvalidateRect`/`UpdateWindow` 同步首帧，消除轮询重绘
  堆积；页签命中改为逐格双轴判断，「其他」下拉命令基址修正为 1。
- **中文 UI 字体回退（L1）**：新增 CJK 优先的 UI 文本路径，页签与设置框原生子
  控件改用可显示中文的字体；键面符号继续走 RoseSymbol，符号页显示未退化。
- **映射表**：R21 仍为 M6 U6 验收版页表，按当前表冻结。
- **契约门禁**：新增 rubus Scheme 契约测试与 S0 防回退断言，图标栅格与门禁
  同步刷新。

## 构建与验证口径

| 项 | 结果 |
| --- | --- |
| MinGW i686 Release 干净重建 | 88/88 目标通过；`rosxingma.ime` 2,797,897 B |
| rubus 单元测试 | `ctest` 10/10 |
| 静态契约 | `check_core` 10/10、`check_m1` 136/136、`check_icons` 33/33、`check_docs` 7/7 |
| 版本门禁 | tag、`xingma/ime/version.h` 与产物 FILEVERSION 一致（`0.2.0.0`） |
| ReactOS PE 兼容性 | 不导入 `InitializeCriticalSectionEx`、CRT DLL 或 libstdc++/libgcc 等缺席运行时 |
| 实机回归 | 6081 nightly + 6082 stable 双档：页签/设置框中文正常、工具条「快」正常、希腊页 q→α 与普通上屏通道正常 |

实机取证记录在 `m0/vm/evidence/rubus-s3-full/`（本地证据，不随 release 分发）。
执行方式为 owner 授权下的 QMP 键鼠注入；本版覆盖 P0 清扫、抽样功能矩阵与
L1 双档回归，**不是 R6–R23 全量逐项 S3 签字**，完整手操验收仍由 owner 安排。

## 已知限制

- R11/R14 优先级按 owner 裁决**维持 R14 优先**：软键盘可见时物理键直出键面
  符号，标点键此时不做中英标点转换。这是既定行为，不是本版缺陷。
- 窗口标题栏由系统窗口管理器字体绘制，应用侧无法控制；nightly 0.4.17-dev
  若缺 CJK 字体，标题栏中文仍可能显示方框。程序自身 UI 文本已按 L1 修复。
- 本 release 不含字体。nightly 需要中文 UI 时请自行安装 CJK 字体（例如
  Noto Sans SC）；stable 0.4.16 自带 CJK 字体。
- P4 的 LRU / 延迟换表、P5 格式兼容性仍开放。
- Windows 真机安装仍走 CLI 路径；GUI 安装器平台白名单当前仅 ReactOS。

## 适用版本

ReactOS 0.4.16 stable 与 0.4.17-dev nightly；tag 版本不超过当前测试机的最高
ReactOS 版本（门禁实测 guest_max=0.4.17）。
