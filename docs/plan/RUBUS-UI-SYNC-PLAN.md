# 悬钩子（rubus / RosXingMa）UI 同步计划

> 基线：pipa 侧 HEAD `67058fa`（2026-12-04，`feat(ui): sync M6/P9 rework snapshot (untested)`）。
> 口径：用户所称 “rufus” 即本仓库的 **rubus / 悬钩子 / RosXingMa** 产品线，代码在 `xingma/`。
> 定位：**执行计划**，不是已完成记录。实施前须经 owner 对 §5 的 S0 裁决门确认。
> 纪律：助手只做构建、静态检查、文档与只读抓图；guest 内键鼠操作一律由 owner/协作者手工执行。

## 0. 执行摘要

这次同步不是把 pipa 的 UI 文件复制一份，而是补上三件事：

1. **装配层欠账**：M6/P9 的主体已经落在共享 `framework/`，但 `xingma/CMakeLists.txt` 仍按旧版框架文件清单编译 rubus 的 `.ime`。工具条按钮窗、软键盘、设置对话框、设置值对象、Win32 `Port` 实现都没有进入 rubus 产物；`ShapeScheme` 也没有实现 M6 新增的 `settings()` / 两个 toggle / `accent_rgb()`。
2. **残余产品耦合**：共享 UI 里仍有 `L"RosPinyinSoftKey"`、`L"RosPinyinSettingsDlg"`、`"RosPinyin 设置"`、`C:\rospinyin-trace.log`，以及 8 个拼音专属的“待排期”占位项。两个 IME 同进程时窗口类名会撞车；直接复用会把拼音的假开关带进形码设置框。
3. **非 Win32 预适配**：A0/A0.5、`ui_backend.hpp`、`Settings`/`SettingsUi`、`UiState` 和 `haiku-x86_64` preset 已就位，但 `UiBackend` 只有测试里的假实现，没有 Win32 后端，也没有 Haiku 平台源码。第二前端的“窄接口”还差最后一截接线。

**总判定**：主体可复用，缺口集中在“装配 + 参数化 + 后端实现”，**不需要重写窗口层**。但 `67058fa` 是未实机验收快照（R23 包未上 6081/6082，dev-loop S2 停在 rev 13），因此本计划把“验收通过”设为 S3 门，而不是默认前提。

## 1. 基线与差距（逐项核对）

| 项 | pipa 侧现状（HEAD） | rubus 侧现状 | 判定 |
|---|---|---|---|
| 共享核心 | `framework/src/` 含 `settings.cpp`、`settings_ui.cpp`、`ui_backend` 契约、`toolbar_text`、`character_width`、`key_route`、`host_key` | `xingma/CMakeLists.txt` 的 `imfw-engine-xm` 只列 9 个 TU，**漏 `settings.cpp` / `settings_ui.cpp`** | 装配欠账 |
| Win32 UI | `framework/platform/win32/CMakeLists.txt` 列 9 个 TU（`toolbar_window.cpp`、`soft_keyboard.cpp`、`settings_dialog*.cpp` 等） | `imfw-win32-ui-xm` 只列 5 个 TU，止于 `toolbar.cpp`；`imfw-win32-imm32-xm` 漏 `port_win32.cpp` | 装配欠账 |
| 编译宏 | `framework/CMakeLists.txt` 定义 `IMFW_HAS_WIN32_UI`，避免 `edit_settings()` 双定义 | rubus 独立工程**未定义该宏**，补 `settings_ui.cpp` 后会出现符号冲突 | 必须同步 |
| Scheme 契约 | `PinyinScheme` 实现 `settings()`、`toggle_punctuation_mode()`、`toggle_character_width()`、`accent_rgb()`，并打开 `configure()` | `ShapeScheme` 仅实现身份/键策略/标点/引擎/`reload_data()`；`configure()` 仍 `return false`，其余走核心默认值 | 契约欠账 |
| 工具条 | 7 枚纯图标、状态即图标、`ToolbarState::icon_active()`、OS 原生拖动、位置记忆、⌨ 右键 25 页菜单 | rubus 产物只含旧文本工具条；形码已有 `[快]/[全]` 分级需求（FR-1~FR-6），Sentence 图标对形码无意义 | 需能力开关 |
| 软键盘 | 25 页（R23）、5×5 中文短名页签、`soft_keyboard_data.hpp` 62 KB、实体键联动、`UiSoftKeySymbol()` 直发 | 完全没有；数据表在 Win32 UI 层，无 OS 头、主机可测 | 可直接复用，但 R21/R23 未冻结 |
| 设置 | `imfw::Settings` 值对象 + serialize/deserialize；对话框 5 个真实项；R4/R11 去重；拼音专属存储 `rospinyin-settings.dat` | 无统一设置值对象；`rosxingma-config.exe` 只管码表，与 IME 属性入口未合流 | 需抽象存储缝 |
| 非 Win32 | A0.5 已把 4 个窗口类名改为默认 `nullptr`；`check_core` 10/10；`haiku-x86_64` preset 已存在 | `ShapeScheme` 仍实现 IMM32 类名（合法但非必需）；无 rubus 侧 Windows-free Scheme 测试 | 预适配可低成本完成 |
| 质量基线 | ctest 32/32 ×2、check_m1 130/130、check_core 10/10、check_docs 7/7、check_icons 29/29、seams 未越界、Win32 语法桩 0 error、交叉构建绿 | CI `xingma-build` 能构建+PE 导入检查，但未跑新框架测试/契约检查 | 门禁需扩面 |
| 验收状态 | **R23 包未测**（6081/6082 无实机结论）；S2 rev13 pending；无 tag、无 release | 无 | 不得当作已验收能力同步 |

## 2. 工作包 A：可复用内容的抽象化

### A1 三分类：直接复用 / 参数化复用 / 平台专属

| 分类 | 内容 | 处置 |
|---|---|---|
| **直接复用**（核心，零改动） | `imfw::Settings` 与序列化、`PageKeys`/`CandidateLayout`、`character_width.hpp` 的 `apply_character_width()`、`punctuation.hpp` 共享标点表、`toolbar_text`、`UiState`/`UiBackend` 契约、`emit_text`、`to_utf16_units`、`candidate_pager`、`key_route`/`host_key` | rubus 只链接；宿主测试同样覆盖 |
| **参数化复用**（需新缝） | `toolbar_window.*`、`soft_keyboard.*`、`settings_dialog.*`、设置持久化 | 由 Scheme/装配提供品牌色、窗口类名、标题、产品数据文件标识、能力开关；**不得复制 TU 到 `xingma/`** |
| **平台专属**（留在 Win32 层） | `soft_keyboard_data.hpp`（25 页中文符号集）、`toolbar_state.hpp`（7 图标映射）、`ui_icon_raster.hpp`、GDI 绘制/命中/停泊、注册表路径 | 沿用 A0-3 的判据：它们是 Win32 呈现契约，不是每个前端都要实现的 Scheme 契约 |

### A2 新增两条窄缝（抽象化的关键）

1. **设置存储缝**：把 pipa 现在“核心值对象 + `pinyin/` 编排 + `pinyin/host/` Win32 文件后端”的模式推广为框架契约。
   - 核心保留 `Settings` 与 `load_settings()/save_settings()` 编排；新增纯接口 `SettingsStore`（`load_blob()/save_blob()` 或等价），核心提供弱符号的内存 stub 供宿主测试。
   - Win32 后端按产品各写一份：`pinyin/host/settings_store_win.cpp` → `rospinyin-settings.dat`，`xingma/host/settings_store_win.cpp` → `roxingma-settings.dat`；路径经 `Port::system_data_dir()` 取得，**不硬编码 `GetSystemDirectoryW`**。
   - 原子写（临时文件 + `MoveFileExW`）、损坏/超大 blob 逐字段回退默认值、4 MB 上限，沿用 pipa 已有语义。
   - 禁止把 `pinyin/src/settings_store.cpp` 原样复制进 `xingma/`；那会让两个产品的设置策略各自漂移。

2. **品牌/标识缝**：在 `imfw::Scheme` 上加可选读取（默认 `nullptr`/空，符合 A0.5 的非强制风格）：
   - `soft_keyboard_class()`、`settings_dialog_class()`：供 Win32 装配注册窗口类；**Win32 侧加非空断言**，非 Win32 前端不必实现；
   - `settings_title()`、`settings_file_stem()`：设置框标题与数据文件名，默认取 Scheme 标识；
   - `capabilities()`（或等价位集）：至少 `sentence`、`soft_keyboard` 两项，默认保持 pipa 行为，rubus 关闭 `sentence`。
   - `accent_rgb()` 已有：pipa `#B80259`，rubus `#7C17DF`，核心默认 0 = 中性色，不得回退到玫红。

### A3 工具条与图标语义

- 7 枚图标（Open / Width / Punctuation / Glyph / Sentence / Settings / Keyboard）与 `ToolbarState::icon_active()` **原样复用**；按钮只上报 `ToolbarAction`，状态改动仍走 `host_key`/`Win32Host` 单一路径。
- `Sentence` 对形码无对应引擎开关（M5 是拼音整句解码）：用 A2 的 `capabilities()` 隐藏或置灰，**不做假按钮**；这与设置框里 8 个禁用占位项的处理原则一致——占位可以显示，但不能伪装成有效功能。
- `Glyph` 对 rubus 有真实语义：`glyph-tier/FR-1~FR-6` 已把 `[快]/[全]` 做成 `Candidate::glyph_visible` + 会话级布尔，按钮应接到现有 `host.toggle_glyph_mode()`，不需要形码侧再造开关。
- 拖动（R18/R19）、⌨ 右键 25 页菜单、状态→图标映射全部继承；位置记忆的注册表键前缀按产品隔离（建议 `RosXingMa\Status\`，与 pipa `RosPinyin\Status\` 及 M5 `RosPinyin\Learning\` 分开）。

### A4 软键盘

- 复用 `soft_keyboard_data.hpp` 与 `SoftKeyboardWindow`：25 页、5×5 页签、48 可打印槽位 + 功能槽位、一键双符号、实体键镜像/大小写联动、`symbol_for_vk()`。
- 分页表数据只有 Win32 一个消费者，**不下沉到 `include/imfw/`**；rubus 直接链接同一份头，不另建中文符号表。
- ⚠️ R21（owner 说“另一个 agent 正在整理正确对应表”）与 R23（25 页布局未实机验收）尚无冻结结论。计划按“先接线、后冻结”：S3 之前不得把当前页/槽位映射写进跨产品契约或发版说明；若 owner 给出新表，只改这一份头，两侧同时受益。

### A5 设置界面与入口合流

- 对话框 5 个真实偏好项（`candidate_count`、`page_keys`、`candidate_layout`、`ui_font_size`、`candidate_color`）由核心 `Settings` 驱动，**原样复用**；R4/R11 去重规则（不再出现全角/整句/中英标点控件）同样适用。
- 8 个“待排期”占位项当前文本是拼音专属（双拼、u/v 模式、自定义短语、简繁、导入导出词库、拼音纠错、模糊音）。把占位清单改为参数化数据（Scheme 提供或对话框构造参数），rubus 用形码语义的占位或空列表。
- `ShapeScheme::configure()` 从 `false` 改为：调 `imfw::edit_settings()` 编辑统一 `Settings` → 成功后框架自动 `reload_data()` + 重建会话；并保留“码表管理…”入口拉起既有 `rosxingma-config.exe`。**一个产品只保留一个设置真值源**，避免 `rosxingma-config.exe` 与 IME 设置框互相覆盖。
- 窗口类名/标题参数化后可消除 `RosPinyinSettingsDlg` / `"RosPinyin 设置"` 的双 IME 冲突。

## 3. 工作包 B：框架层最新改动同步

### B1 CMake 清单对齐（`xingma/CMakeLists.txt`）

| 目标 | 现状 | 需补 |
|---|---|---|
| `imfw-engine-xm` | 9 个 TU | `../framework/src/settings.cpp`、`../framework/src/settings_ui.cpp`；`target_compile_definitions(... IMFW_HAS_WIN32_UI)`（与 `framework/CMakeLists.txt` 同条件） |
| `imfw-win32-imm32-xm` | 7 个 TU | `../framework/platform/win32/port_win32.cpp` |
| `imfw-win32-ui-xm` | 5 个 TU | `toolbar_window.cpp`、`soft_keyboard.cpp`、`settings_dialog.cpp`、`settings_dialog_win.cpp` |
| include path | UI 库只暴露 `ui/`，imm32 私有 | 保持现有双向 STATIC 依赖环；新增文件沿用相对路径引用，不修改 `framework/` 源文件 |
| 链接 | `rosxingma-ime` 已用 `--whole-archive` 包 imm32 | 不变；确认新 UI TU 不引入 `std::mutex`/`libwinpthread`，PE 导入断言仍绿 |

### B2 `ShapeScheme` 契约对齐

需新增/改写（全部在 `xingma/` 内，框架头文件只读）：

- `imfw::Settings settings() const override`：从 rubus 设置存储读快照；
- `bool toggle_punctuation_mode() const override`、`bool toggle_character_width() const override`：写回设置快照，返回新值；`fullwidth` 按 R20 是**会话级**，不持久化，按钮只翻 `ImeSessionState::fullwidth`；
- `std::uint32_t accent_rgb() const noexcept override` → `0x007C17DF`；
- `configure(void*)` 接 A5 的统一设置；
- A2 的新标识/能力方法（S0 裁决后落地）；
- 保留 IMM32 四个窗口类名与 `fits_ime_class` 的 15 字符 `static_assert`：Win32 装配仍需要，A0.5 只让它们变成可选，不要求删掉。

### B3 策略复用路径（不要重写）

- 全/半角：核心 `host_key.cpp` 已用 `scheme.input_char(vk)` 解析字母（`event.ch` 对 A–Z 为 0），再经 `apply_character_width()` 覆盖所有 ASCII。rubus 的 `input_char()` 只认码表字母表，需确认全角态下形码字母仍能正确解析；这是形码侧唯一需要写的策略适配，**不要复制拼音的 `character_width` 逻辑**。
- 标点：`ShapeScheme::punctuation()` 已转发 `imfw::fullwidth_punctuation()`，与独立 `force_english_punctuation` 开关天然兼容，无需新增表。
- 整句：`sentence_enabled()` 默认 true、`toggle_sentence_mode()` 默认 no-op 对形码成立；配合 A3 的能力开关隐藏按钮即可。
- 软键盘上屏：`UiSoftKeySymbol()` → `to_utf16_units()` → `WM_IME_CHAR`，形码与拼音共用，不需要 `GCS_RESULTSTR`。

### B4 测试与门禁扩面

- 宿主侧沿用两套 ctest 配置（当前各 32/32）；新增 rubus Scheme 的 Windows-free 契约测试（设置默认值、toggle 不越权、能力位、`accent_rgb`），并入 `tests/CMakeLists.txt`。
- `tools/check_core.py`（当前 10/10）与 `tools/check_m1.py`（130/130）覆盖核心/Win32；`tools/seams.py` 的 engine / scheme-policy / UI 缝上限不得因形码接线而抬高，抬高必须写明理由。
- CI `xingma-build` job 增：语法桩（若 rubus TU 进入 Win32 构建）、`check_core`、新 Scheme 契约测试、PE 导入表复核；两条发布 job 的 tag↔版本头门禁保持不变。
- **文档漂移修正**：`docs/plan/UI-ICON-REQUIREMENTS.md` 正文仍写 13 页软键盘，而实现已是 25 页 5×5；`docs/plan/PLATFORM-ABSTRACTION-PLAN.md` 写顶层 `platform/haiku/`，owner 2026-12-01 裁决为 `framework/platform/haiku/`；旧评估里的 check_core 8/8、check_m1 119/120 基线亦需标注为历史值。

## 4. 工作包 C：非类 Windows 平台预适配

| # | 动作 | 边界/理由 |
|---|---|---|
| C1 | rubus Scheme 不依赖 `Scheme` 四个窗口类名的纯虚性；新增标识方法全部可选、Win32 侧断言非空 | A0.5 已落地（`check_core` 有 2 项断言），形码不得回退该契约 |
| C2 | 实现 `Win32UiBackend`（包装现有 `Ui*`），让 `ime_ui.cpp` 的桥接通过 `UiBackend` 调用；`tests/ui_backend_test.cpp` 的 RecordingBackend 继续作跨平台假实现 | A3-2 的最后一截：目前只有接口和测试假实现，没有生产后端 |
| C3 | 设置/数据路径统一经 `Port::system_data_dir()` + 产品文件标识 | Haiku 侧可直接复用核心值对象与 blob 序列化，只换文件后端 |
| C4 | 先做“核心 + 两个 Scheme 的 Windows-free 编译/测试 + Haiku 交叉语法编译”，再谈 A1 空 add-on | `haiku-x86_64` preset 已存在；按 HAIKU-IME-PLAN，A1 空探针不链接 `imfw-engine`、`port()` 单定义由 `port_haiku.cpp` 提供 |
| C5 | 多会话隔离：所有 UI 状态放 `UiRuntime`/`UiFeedback`/per-HIMC context；禁止新增全局单例或 `std::mutex` | Haiku `input_server` 单进程服务所有应用；A-P1-8 / `check_core` 守着这条 |
| C6 | 不冻结 `Frontend` C ABI、不做引擎进程隔离、不把 GDI 层重写成平台无关 | 计划 §6 明令禁止；第二前端只是编译期实现，不是外部插件需求 |

## 5. 分阶段实施与门禁

| 阶段 | 交付 | 出口门禁 | 需 owner 裁决 |
|---|---|---|---|
| **S0 契约门** | 本文确认；冻结 A2 的新缝签名与能力位 | 无代码改动；三题裁决落文档 | ① rubus 是否隐藏 Sentence 图标（建议隐藏）；② 设置框占位清单用形码语义还是空列表（建议空列表）；③ 设置存储缝选“框架 `SettingsStore`”还是“两产品各写薄封装”（建议前者） |
| **S1 装配同步** | B1 CMake 清单、B2 Scheme 契约、rubus 设置存储后端 | 两套 ctest、`check_core`/`check_m1`/`check_docs`/`check_icons`、`seams.py` 全绿；Win32 交叉构建与 PE 导入检查绿；`rosxingma.ime` 可启动 | 无（纯工程同步） |
| **S2 抽象收口** | A2/A3/A5 参数化；C2 Win32UiBackend；文档漂移修正 | 两个 IME 同进程窗口类名不冲突；设置框无拼音专属假开关；`ui_backend` 有生产实现；`check_core` 不退化 | R21 正确键位表是否到位；到位则同轮更新 `soft_keyboard_data.hpp` |
| **S3 双产品验收** | pipa 与 rubus 的工具条/软键盘/设置操作单 | 6081（nightly）为主、6082（stable）只读回归；owner 手工键鼠、助手只读抓图；R23 未测包先补验收结论 | 验收排期与包版本（以 R23 为准还是等下一包） |
| **S4 非 Win32 预适配** | 核心+rubus Scheme Windows-free 编译、Haiku 交叉语法、A1 空 add-on 骨架、文档登记 | 双平台语法/构建绿；Win32 基线每阶段回归一次；不引入 ABI 冻结 | Haiku 真机环境是否可用（缺环境时用宿主侧推进，不卡关键路径） |

## 6. 风险登记

| 风险 | 影响 | 缓解 |
|---|---|---|
| R23 快照未实机验收 | 同步进去的按钮/页签/键位可能有待修缺陷 | S0 明确“同步的是代码不是验收结论”；S3 前不冻结页表、不发版 |
| R21 软键盘映射表待 owner 提供 | 25 页符号可能整体重做 | 单点数据头 `soft_keyboard_data.hpp`，不复制到 rubus；替换时两侧同时生效 |
| 窗口类名/标题硬编码 pipa | 双 IME 同进程注册冲突、设置框标题错误 | A2 参数化 + Win32 非空断言；`check_m1` 增断言防止回退 |
| 设置入口双头 | `rosxingma-config.exe` 与 IME 设置框覆盖彼此 | A5 明确一个真值源，工具只管码表 |
| 补 TU 后 `edit_settings()` 双定义 / 链接失败 | S1 构建红 | 与框架同条件定义 `IMFW_HAS_WIN32_UI`；先做一次完整交叉构建再谈 UI 行为 |
| 位置/状态注册表前缀混用 | 跨产品覆盖用户偏好 | 按产品隔离前缀，写入前在 S0 定名 |
| 文档基线停留在旧数字 | 门禁判读误用 | B4 同轮更新文档并登记 `docs/README.md` 索引 |

## 7. 明确不做

- 不把 `framework/platform/win32/ui/` 全量重写成平台无关（评审 G-B 已判：需要的是窄接口，不是大重写）。
- 不在 `xingma/` 复制 pipa 的 UI 源码或设置存储实现；rubus 只写 Scheme、产品标识与设置后端。
- 不把 25 页软键盘表、`toolbar_state.hpp` 下沉到 `include/imfw/`（唯一消费者是 Win32 UI）。
- 不冻结 `Frontend` C ABI、不做 G2 引擎进程隔离、不做 Haiku 全功能实现。
- 不做键鼠注入；guest 内操作由 owner/协作者手工执行。
- 不在 S3 验收通过前打 rubus tag / 发 release。

## 8. 验收口径（DoD）

1. `rosxingma.ime` 产物包含工具条按钮窗、25 页软键盘、统一设置对话框；7 枚图标状态与 `ToolbarState` 一致，Sentence 按裁决隐藏或置灰。
2. 形码设置框只出现核心 5 项，无拼音专属假开关；`configure()` 打开的是统一 `Settings`，码表管理仍走 `rosxingma-config.exe`。
3. 全/半角、中/英标点、快/全三套开关互不联动；英文态全角覆盖字母、数字、符号；形码字母表在宽化路径里正确解析。
4. 软键盘 25 页页签、一键双符号、系统标题栏、物理键联动、`UiSoftKeySymbol()` 上屏全部可用；页表以 owner 最新对应表为准。
5. 两个 IME 同进程无窗口类名冲突，无新增全局状态，`check_core`/`check_m1`/`ctest`/`check_icons`/`check_docs`/`seams` 全绿，Win32 PE 导入表仍兼容 ReactOS 0.4.16。
6. 6081/6082 实机操作单由 owner 手工执行后判读；未验收项在发布说明中显式标注，不得借用 pipa 的通过结论。

## 9. 依据

- `67058fa` 提交说明与 `framework/`、`pinyin/`、`ime/`、`tests/` 工作树现状
- [TOOLBAR-P9-READINESS-ASSESSMENT.md](../reviews/TOOLBAR-P9-READINESS-ASSESSMENT.md)（§7 分层、§8 落码纪律）
- [UI-ICON-REQUIREMENTS.md](UI-ICON-REQUIREMENTS.md)（R1–R23 裁定）
- [PLATFORM-ABSTRACTION-PLAN.md](PLATFORM-ABSTRACTION-PLAN.md) 与 [HAIKU-IME-PLAN.md](HAIKU-IME-PLAN.md)（A0/A0.5/A1–A5）
- [framework/README.md](../../framework/README.md)、`framework/platform/win32/CMakeLists.txt`、`xingma/CMakeLists.txt`、`xingma/src/shape_scheme.cpp`
- `xingma/docs/glyph-tier/FRAMEWORK-REQ.md`（FR-1~FR-6 的 `[快]/[全]` 既有语义）
