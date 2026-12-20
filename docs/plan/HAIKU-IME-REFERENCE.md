# HaikuOS 既有输入法参照分析（实现 · 安装 · 入库路径）

> 日期：2026-12-19
> 定位：本文是 RosPinyin Haiku 支线（`HAIKU-IME-PLAN.md`）的**参照环节**。
> 目的：解剖 Haiku 上已有的中文输入法，理清三条线——**实现机制、安装布局、软件包入库路径**，
> 为 A2–A5 的装机、打包与发布提供可对照的先例。
> **纪律：本文不引用任何第三方源码，只描述架构、文件路径、配置字段与事实。**
> 分析对象：BeCJK（HaikuPorts 唯一入库的 CJK 输入法）、海酷拼音 Haiku Pinyin（跨平台同引擎形态）、
> 以及 Haiku 官方 Input Server 机制本身（Be Book / Haiku Book）。
> 依据：见文末 §5 来源清单。

---

## 0. 结论速览

| 参照对象 | 形态 | 安装方式 | 入库路径 | 对本项目的价值 |
|---|---|---|---|---|
| **BeCJK** | 老式 CJK add-on，字典作可加载模块 | `pkgman install becjk` | **HaikuPorts 官方**（`app-i18n/becjk` recipe） | 官方入库的**标准范式**：固定 commit + checksum + typed resolvables + 标准目录变量 |
| **海酷拼音** | 跨平台同引擎，Haiku 端 input_server 插件 | 下载 `.hpkg` 放入 `~/config/packages` | **自发布 Release + GPG 签名校验**（未入 HaikuPorts） | 与 RosPinyin **定位镜像**：一套引擎多平台原生前端；证明 inline 模式与自发布路线可行 |
| **Input Server 机制** | `input_server` 单进程加载 method add-on | 系统级 / 用户级 / non-packaged 三层目录 | — | 印证 A1 的启动红线与 A5 的安装布局 |

**一句话**：BeCJK 给出"怎么被官方收编"，海酷拼音给出"怎么自己装机"，两者合起来正是 RosPinyin A5 要走的**双轨路线**——先自发布 hpkg 验证，成熟后再进 HaikuPorts。

---

## 1. 通用机制：Haiku 输入法是怎么跑起来的

这一层不针对某个输入法，而是 Haiku 平台本身的规则。理解它，才知道 A1 骨架和 A5 安装脚本该对齐什么。

### 1.1 宿主形态

- Haiku 没有 Linux 的 fcitx / ibus 层。输入法机制源自 BeOS 时代：**`input_server` 单进程加载 method add-on，服务所有应用**。
- 输入法 = 一个实现了 `BInputServerMethod` 的**共享库（add-on）**，放进 `input_server/methods/` 目录。
- 开机时由 `input_server` 加载，调用 C 入口 `instantiate_input_method()` 创建实例。
- `BInputServerMethod` 继承 `BInputServerFilter`，声明在 `add-ons/input_server/InputServerMethod.h`，属 `libbe.so`。

### 1.2 关键生命周期钩子（与本项目 A1 骨架一一对应）

| 钩子 | Haiku 侧语义 | 本项目对应 |
|---|---|---|
| 构造 / `InitCheck()` | 设置输入法名 + 16×16 8-bit 图标（显示在 Deskbar 键盘菜单）；可在此初始化，但**必须轻量** | `ime_addon.cpp` 的 `InitCheck()`，只读数据、不碰服务 |
| `MethodActivated(bool)` | 用户从 Deskbar 菜单选中/取消时调用 | `ime_addon.cpp` 的 `MethodActivated()`，记录状态 |
| `Filter(BMessage*, BList*)` | 处理按键消息，`B_KEY_DOWN` 携带 `bytes`/`raw_char`/`modifiers` | `key_translate_haiku.cpp`，从 `bytes` 直接填 `KeyEvent::ch`，不用 VK 表 |
| `SetMenu(BMenu*, BMessenger)` | 给 Deskbar 菜单挂自绘菜单项 | A5 阶段的配置入口 |
| `EnqueueMessage(BMessage*)` | 把消息插回 input server 事件队列（上屏用） | A3 的上屏路径 |

### 1.3 组合与通信协议

- add-on 通过 `B_INPUT_METHOD_EVENT` 消息与客户端文本视图通信，opcode 四种：
  `STARTED` / `CHANGED` / `STOPPED` / `LOCATION_REQUEST`。
- 组合串用 `B_INPUT_METHOD_CHANGED` 承载：`be:string` + `be:clause_start/end`。
  → 直接印证本项目 `Result.segments` → `be:clause_start/end` 的映射判断。
- 候选窗用 `BWindow`，靠 `LOCATION_REQUEST` 的 `be:location_reply` 定位。
- 上屏：`be:confirmed` + `B_INPUT_METHOD_STOPPED` + `EnqueueMessage(B_KEY_DOWN(bytes))`。

**两种输入模式**（决定 A3 的窗口策略）：
- **inline 模式**：原生 `BTextView` / `BTextControl` 自动进入，候选字直接出现在光标处。海酷拼音在 BTextView、Terminal、Temino 中均实现 inline。
- **bottom-line 模式**：自绘文本控件不支持 inline，add-on 弹小窗收字，再把字符当按键事件塞给应用。

### 1.4 三条安装目录（三层作用域）

| 层级 | 路径 | 用途 |
|---|---|---|
| 系统级 | `/boot/system/add-ons/input_server/methods/` | 包管理器安装的正式 add-on |
| 用户级 | `/boot/home/config/add-ons/input_server/methods/` | 用户自装 |
| non-packaged | `/boot/home/config/non-packaged/add-ons/input_server/methods/` | 开发测试；可用"disable user addons"启动选项规避坏 add-on |

> 开发期经验：把测试 add-on 放 `~/config/non-packaged/`，出问题时用"禁用用户 add-on"启动即可移除，不必进救援环境——这对本项目 M8 P13「卸载救援文档」有直接借鉴。

### 1.5 两条铁律（本项目已知，参照再次印证）

1. **启动红线**：add-on 在开机早期加载，早于 Media / Network 服务。在 `InitCheck()` 里碰这些服务会把系统搞死。→ A1 的"只读数据、不碰服务"是对的。
2. **卸载陷阱**：`input_server` 不动态重载 add-on，卸载已加载的 add-on 会崩掉 input_server；替换 add-on 后必须重启服务。→ 装机/卸载后必须 `launch_roster restart input_server`（或产品自带重启脚本）。

---

## 2. 参照一：BeCJK（官方入库范式）

### 2.1 身世与组成

- 2001–2002 年由 Anthony Lee 为 legacy BeOS 编写，经 Andrew Bachmann 转交，现由 **HaikuArchives** 维护。
- 官方主页标注为 **Haiku 上唯一打包好的中文输入法**（HaikuPorts 中 `becjk-1.0.1`）。
- 代码按许可证分三部分（这是本项目 A5-3「数据权利」的参照）：

| 组成 | 角色 | 许可证 |
|---|---|---|
| `besavager` | Savager Workroom Development Toolkit，共享库 | LGPL-2.0 |
| `BeCJK` 主程序 | 编译为 Haiku/BeOS 的 input_server add-on | GPL-2.0 |
| `dicts` | 多个字典模块，运行时可加载 | — |

### 2.2 实现特点（架构层）

- **字典作可加载模块**：主 add-on 与词库解耦，词库覆盖拼音（简/繁/GBK）、双拼、五笔、自然码、仓颉、注音，外加韩文、日文假名。
  → 对照本项目 `dat_source` 抽象：词库与引擎分离是平台通行的好设计。
- 构建系统用 scons：源码目录 `scons -Q` 编译，`scons -Q /boot/system/` 安装，`scons -c /boot/system/` 卸载。
- 短板（社区共识）：词库停留在 2002 年、无云候选、无长句智能、候选窗样式原始。Haiku 社区 2025 年仍在呼吁"需要比 BeCJK 更好的输入法"。
  仓库里有 `libpinyin`/`libchewing`/`libcangjie`/`libhangul` 等引擎库，但只有库、没有前端——"备好了发动机没给车"。
  → 这正是 RosPinyin 的机会窗口：把本项目已有的引擎契约接到 Haiku 前端。

### 2.3 安装布局（三处产物）

| 产物 | 安装位置 |
|---|---|
| add-on | `/boot/system/add-ons/input_server/methods/BeCJK` |
| 共享库 | `/boot/system/lib/libbesavager.so` |
| 词库 | `/boot/system/data/BeCJK/dicts/` |

用户侧操作：`pkgman install becjk` → 重启 input_server → **Alt+Space** 切换 → Deskbar 键盘图标选拼音/五笔。
另需中文字体：`pkgman install noto_sans_cjk`（或更轻的 `wqy_microhei` / `wqy_zenhei`），否则汉字显示方框。
→ A5 验收单必须写明字体依赖（否则会被误判为输入法 bug）。

### 2.4 入库路径：HaikuPorts 官方 recipe

这是**本项目若走官方路线要照抄的范式**。配方位于 `haikuports/haikuports` 仓库的 `app-i18n/becjk/becjk-1.0.1.recipe`，关键字段如下（只列配置字段与取值，不涉及实现代码）：

| 字段 | 取值 / 作用 |
|---|---|
| `SUMMARY` / `DESCRIPTION` / `HOMEPAGE` | 包元数据 |
| `COPYRIGHT` / `LICENSE` | `2001-2002 Anthony Lee` / `GNU LGPL v2`（与上表 GPL-2 主程序并列声明，按子包拆分） |
| `REVISION` | `6`（同版本重建递增） |
| `srcGitRev` + `SOURCE_URI` + `CHECKSUM_SHA256` | **固定 commit + sha256**，保证可复现；官方规范禁用会变内容的 "latest" URL |
| `SOURCE_DIR` | `BeCJK-$srcGitRev` |
| `ARCHITECTURES` | `all` |
| `PROVIDES` | `BeCJK`、`addon:BeCJK`、`lib:libbesavager` —— **typed resolvable**（`addon:` / `lib:` 前缀声明类型） |
| `REQUIRES` | `haiku` |
| `BUILD_REQUIRES` | `haiku_devel` |
| `BUILD_PREREQUIRES` | `cmd:g++`、`cmd:scons` |
| `BUILD()` / `INSTALL()` | 编译；建目录后把三类产物拷入标准目录变量（见下） |

**标准目录变量**（禁止硬编码 `/boot/system`）：
`$libDir` → `/boot/system/lib`、`$dataDir` → `/boot/system/data`、`$addOnsDir` → `/boot/system/add-ons`。

**入库机制**：recipe 由 `haikuporter` 工具解释，拉取源码→打补丁→构建→打包成 `.hpkg`；提交到 HaikuPorts 后由 buildbot 自动构建，最终经 HaikuDepot（GUI）与 `pkgman`（命令行）分发。贡献方式是向 haikuports 提 PR 接受社区 review。

---

## 3. 参照二：海酷拼音（形态镜像 + 自发布路线）

### 3.1 为什么它是最有价值的参照

海酷拼音的定位与 RosPinyin **高度同构**：**一套引擎，三个平台各有原生界面**——

| 平台 | 原生前端 | 交付物 |
|---|---|---|
| macOS | InputMethodKit 输入法 | `.pkg` / `.dmg`（Apple 签名公证） |
| Linux | IBus 引擎 / Fcitx5 插件 | `.deb` / `.spec` / `PKGBUILD` |
| **Haiku** | **input_server 插件** | **`.hpkg`**（x86_64 / arm64） |

这几乎就是 `HAIKU-IME-PLAN.md` 里 RosPinyin「框架中立核心 + 各平台前端」的翻版。它证明了这条路走得通，也暴露了要用 hpkg 交付。

### 3.2 实现特点（架构层）

- Haiku 端是 input_server add-on，**支持 inline 模式**：在 BTextView、Terminal、Temino 中直接把拼音显示在文字中；不支持的控件则直接送出文字。
- 有 Deskbar 菜单 + 设置窗，设置与学到的词存 `~/config/settings/HaikuPinyin/`，`user.dict` 为纯文本。
- 能力面（可作为 RosPinyin A3/A5 的功能清单参照）：整句输入、简拼、词频自学习、简繁输出、模糊音、v 模式、候选窗鼠标/翻页、Ctrl+Delete 删词。
- **架构限制**：仅 64 位 Haiku（arm64 / x86_64）；32 位 gcc2 的 input_server 无法加载。
- 字体依赖：需 Noto Sans CJK，表情符再加 Noto Emoji；app_server 会自动改用这两套字体。
- 许可证：GPL-3.0；数据分层引用 rime-ice（GPL-3.0）、OpenCC（Apache-2.0）、libpinyin 词对（GPL-3.0 / 部分 Apache-2.0）、rime-double-pinyin（LGPL-3.0）。
  → 与本项目 A5-3「随包附 LICENSE/NOTICE、明确码表来源与许可」的思路一致，可借鉴其**分层声明**写法。

### 3.3 安装布局与装机流程

| 方式 | 做法 | 落点 |
|---|---|---|
| 发布包 | 下载 `.hpkg` 到 `~/config/packages`，执行 `haiku_pinyin_restart` 重启 input_server | 用户包目录 |
| 源码构建 | `make install` | `~/config/non-packaged` |
| 打包 | `haiku/package.sh` 生成 `.hpkg` | 可分发安装包 |

注意：`.hpkg` 本身**无法内嵌签名**，发布时附 `SHA256SUMS` + GPG 签名 `SHA256SUMS.asc`，用户按指纹校验。
→ 这对本项目 A5 的发布流程是直接提醒：hpkg 交付要配套**签名校验说明**。

### 3.4 入库路径：自发布（未走 HaikuPorts）

海酷拼音**没有进 HaikuPorts**，而是自己托管 Release + 签名校验清单。与 BeCJK 形成鲜明对照：

| 维度 | BeCJK（官方入库） | 海酷拼音（自发布） |
|---|---|---|
| 分发渠道 | HaikuDepot / `pkgman` | GitHub Releases + 用户手动放 `~/config/packages` |
| 审核 | 社区 PR review + buildbot | 无，作者自签 |
| 更新 | 包管理器统一升级 | 用户手动下载新 hpkg |
| 信任链 | 仓库签名 | 发布者 GPG 签名 + 校验清单 |
| 速度 | 慢（需审核） | 快（随时发） |

---

## 4. 对 RosPinyin 的直接启示（喂给 A2–A5）

把参照情报翻译成待办，逐条可落到计划里：

### 4.1 安装布局（A5-2 修正输入）
- add-on 安装同时支持**系统级** `input_server/methods/` 与**用户级** `~/config/non-packaged/add-ons/input_server/methods/`（后者便于开发/卸载救援）。
- `.dat` 与词库分离到 `~/config/data/rospinyin/`（对齐 BeCJK 的 `dataDir` 分层、海酷的 settings 分层）。
- 装机与卸载后**必须重启 input_server**（`launch_roster restart input_server` 或自带脚本），写入操作步骤——这是 M8 P13 卸载救援文档的 Haiku 侧内容。

### 4.2 入库路径（A5 双轨建议）
- **轨道 A（先走，快）**：自发布 `.hpkg` + 签名校验清单，验证装机体验。参照海酷拼音的 `haiku/package.sh` 与 `~/config/packages` 布局。
- **轨道 B（成熟后）**：向 HaikuPorts 提交 recipe，路径 `app-i18n/rospinyin/rospinyin-<ver>.recipe`。
  - 固定 `srcGitRev` + `CHECKSUM_SHA256`，禁用 "latest" URL。
  - `PROVIDES` 用 typed resolvable：`rospinyin`、`addon:rospinyin`、`lib:...`（若拆库）。
  - `REQUIRES=haiku`、`BUILD_REQUIRES=haiku_devel`、`BUILD_PREREQUIRES` 列 `cmd:*`。
  - `INSTALL()` 只用 `$libDir`/`$dataDir`/`$addOnsDir`，禁硬编码 `/boot/system`。
  - 提前预留 `REVISION` 字段供同版本重建递增。

### 4.3 功能与验证（A2/A3/A5 输入）
- **inline 模式是可行且被验证的**（海酷在 BTextView/Terminal 做到），`be:clause_start/end` 映射得到双重印证。
- **字体依赖写进验收单**（A5-4）：需 Noto Sans CJK / wqy，否则汉字方框——避免误报缺陷。
- **架构矩阵**：Haiku 端只承诺 64 位（x86_64 / arm64），32 位 gcc2 不承诺；对齐 `presets/haiku-*.cmake` 已有两个 target。
- **数据许可分层**（A5-3）：参照海酷的分层声明，把码表来源、词库许可逐项列明。

### 4.4 机会窗口
BeCJK 词库老旧、社区缺好输入法、引擎库（libpinyin 等）"有库无前端"——RosPinyin 把成熟引擎契约接到 Haiku 前端，正好填补这个空档。这是推动 Haiku 支线的现实理由，不止是技术练习。

---

## 5. 来源清单

**BeCJK**
- 源码仓库：https://github.com/HaikuArchives/BeCJK （含 Readme.md：组成/构建/安装/卸载/许可证）
- HaikuPorts 配方：https://github.com/haikuports/haikuports/blob/master/app-i18n/becjk/becjk-1.0.1.recipe
- Repology 收录：https://repology.org/project/becjk/information
- 归档包：https://archive.org/details/becjk-1.0.1-3-x86_64

**海酷拼音**
- 仓库与简体中文说明：https://github.com/bluevisor/haiku-pinyin （`README.zh-CN.md`；本文读 `README.zh-TW.md`）

**Haiku 官方机制**
- The Input Server：https://www.haiku-os.org/legacy-docs/bebook/TheInputServer_Introduction.html
- BInputServerMethod：http://haiku-os.org/legacy-docs/bebook/BInputServerMethod.html
- Input Method Events：https://api.haiku.nz/kits/input/introduction.html
- 中文实践综述（含 opcode 四态、inline/bottom-line、词库清单）：https://yuyingba.com/index.php/archives/Haiku.html

**HaikuPorts 入库规范**
- Wiki 首页：https://github.com/haikuports/haikuports/wiki
- 构建工具与流程：https://www.haiku-os.org/blog/humdinger/2017-02-22_building_packages_with_haikuporter/
- 配方编写指南（可复现、typed resolvables、目录变量、生命周期测试）：https://danielcosenza.com/posts/hk-howto-create-hpkg

> 本文只做架构与路径分析，不含任何第三方实现代码。具体 API 签名以 Haiku Book 官方文档为准。
