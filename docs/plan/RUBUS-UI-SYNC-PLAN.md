# 悬钩子（rubus / RosXingMa）UI 同步计划

> 基线：pipa 侧 `1f0d762`（2026-12-06，`feat(ui): complete M6 soft-keyboard U6 rework and verification`，含双机验收记录）；仓库 HEAD `b61810e`（验收文档补记）。`67058fa` 是此前的未测试同步快照，已被 U6 验收取代。
> 口径：用户所称 “rufus” 即本仓库的 **rubus / 悬钩子 / RosXingMa** 产品线，代码在 `xingma/`。
> 定位：**执行计划 + 实施记录**。S0 三题已由 owner 于 2026-12-06 裁决（见 §10）；
> S1 装配与 S2 的参数化收口已落码；**pipa M6 已于 2026-12-06 完成 6081/6082 双机验收**（见 §10.5），rubus 侧 S3 实机验收仍待执行。
> 纪律：助手只做构建、静态检查、文档与只读抓图；guest 内键鼠操作一律由 owner/协作者手工执行。M6 验收由 AI 经 QMP 注入完成（owner 已确认、186 张截图归档），其效力边界见 §10.5。

## 0. 执行摘要

这次同步不是把 pipa 的 UI 文件复制一份，而是补上三件事：

1. **装配层欠账**：M6/P9 的主体已经落在共享 `framework/`，但 `xingma/CMakeLists.txt` 仍按旧版框架文件清单编译 rubus 的 `.ime`。工具条按钮窗、软键盘、设置对话框、设置值对象、Win32 `Port` 实现都没有进入 rubus 产物；`ShapeScheme` 也没有实现 M6 新增的 `settings()` / 两个 toggle / `accent_rgb()`。
2. **残余产品耦合**：共享 UI 里仍有 `L"RosPinyinSoftKey"`、`L"RosPinyinSettingsDlg"`、`"RosPinyin 设置"`、`C:\rospinyin-trace.log`，以及 8 个拼音专属的“待排期”占位项。两个 IME 同进程时窗口类名会撞车；直接复用会把拼音的假开关带进形码设置框。
3. **非 Win32 预适配**：A0/A0.5、`ui_backend.hpp`、`Settings`/`SettingsUi`、`UiState` 和 `haiku-x86_64` preset 已就位，但 `UiBackend` 只有测试里的假实现，没有 Win32 后端，也没有 Haiku 平台源码。第二前端的“窄接口”还差最后一截接线。

**总判定**：主体可复用，缺口集中在“装配 + 参数化 + 后端实现”，**不需要重写窗口层**。pipa 侧 M6/U6 包已于 2026-12-06 完成 6081/6082 双机验收（§10.5），R23 键面在 6082 抽查 16/16 通过，DEF-008 的字母映射修复得到实机确认；但**通过结论只覆盖 pipa**，rubus 装配仍须独立走 S3 门，不得借用。

## 1. 基线与差距（逐项核对）

| 项 | pipa 侧现状（HEAD） | rubus 侧现状 | 判定 |
|---|---|---|---|
| 共享核心 | `framework/src/` 含 `settings.cpp`、`settings_ui.cpp`、`ui_backend` 契约、`toolbar_text`、`character_width`、`key_route`、`host_key` | `xingma/CMakeLists.txt` 的 `imfw-engine-xm` 只列 9 个 TU，**漏 `settings.cpp` / `settings_ui.cpp`** | 装配欠账 |
| Win32 UI | `framework/platform/win32/CMakeLists.txt` 列 9 个 TU（`toolbar_window.cpp`、`soft_keyboard.cpp`、`settings_dialog*.cpp` 等） | `imfw-win32-ui-xm` 只列 5 个 TU，止于 `toolbar.cpp`；`imfw-win32-imm32-xm` 漏 `port_win32.cpp` | 装配欠账 |
| 编译宏 | `framework/CMakeLists.txt` 定义 `IMFW_HAS_WIN32_UI`，避免 `edit_settings()` 双定义 | rubus 独立工程**未定义该宏**，补 `settings_ui.cpp` 后会出现符号冲突 | 必须同步 |
| Scheme 契约 | `PinyinScheme` 实现 `settings()`、`toggle_punctuation_mode()`、`toggle_character_width()`、`accent_rgb()`，并打开 `configure()` | `ShapeScheme` 仅实现身份/键策略/标点/引擎/`reload_data()`；`configure()` 仍 `return false`，其余走核心默认值 | 契约欠账 |
| 工具条 | 7 枚纯图标、状态即图标、`ToolbarState::icon_active()`、OS 原生拖动、位置记忆、⌨ 右键 25 页菜单 | rubus 产物只含旧文本工具条；形码已有 `[快]/[全]` 分级需求（FR-1~FR-6），Sentence 图标对形码无意义 | 需能力开关 |
| 软键盘 | 25 页（R23）、两排 9 格中文短名页签 +「其他」下拉 8 页（R22/U6）、实体键联动、`UiSoftKeySymbol()` 直发 | 完全没有；数据表在 Win32 UI 层，无 OS 头、主机可测 | 可直接复用；pipa 侧已实机验收，R21 由 R23 数据重做覆盖 |
| 设置 | `imfw::Settings` 值对象 + serialize/deserialize；对话框 5 个真实项；R4/R11 去重；拼音专属存储 `rospinyin-settings.dat` | 无统一设置值对象；`rosxingma-config.exe` 只管码表，与 IME 属性入口未合流 | 需抽象存储缝 |
| 非 Win32 | A0.5 已把 4 个窗口类名改为默认 `nullptr`；`check_core` 10/10；`haiku-x86_64` preset 已存在 | `ShapeScheme` 仍实现 IMM32 类名（合法但非必需）；无 rubus 侧 Windows-free Scheme 测试 | 预适配可低成本完成 |
| 质量基线 | ctest 32/32 ×2、check_m1 136/136、check_core 10/10、check_docs 7/7、check_icons 33/33、seams 未越界、Win32 语法桩 0 error、交叉构建绿 | CI `xingma-build` 能构建+PE 导入检查，未跑新框架测试/契约检查；本轮已加 rubus Scheme 契约测试 10/10 | 门禁需扩面 |
| 验收状态 | **M6/U6 双机验收通过**（2026-12-06，AI QMP 注入 + 186 张截图；6082 核心全绿；6081 中文方框经后续 L1 字体回退修复）；R11/R14 已裁决维持 R14 优先 | 无 | pipa 已验收 ≠ rubus 已验收；rubus 仍走 S3（P0 清扫 + L1 回归见 §10.7） |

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

- 复用 `soft_keyboard_data.hpp` 与 `SoftKeyboardWindow`：25 页、两排 9 格常驻页签 +「其他」下拉 8 页（R22/U6 口径，早期 5×5 已废止）、可打印槽位 + 功能槽位、一键双符号、实体键镜像/大小写联动、`symbol_for_vk()`。
- 分页表数据只有 Win32 一个消费者，**不下沉到 `include/imfw/`**；rubus 直接链接同一份头，不另建中文符号表。
- R21 的“正确对应表”已由 R23 数据重做覆盖；U6 包在 6082 对 25 页键面抽查 16/16 通过（希腊 `q=α`、俄文 `q=а`、中文数字 `1=壹/一` 等），DEF-008 的 26 字母错映射修复得到实机确认。页签布局以 U6 的“两排 9 格 +「其他」下拉 8 页”为准，不再是早期 5×5。
- ⚠️ 效力边界：该结论来自 pipa 的 `ROSPINYIN-M6U6.IME`；rubus 复用同一份数据头 ≠ 复用验收结论。S3 前 rubus 不冻结页表、不发版；若 owner 再给新表，只改这一份头，两侧同时受益。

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
| **S0 契约门** ✅ | 三题裁决 + 新缝签名冻结 | owner 2026-12-06 确认：隐藏 Sentence / 空占位列表 / 框架 `SettingsStore` | 已裁决，见 §10 |
| **S1 装配同步** ✅ | B1 CMake 清单、B2 Scheme 契约、rubus 设置存储后端 | 两套 ctest、`check_core`/`check_m1`/`check_docs`/`check_icons`、`seams.py` 全绿；`rosxingma.ime` 已构建 | 无（纯工程同步） |
| **S2 抽象收口** ⏳ | A2/A3/A5 参数化；C2 Win32UiBackend 桥接切换；文档漂移修正 | 窗口类名已隔离、占位列表已参数化；**`ui_backend` 生产桥接尚未切换**；`check_core` 未退化 | R21 正确键位表是否到位；到位则同轮更新 `soft_keyboard_data.hpp` |
| **S3 rubus 验收** | ✅ pipa 操作单已归档 / ✅ rubus 前置烟测已过 / ⏳ 完整 S3 待 owner | pipa：6081/6082 双机 U6 包已验收（§10.5）；rubus：**6082 前置烟测已通过**（§10.6，QMP 注入 40 张截图），**P0 清扫 + L1 双档回归已完成**（§10.7）；正式 S3 仍按 6081 主、6082 只读回归，键鼠由 `guestctl.py` 模拟执行（owner 2026-12-08 口径：与手打等效） | ① R11/R14 已裁决维持 R14；② 6081 UI 文字已按 L1 修复复验（标题栏系统字体仍受限）；③ 验收包以 L1 版为准 |
| **S4 非 Win32 预适配** | 核心+rubus Scheme Windows-free 编译、Haiku 交叉语法、A1 空 add-on 骨架、文档登记 | 双平台语法/构建绿；Win32 基线每阶段回归一次；不引入 ABI 冻结 | Haiku 真机环境是否可用（缺环境时用宿主侧推进，不卡关键路径） |

## 6. 风险登记

| 风险 | 影响 | 缓解 |
|---|---|---|
| pipa 通过被误当成 rubus 通过 | 未装配验证的产品被提前发版 | S3 对 rubus 独立执行；§10.5 明确验收只覆盖 pipa U6 包 |
| R11/R14 优先级冲突：软键盘可见时物理键直出（R14）压过标点转换（R11） | 软键盘打开时 `.`/`,` 不出中文标点 | owner 已裁决维持 R14 优先（§10.7）；rubus 复用同一实现，不改代码 |
| 6081 nightly 缺 CJK 字形 | 标题栏/页签/设置框中文显示方框 | 环境缺字非代码缺陷；装 `droid-font.reg` 或 CJK 字体后复验，不计为 M6 代码回归 |
| R21 原始映射表曾被 R23 数据重做覆盖 | owner 若再给新表，25 页符号可能二次重做 | 单点数据头 `soft_keyboard_data.hpp`，不复制到 rubus；替换时两侧同时生效 |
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
- 不靠「禁止注入」规避注入风险：6080/6081/6082 键鼠由 `guestctl.py` 模拟执行（2026-12-08 起与手打等效）；按键节奏敏感用例用 `--human` 复现。rubus 的 S3 结论仍独立，不外推 pipa。
- 不在 S3 验收通过前打 rubus tag / 发 release。

## 8. 验收口径（DoD）

1. `rosxingma.ime` 产物包含工具条按钮窗、25 页软键盘、统一设置对话框；7 枚图标状态与 `ToolbarState` 一致，Sentence 按裁决隐藏或置灰。
2. 形码设置框只出现核心 5 项，无拼音专属假开关；`configure()` 打开的是统一 `Settings`，码表管理仍走 `rosxingma-config.exe`。
3. 全/半角、中/英标点、快/全三套开关互不联动；英文态全角覆盖字母、数字、符号；形码字母表在宽化路径里正确解析。
4. 软键盘 25 页页签、一键双符号、系统标题栏、物理键联动、`UiSoftKeySymbol()` 上屏全部可用；页表以 owner 最新对应表为准。
5. 两个 IME 同进程无窗口类名冲突，无新增全局状态，`check_core`/`check_m1`/`ctest`/`check_icons`/`check_docs`/`seams` 全绿，Win32 PE 导入表仍兼容 ReactOS 0.4.16。
6. rubus 的 6081/6082 实机操作单由 `guestctl.py` 模拟键鼠执行后判读（owner 2026-12-08 口径：与手打等效）；pipa M6 的通过结论（§10.5）只覆盖 pipa U6 包，不得外推；未验收项在发布说明中显式标注。

## 9. 依据

- `67058fa` 提交说明与 `framework/`、`pinyin/`、`ime/`、`tests/` 工作树现状
- [TOOLBAR-P9-READINESS-ASSESSMENT.md](../reviews/TOOLBAR-P9-READINESS-ASSESSMENT.md)（§7 分层、§8 落码纪律）
- [UI-ICON-REQUIREMENTS.md](UI-ICON-REQUIREMENTS.md)（R1–R23 裁定）
- [PLATFORM-ABSTRACTION-PLAN.md](PLATFORM-ABSTRACTION-PLAN.md) 与 [HAIKU-IME-PLAN.md](HAIKU-IME-PLAN.md)（A0/A0.5/A1–A5）
- [framework/README.md](../../framework/README.md)、`framework/platform/win32/CMakeLists.txt`、`xingma/CMakeLists.txt`、`xingma/src/shape_scheme.cpp`
- `xingma/docs/glyph-tier/FRAMEWORK-REQ.md`（FR-1~FR-6 的 `[快]/[全]` 既有语义）

## 10. 实施记录（2026-12-06）

### 10.1 S0 三题裁决与落码

| 题 | owner 裁决 | 落码位置 |
|---|---|---|
| Sentence 图标 | rubus 隐藏 | `Scheme::UiCapabilities`（默认全开）；`ShapeScheme::ui_capabilities()` 返回 `{false, true}`；`ToolbarState::sentence_available` → `ToolbarWindow` 跳过该按钮并重排布局、右键菜单同步移除该项 |
| 设置占位项 | rubus 空列表 | `Scheme::deferred_settings_items(count)`（默认 0）；`SettingsDialogOptions::deferred_count == 0` 时整段不绘制；`ShapeScheme` 返回 nullptr/0，`PinyinScheme` 保留原 8 项 |
| 设置存储 | 框架 `SettingsStore` | `framework/include/imfw/settings_store.hpp`：`SettingsStore` 接口 + `MemorySettingsStore` + 框架唯一的 `load_settings/save_settings` 编排；两产品各自 `settings_store.cpp` 适配器与文件后端（pipa `rospinyin-settings.dat`、rubus `roxingma-settings.dat`），rubus 路径经 `imfw::Port::system_data_dir()` |

### 10.2 共享 UI 的类名收口

- 新增只读缝：`soft_keyboard_class()` / `settings_dialog_class()` / `settings_title()` / `deferred_settings_items()` / `settings_file_stem()` / `ui_capabilities()`，全部带 A0.5 式默认（`nullptr` / 0 / 全开），非 Win32 前端无需实现。
- `ime_ui.cpp` 不再出现 `L"RosPinyinSoftKey"`；`settings_dialog.cpp` 不再出现 `L"RosPinyinSettingsDlg"` / `L"RosPinyin 设置"`，注册表按类名分键，两个 IME 同进程各自持有自己的 WndProc。
- pipa 保持历史类名不变；rubus 用 `RosXingMaSoftKey` / `RosXingMaSettingsDlg` / `RosXingMa 设置`。
- `tools/check_m1.py` 新增 5 条 S0 断言（现有 136/136），防止品牌名回渗到共享 UI。

### 10.3 装配与构建状态

- `xingma/CMakeLists.txt` 补齐 `settings.cpp` / `settings_store.cpp` / `settings_ui.cpp` / `port_win32.cpp` 与 4 个 UI TU，定义 `IMFW_HAS_WIN32_UI`；`rosxingma.ime` 实测可链接。
- 宿主测试在 Windows 上原本会因为 `IMFW_HAS_WIN32_UI` / `ROSPINYIN_REQUIRE_SYSTEM_TABLE` 把 stub 编译掉而链接失败；现由测试专用 stub + 测试配置不加载文件后端修复，宿主套件保持 Windows-free。
- 新增 `xingma/tests/scheme_contract_test.cpp`，固定形码侧默认值、能力位、品牌色、类名、空占位列表与标点往返。

### 10.4 尚未收口（不得当作已完成）

- **C2 的桥接切换**：`UiBackend` 目前只有测试假实现与平台无关接口，生产后端尚未接入 `ime_ui.cpp` 的主路径；现有窗口层继续直接调用 `Ui*`。接口形态（caption 字符串 vs 图标状态）与现有 P9 工具条不一致，切换需要单独一轮，不在本次类名手术范围内。
- R21 原始映射已由 R23 数据重做覆盖，pipa 侧 6082 抽查通过；rubus 复用同一份数据头已在 6081 希腊页实测 q→α，按当前页表冻结（见 §10.7）。
- rubus 完整 S3（R6–R23 逐项签字）仍待执行（可用 `guestctl.py` 模拟键鼠，与手打等效，不再要求 owner 逐项手打）；已完成的 QMP 注入只覆盖 P0 清扫与抽样功能矩阵（见 §10.7），pipa 的通过结论不外推。

### 10.5 pipa M6 验收结论（2026-12-06，owner 已确认）

**事实**：M6/U6 包在 6081 nightly（0.4.17-dev-1420-g60a3898）与 6082 stable（0.4.16）完成双机实机验收。执行方式为 AI 经 QMP `input-send-event` 注入键鼠；owner 2026-12-08 确认模拟键鼠与手打等效，该注入实测即为实机验收，不再是「仅 owner 确认状态」的降级证据。证据：

- 报告：`m0/vm/evidence/m6-acceptance/REPORT.md`
- 截图：`m0/vm/evidence/m6-acceptance/6081/`（51 张）、`6082/`（135 张），合计 186 张
- 校验清单：`m0/vm/evidence/m6-acceptance/SHA256SUMS.txt`
- 验收包：`ROSPINYIN-M6U6.IME`、`INSTALL-ROSPINYIN-GUI-M6U6.EXE`、`RoseSymbol.ttf`，两机下载后哈希逐字节一致

**通过范围**：6082 stable 的 M6 核心功能全绿——安装器（含覆盖）、字体注册、7 枚工具条图标、系统标题栏与 × 关闭→图标重开、两排 9 格页签 +「其他」下拉、25 页抽查 16/16、点击/物理键直出、Caps 大小写、全/半角、右键 17 类菜单、OS 原生拖动、设置对话框 8 项禁用占位、RoseSymbol 键面符号。6081 同包功能可用。

**保留项（不改写为通过）**：

| 项 | 状态 | 处置 |
|---|---|---|
| R11 vs R14 优先级 | ⚠️ 冲突 → ✅ 已裁决 | 软键盘可见时物理键直出键面符号压过标点中英转换，`.`/`,` 不出中文标点；owner 裁决**维持 R14 优先**，rubus 沿用同一实现，不改代码（见 §10.7） |
| 6081 中文 UI 文字 | ⚠️ 方框 | nightly 移除 Droid Sans Fallback，RoseSymbol 只覆盖键面符号；属环境缺字，装 CJK 字体后复验 UI 文字 |
| 6081 物理键直出 / Caps / 右键菜单点击切页 / 实体键高亮 | ⚠️/⏸ | 窗口焦点不稳或注入下抓不到稳定态；按 12-08 等效口径不再要求手操确认，用 `--human` + `--verify-shot` 补取，仍取不到则标注「未取证」 |
| 6081 IME 激活 | ⚠️ | 反复切语言后工具条/软键盘状态易丢，6080/6082 未复现，疑为 nightly 差异 |

**效力边界（2026-12-08 更新）**：owner 已确认模拟键鼠与手打等效，A 组手操基线与 L2 字节级对照不再是验收前置（`m0/vm/QMP-EQUIVALENCE-PROTOCOL.md` 保留为历史实验记录，头部与 §5 已标注失效）。本次双机注入实测按新口径即为实机验收，本计划据此把 pipa M6 标为**已验收（注入实测）**，同时保留上表中属环境/行为问题的未决项；**绝不把该结论外推到 rubus**——rubus 的 S3 仍须独立执行（可用模拟键鼠，与手打等效）。

**对同步计划的净影响**：① A4 的 R21/R23 数据可复用（pipa 已验），但页表不写入跨产品契约；② pipa 的既有类名/标题不作为 rubus 的验收依据，§10.2 的隔离仍必要；③ R11/R14 裁决成为 S3 的新前置；④ 计划 §1「验收状态」行与 §5 S3 门已按本结论更新。

### 10.6 rubus S3 前置烟测（2026-12-06，6082 stable，QMP 注入）

- 报告：`m0/vm/evidence/rubus-s3-precheck/REPORT.md`（40 张 PNG，6.5 MB）。owner 明确要求用 QMP 注入路径执行；战场为 6082 stable，非完整 S3 验收。
- 构建：`xingma/build-s3` Release，63 目标、10/10 ctest 绿；IME SHA256 `20a21170…648c5`，自包含安装器 `49e168f8…8c8ec6`，guest 内 rhash 与 HTTP 端到端一致。
- 实机通过：下载/哈希/安装（错误码 0）、布局注册与激活、**Sentence 图标隐藏（6 枚 vs pipa 7 枚）**、25 页页签（两排 9 格 +「其他」）、键面紫色主题绘制、点击键面上屏（`WM_IME_CHAR` 通道）、设置框 `RosXingMa 设置` + 空占位列表（仅 5 项）、双 IME 同进程无类名冲突；`check_m1` 136/136。
- 教训已更正（见报告 §5）：量化基准证明整页绘制约 118ms，8 秒空白是 QEMU/ReactOS 帧缓冲呈现滞后（纯红窗对照同样复现），不是字体回退慢。已实施离屏位图缓存 + `show()` 预热 + `UpdateWindow` 同步首帧，消除 60ms 轮询造成的重绘堆积；取证不再依赖固定等待。
- 边界：不等于完整 S3（不含 R6–R23 逐项、6081 主验收、R11/R14 裁决后复验）；上屏字符显示方框属 0.4.16 缺 CJK 字形；正式 S3 键鼠可用 `guestctl.py` 模拟执行（12-08 起与手打等效），但仍不等于完整 S3，不得据此打 tag / 发 release。

### 10.7 P0 清扫、owner 裁决与 L1 字体回退修复（2026-12-06）

- 报告：`m0/vm/evidence/rubus-s3-full/REPORT.md`。owner 明确授权本轮 QMP 注入（"可以通过模拟鼠标键盘操作的，都由你操作"），覆盖 guest 键鼠手工纪律；战场 6081 nightly + 6082 stable。
- **P0 四项**：R11/R14 冲突已 A/B 复现取证；6081 S3 功能矩阵抽样通过；6081 装 Noto Sans SC 后暴露代码层字体回退问题；R21 页表确认仍为 M6 U6 版（`1f0d762`），按当前表冻结。
- **owner 裁决**：R11/R14 维持 R14 优先（软键盘可见时物理键 = 键面符号，不改 `symbol_for_vk()`）；字体回退问题新开 L1 轮次立即修。
- **L1 修复**：共享 Win32 UI 层新增 `CreateUiTextFont()` / `kUiFontFaces[]`（Droid Sans Fallback → Noto Sans SC → Microsoft YaHei → SimSun → Arial Unicode MS → RoseSymbol 垫底），页签中文走 `draw_ui_text()`，设置框原生子控件经 `EnumChildWindows` + `WM_SETFONT` 应用 CJK 字体；**键面符号仍走 RoseSymbol，不动符号路径**。`ui_font_`/`font_` 别名释放已处理。
- **验证**：rubus `ctest` 10/10、`check_core` 10/10、`check_m1` 136/136；6081 页签/设置框中文正常（标题栏系统字体仍方框，记为环境限制），6082 双档回归全过且希腊页 q→α 未退化。
- **产物口径**：L1 版 IME `4aeb723a…ba9a7b10`（2,797,897 B）、安装包 `2d2f58c3…df5662`，取代 P0 基线 `a2e82c75…82dec6` / `82353f1f…76951f`；对外发布只认 L1 版。
- **边界**：本轮为 P0 清扫 + 抽样矩阵 + L1 回归，不是 R6–R23 全量逐项 S3 签字；打 tag / 发 release 仍归 owner。
