# RosPinyin v0.2.1「墨」— 正式版

RosPinyin 是 ReactOS 平台的独立第三方中文输入法软件包。本文只说明下载、安装、使用与字体依赖。

相对 v0.1.2 的更新集中在 **M6 软键盘重构与验收**（U6 定稿），并修复一处物理键映射缺陷：

- **软键盘布局（M6 U6）**：主区压到两排，页签缩为两行各 9 格中文短名 +「其他」下拉（余下 8 页）；标题栏显示 `Rose软键盘-<当前键面>`；功能键统一主题色大小写形式。
- **25 页键面与案例**：序号/数字/音标/上下标/拉丁/希腊/卢恩/希伯来/纸牌/麻将/音乐等 25 页，每页配逐键上屏案例；空格归一为真正的空格。
- **点击直出与大小写**：点击键面直接上屏，不经拼音候选；取前台线程焦点投递 `WM_CHAR`，Caps 切换输出对应大小写。
- **字体覆盖**：新增 `RoseSymbol` 子集字体覆盖全部 1168 个键面码点，修复卢恩等符号页空白与部分键面显示不全；UI 文本采用 CJK 优先回退链。
- **双机验收**：6082 stable（0.4.16）核心 M6 项全通过，6081 nightly（0.4.17-dev）功能可用；证据与哈希清单归档于 `m0/vm/evidence/m6-acceptance/`（本地证据，不随 release 分发）。
- **DEF-010 修复**：物理键扫描表首项原用 ASCII `L'`'`（0x60），而反引号键真实 VK 为 `VK_OEM_3`（0xC0），导致该键永不灰底高亮、物理键直出不发符号。映射表抽到 OS-free 头文件 `soft_keyboard_vk_win32.hpp` 供宿主单测，22 条 `static_assert` 钉死 VK 数值；红绿验证通过。

## 下载与校验

Release 资产 = **三个平台构建** + 与之并列的工具/校验/许可（2026-12-16 口径）：

| 资产 | 内容 |
|---|---|
| `pipa_v_0.2.1_reactos_gui_i686.exe` | 构建 1：ReactOS 自包含 GUI 安装器，双击安装/卸载 |
| `pipa_v_0.2.1_reactos_cli_i686.zip` | 构建 2：ReactOS 命令行安装包——`install-rospinyin.exe` + `rospinyin.ime` + `rospinyin.dat` + `rospinyin-lexicon.dat` |
| `pipa_v_0.2.1_libernt_cli_x64.zip` | 构建 3：LiberNT 安装包——`install-rospinyin-x64.exe` + `rospinyin-tip.dll` + `rospinyin.dat` + `rospinyin-lexicon.dat` |

构建命名固定为 `pipa_<通道>_<版本号>_<平台>_<安装器类型>_<架构>`（通道 = `v`/`alpha`/`beta`，正式版用 `v`；CI 用 `${TAG#pipa-v}` 自动去掉 tag 前缀）。后续新平台构建按同格式追加。
| `rhash.exe` | 校验工具（与三个构建并列，不入包） |
| `SHA256SUMS.txt` | 本次 tag 全部资产的实际哈希 |
| `LICENSE` / `NOTICE.txt` / `OFL.txt` | 许可文本（与三个构建并列；OFL 为内嵌 RoseSymbol 字体的许可） |
| `INFO.txt` | tag、source commit 与 workflow run |

下载后先用 `SHA256SUMS.txt` 核对资产。GUI 安装器只在 ReactOS 上放行；ReactOS 命令行路径解 `rospinyin-reactos-cli-bundle.zip` 后按 `tools/install-rospinyin/README.md` 走 `/step1..4`。

### LiberNT（amd64）安装

LiberNT 自研分支（4b393a4 Dec 构建）为 TSF/TIP 平台，与 ReactOS 的 IMM32 是**互斥的两个包**：

1. 解 `pipa_v_0.2.1_libernt_cli_x64.zip`（按通道/版本实际命名），amd64 机器上运行 `install-rospinyin-x64.exe /tsf`（装 TIP + dat + 词库 + RoseSymbol 软键盘字体 + 用户 Locale），需要默认布局时再加 `/tsfdefault`；卸载用 `/tsfu`（对称还原）。
2. ReactOS 机器用包内 i686 的 `install-rospinyin.exe /step1..4`，与 TIP 包互斥（同一 0804 布局只能有一个输入法）。
3. LiberNT 的 TIP 不进 ReactOS 交付链；`/tsf` 装好后重启，用简体中文布局即可在记事本等 TSF 应用打字。安装与互斥细节见 `libernt/ROUTE.md`。

**本 release 不包含字体**：文津三片字体、nightly Droid 字体包均按下方提示另行获取。

## 安装与升级

1. 运行 `install-rospinyin-gui.exe`，按提示安装；或在命令行按 `tools/install-rospinyin/README.md` 走 CLI 分步安装。
2. 安装完成后**重启系统**，用 `Alt+Shift` 切到「中文(简体) - RosPinyin」。升级安装后若仍是旧 IME 驻留，务必重启 guest。
3. 词组库由安装器内嵌必装，无需手动放置；`/status` 会显示词库的 SHA-256 核验结果。
4. 卸载用 GUI「卸载」按钮或 `install-rospinyin.exe /u`。安装器只清理自己登记的内容，系统自带字体不会被删除；用户自学习词库与开关配置由安装器一并清理。

## 字体依赖（重要）

`[全]` 模式按码点平面使用文津明朝三片字体（P0/P2/P3）。**必须三字体齐备才能正常显示，缺少任意一个的后果不可预知。**

- 字体不在本 release 资产内，请从[文津官方发布页](https://github.com/takushun-wu/WenJinMincho/releases/tag/v2.100)自行下载并校验后安装。
- ReactOS 0.4.17-dev nightly 缺少 `DroidSansFallback.ttf`，中文 UI 会显示为方框；可选 Droid 字体包的制作、安装与清理见 `tools/droid-font-pack/README.md`；原版字体 SHA-256 为 `82a74d0ef369ec7979172023cfff87f04f0a617a2871c39ef6aeb0f399c5cdaf`。stable 0.4.16 自带 CJK 字体，无需处理。
- 键面符号由 `RoseSymbol` 覆盖，不依赖系统字体；但标题栏由窗口管理器字体绘制，nightly 缺 CJK 字体时标题栏中文仍可能显示方框。
- 字体包不入库、不随安装器或 release 分发，也不替换系统已有字体。安装后用 `install-rospinyin.exe /status` 可查看字体与注册状态。

## 验证状态

| 项 | 结果 |
| --- | --- |
| 宿主 ctest | 32/32 |
| `check_m1` | 137/137 |
| `check_docs` / `check_core` | 通过 |
| CI 同款全量语法检查（含 22 条 VK `static_assert`） | 通过 |
| DEF-010 红绿 | 回退 bug 时 3 项断言失败，恢复后通过 |
| 实机 | 6082 stable 核心 M6 全通过；6081 nightly 功能可用（显示受缺 CJK 字体限制） |

实机取证由 QMP 键鼠注入执行；owner 2026-12-08 确认模拟键鼠与手打**等效**，不再要求手操复核。标 ⚠️/⏸ 的项（灰底高亮稳定态、IME 激活稳定性）保留为当时的取证限制，可用 `--human` + `--verify-shot` 补取；补取不到则如实标注「未取证」，不转为手操待办。

## 已知限制

- R11（中英标点转换）与 R14（软键盘可见时物理键直出）按 owner 裁决**维持 R14 优先**：软键盘可见时物理键直出键面符号，标点键此时不做中英标点转换。这是既定行为，不是缺陷。
- 6081 nightly 缺 Droid Sans Fallback，中文 UI（标题栏、页签名、工具条第 4 枚）显示为方框；`RoseSymbol` 仅覆盖键面符号。属环境问题，建议补装 CJK 字体后复验。
- 灰底高亮为按下瞬态，注入下曾抓取不到稳定高亮态；按 2026-12-08 等效口径不再要求手操确认，可用 `--human` / `--verify-shot` 补取，取不到则如实标注未取证。
- P4 的 LRU / 延迟换表、P5 格式兼容性仍开放。

## 适用版本

ReactOS 0.4.16 stable 与 0.4.17-dev nightly；tag 版本不超过当前测试机的最高 ReactOS 版本（门禁实测 guest_max=0.4.17）。LiberNT amd64 构建随包提供（实验平台，ReactOS 之外）。

## 发版口径（owner 2026-12-16 定稿）

- Release 资产固定为**每个平台一个构建**：GUI 安装器或「安装器 + 全部依赖」压缩包二选一；工具（`rhash.exe`）、校验（`SHA256SUMS.txt`）与许可（`LICENSE`/`NOTICE.txt`/`OFL.txt`）与三个构建并列，不入包。构建命名固定 `pipa_<通道>_<版本号>_<平台>_<安装器类型>_<架构>`。
- 后续新增平台（如 HaikuOS）按同一口径提供一个 GUI 安装包或一个安装压缩包，作为构建 4+ 加入 release。
- **pipa 与 rubus 的大版本 release（第二位数字变动的首个版本，如 0.2.1 → 0.3.0）一律包含 LiberNT 构建**；小版本与 alpha/beta 预发布默认不带，除非 LiberNT 侧本轮有修复需要提前交付。
- arm64 / riscv 架构不做实机测试，发行时仅提供标注为实验性的构建，不进入支持矩阵。
