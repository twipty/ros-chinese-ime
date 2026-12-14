# RosPinyin 同时兼容 IMM32 与 TSF 的可行性分析

> 日期：2026-11-29
> 状态：**静态可行性分析完成，未新增任何构建目标或源码**。本文只回答"能不能做、成本在哪、什么时候做"，不启动实现。
> 配套文档：[`PORTABILITY-ASSESSMENT.md`](PORTABILITY-ASSESSMENT.md)（单栈 IMM32→LiberNT 移植）、[`IME-CLAIM-VERIFICATION.md`](IME-CLAIM-VERIFICATION.md)（现代输入法传闻核查与必要性判断）。
> 与项目计划的关系：本文结论与 [`docs/plan/CROSSCUTTING-SCHEDULE.md`](../docs/plan/CROSSCUTTING-SCHEDULE.md) 的 **G6（TSF/Cicero 支持：明确非目标，触发后另立新项目）** 一致，**不修改 G6 状态**。
>
> ⚠️ **2026-12-14 口径更正（K8）**：上面「G6 明确非目标、不修改 G6 状态」已过时——G6 现为「LiberNT 专项进行中，ReactOS 仍不启用」（`../docs/plan/CROSSCUTTING-SCHEDULE.md:61`）。LiberNT 已实测走 TSF/TIP 单线（T0 四项 + S9 机制 + B 义双平台共存均闭环），本文的双栈分析作历史保留；当前唯一口径见 [ROUTE.md](ROUTE.md)。

---

## 0. 结论速览

**总评：技术上可行，工程上可控，产品上当前不必要。**

| 问题 | 结论 |
|---|---|
| 平台层能否同时存在 IMM32 与 TSF？ | ✅ 能。LiberNT `master` 同时保留完整 IMM32 栈与 `base/ctf/`（msctf / ctfmon / msctfime），Mozc/Rime 已端到端验证 |
| 本项目核心代码能否两边复用？ | ✅ 大部分能。引擎、码表、键策略是纯 C++；UI 层只把 HIMC 当 key，无真实 IMM 调用 |
| 能否"加个开关"就双栈？ | ❌ 不能。TSF 需要全新 COM/TIP 适配层（激活、按键、组合、上屏、注册），与 IMM32 的 16 导出不是同一套契约 |
| 最推荐的形态 | **代码库双前端 + 两个独立 DLL**（`rospinyin.ime` 与 `rospinyin-tip.dll`），共享引擎/数据/UI，安装时二选一 |
| 最不推荐的形态 | 单一 DLL 同时导出 IMM32 16 函数与 TSF COM 入口：技术上能做，但生命周期、窗口类、注册路径全部耦合，排障成本最高 |
| 现在该做吗？ | ❌ 不进 v1.0 关键路径。ReactOS 主线仍无 TSF；G6 触发条件只被 LiberNT 一侧部分满足 |

**一句话**：双栈兼容的难点不在"引擎能不能给 TSF 用"（能），而在"TSF 文本服务那一层要重写，且 LiberNT 的 TSF 实现尚未被我们自己的 TIP 验证过"。

---

## 1. "同时兼容"先拆成三层

这三个命题常被混为一谈，成本差一个数量级：

| 层级 | 含义 | 可行性 | 建议 |
|---|---|---|---|
| **L1 代码库双前端** | 同一引擎/数据/Scheme，编译出 IMM32 与 TSF 两个适配产物 | **高**。现有 `Host` 抽象就是为第二个前端留的缝 | ✅ 推荐；触发后按此做 |
| **L2 同机双注册** | 安装包同时注册 IMM 布局和 TSF TIP，用户选择一个使用 | 中。两者可共存，但同为 `0x0804` 时存在选择歧义与激活互斥 | ⚠️ 只在明确需求时做，安装器强制互斥 |
| **L3 单二进制双入口** | 一个 DLL 既导出 16 个 IMM 入口又导出 `DllGetClassObject` 等 COM 入口 | 理论可行（COM 的 `InprocServer32` 不要求 `.dll` 扩展名），但 `DllMain`、窗口类、全局状态、两套注册全挤在一起 | ❌ 不建议 |

**本文后续"双栈"默认指 L1（代码库双前端，两个产物）**；L2 作为可选部署策略在 §5 讨论。

---

## 2. 现有代码复用盘点

以本仓库当前源码为准（行数含头文件，2026-11-29 统计）：

| 层 | 规模 | TSF 复用判定 | 依据 / 需要的改动 |
|---|---:|---|---|
| `framework/include/` + `framework/src/` | 18+9 文件 / 2,857 行 | **直接复用** | `engine.hpp` 明确"Platform-independent…no Windows headers"；`host_key.cpp` 的 `wants_key`/`handle_key` 只依赖 `KeyEvent`/`Host`，不出现 `VK_*` |
| `pinyin/` | 11 文件 / 1,596 行 | **直接复用** | 归一化、音节切分、`PinyinSession`、`CandidatePager`、`.dat` 数据源全部平台无关 |
| `framework/platform/win32/ui/` | 9 文件 / 1,252 行 | **大部分复用** | `ime_ui.h` 的 API 只把 `rpimm::InputContext` 当 map key；全目录无真实 `Imm*` 调用。需把 key 改成不透明句柄，并把插入符锚点从 `GetCaretPos` 扩展到 `ITfContextView::GetTextExt` |
| `framework/platform/win32/imm32/` | 14 文件 / 1,396 行 | **不复用，另写 TSF 适配器** | 这里是 16 导出、`TRANSMSGLIST`、`WM_IME_CHAR`、`DllMain` 注册 UI 类——全是 IMM 专属 |
| `ime/`（装配层） | 5 文件 / 119 行 | **复用 Scheme 思路，新建装配目标** | `scheme_reg.cpp` 只负责 `scheme_factory()`；TSF 目标需要自己的 `.def`、`CLSID`/`GUID`、资源 |
| `tools/install-rospinyin/` | 9 文件 | **保留 IMM 分支，新增 TSF 分支** | `/step2` 调 `ImmInstallIMEW`、写 `HKLM\...\Keyboard Layouts\<HKL>`；TSF 走完全不同的 COM/CTF 注册链路（§3.6） |

### 2.1 关键复用缝：`Host` 抽象

`framework/include/imfw/host.hpp` 已经把"决策"和"平台"分开：

- `Host::is_open()/set_open()` → TSF 侧用 `ITfCompartment`（中英状态）实现；
- `Host::show()/hide()` → TSF 侧继续调用现有组合串/候选窗（TIP 自建窗口是合法做法，Rime/Weasel 即如此）；
- `Host::show_all_glyphs()/toggle_glyph_mode()` → 直接复用 `ImeSessionState`；
- 键策略 `wants_key()` / `handle_key()` 不需要知道调用方是 IMM 还是 TSF。

**这是"引擎可复用"结论的技术根据，不是推测。**

### 2.2 需要小改的两处

1. **Scheme 接口含 IMM 专属字段**：`ui_server_class()` 用于 IMM 的 UI server 类注册；TSF 适配器可以忽略它，或把 Scheme 拆成"引擎/UI 公共部分 + IMM 扩展"。推荐前者（兼容成本最低）。
2. **会话 key 是 HIMC**：`session_store.cpp` 用 `std::map<rpimm::InputContext, …>`；TSF 应改为 `ITfContext*`/不透明句柄。改动局部，但会影响 IMM 宿主的头文件，需要在双前端分支上做兼容测试。

---

## 3. TSF 侧必须新增的工作包

参照微软 SampleIME（核心类实现约十个 TSF 接口）与 Rime Weasel TSF（目录内含 CandidateList / Compartment / Composition / DisplayAttribute* / EditSession / KeyEventSink / Register / Server / TextEditSink / ThreadMgrEventSink，并自带 `ctffunc.h`），最小可运行 TIP 需要以下七组工作：

| # | 工作包 | 主要内容 | 相对规模 |
|---|---|---|---|
| T1 | **COM 外壳** | `DllGetClassObject` / `DllCanUnloadNow` / class factory / 引用计数；固定 CLSID 与 LanguageProfile GUID；`ThreadingModel=Apartment` | 小 |
| T2 | **文本服务生命周期** | `ITfTextInputProcessor(Ex)` 的 `Activate/ActivateEx/Deactivate`；`ITfThreadMgrEventSink` 焦点跟踪；每线程激活（对应 LiberNT #454） | 中 |
| T3 | **按键接管** | `ITfKeyEventSink` 的 `OnTestKeyDown/OnKeyDown/OnTestKeyUp/OnKeyUp`；把 TSF 字符+修饰键翻译成 `imfw::KeyEvent`（VK 表在 IMM 适配器里，TSF 侧要重写这一半）；实现 `Host` | 中 |
| T4 | **组合与上屏** | `ITfEditSession` + `ITfContextComposition::StartComposition/EndComposition`；`ITfInsertAtSelection` / `ITfRange::SetText` 上屏；显示属性画下划线；`ITfCompositionSink` | **大**（TSF 最难的一块） |
| T5 | **候选 UI** | 复用现有候选窗/组合窗/工具条；候选键由框架策略处理；`ITfContextView::GetTextExt` 做光标跟随（首版可先用 `GetCaretPos`） | 中 |
| T6 | **注册与安装** | `HKCR\CLSID\{...}\InprocServer32`；`ITfInputProcessorProfiles::RegisterProfile`；`ITfCategoryMgr::RegisterCategory`（键盘 TIP、安全模式、显示属性等类别）；`InstallLayoutOrTip(L"0804:{CLSID}{GUID}", 0)` 启用；卸载走 `UnregisterProfile` / `ILOT_UNINSTALL` | 中 |
| T7 | **构建与 CI** | 新增 `rospinyin-tip.dll` 目标、独立 `.def`、GUID 常量；MinGW `msctf.h` 覆盖核心接口，但候选/扩展接口可能需要自带头（Weasel 自带 `ctffunc.h` 即先例）；CI 增加 TSF PE 导入表断言与实例隔离测试 | 中 |

**工作量锚点**：T3–T5 合计与现有 IMM32 宿主层（14 文件 / 1,396 行）同量级；加上 COM 外壳与注册，TSF 适配器是一次"新增一个前端"级别的工作，**不是**一次"改几行"级别的改动。好消息是 4,400+ 行的引擎与 UI 不需要重写。

---

## 4. 平台侧证据与风险

### 4.1 ReactOS 主线：TSF 缺失，双栈没有收益

项目章程 §2/§3 明确：ReactOS 0.4.16 只实现 IMM32，TSF/Cicero 整体缺失（CORE-19360/19361/19363），TSF 列为明确非目标。因此：

- 在 ReactOS 上构建 TSF DLL **不会带来用户价值**（无宿主可激活它）；
- 双栈研发若发生在 v1.0 之前，等于用当前主线的验收资源去服务一个尚不存在的平台。

### 4.2 LiberNT：TSF 栈真实可用，但并非"完整 Windows 等价"

支持面（前文已取证，此处只列与 TIP 接入直接相关的）：

- `master` 分支有 `base/ctf/msctf/`（35 文件）、`base/ctf/ctfmon/`、`base/ctf/msctfime/`，`composition.cpp` 自述 `PURPOSE: ITfComposition implementation` 并实现 `GetRange/EndComposition/ShiftStart/ShiftEnd`；
- `installprocessor.cpp` 中 `ChangeCurrentLanguage`、`ActivateProfile`、`RegisterProfile`、`GetActiveProfile` 均有实质实现；`RegisterProfile` 写 HKLM 的 `Description/IconFile/Enable` 等；
- `dll/cpl/input/layout_or_tip.c` 支持 `LANGID:{CLSID}{GUID}` 格式，处理 `ILOT_UNINSTALL/ILOT_DISABLED/ILOT_CLEANINSTALL`，并写 `CTF\SortOrder\AssemblyItem`；
- #110（Mozc 端到端）、#426（TIP 排序）、#430（对话框列出文本服务）、#454（每线程激活）已合并/关闭。

遗留缺口（必须按"可能踩到"处理）：

- `RemoveLanguageProfile` 仍是 `FIXME("STUB")` + `E_NOTIMPL`；好在 `UnregisterProfile` 自带直接删注册表的路径，卸载可绕开；
- `SubstituteKeyboardLayout` 仍是 `E_NOTIMPL`，`RegisterProfile` 留有 `/* TODO: Store dwPreferredLayout */`；
- 这些 stub 对"基础拼音输入"未必致命，但对**语言切换、布局替换、首选布局回退**等场景是真实风险；我们的 TIP 必须在 LiberNT 上实测，不能拿 Mozc 的成功替代。

### 4.3 共存冲突

IMM32 与 TSF 在 LiberNT 上是两条并行路径；Windows 侧还有 `msctfime.ime` 作为 TSF→IMM 桥接 IME。若同时把 RosPinyin IMM 布局与 RosPinyin TIP 注册到 `0x0804`：

- 用户在输入语言/布局界面会看到两个同名候选项，无法预期谁被激活；
- IMM32 布局激活路径会 `deactivate_textservice_by_category(GUID_TFCAT_TIP_KEYBOARD)`（见 `inputprocessor.cpp` 的 `ActivateProfile`），即**两者天然互斥**；
- 因此部署策略必须是"安装时二选一"或"TSF 优先且 IMM 不写 Preload 默认值"，不能默认两者都启用。

### 4.4 工具链与构建风险

- MinGW-w64 从较早就提供 `msctf.h`（含 `ITfThreadMgr` / `ITfTextInputProcessor` / `ITfKeyEventSink` / `ITfEditSession` 等声明）；**头文件不是从零开始**；
- 但候选 UI 等扩展接口在不同 SDK/WIDL 版本间覆盖不一致，Weasel 直接随源码携带 `ctffunc.h`。我们要在 CI 固定的 MinGW 版本上先做"接口可用性探针"；
- TIP 通过 `CoCreateInstance` 获取 `ITfInputProcessorProfiles`，走 `ole32`；可以自带 GUID 常量避免链接 `msctf` 导入库；
- 静态 CRT / 导入表断言（禁止 UCRT、`InitializeCriticalSectionEx`）是 ReactOS 特化约束，TSF 目标在 LiberNT/amd64 上可放宽，但**不能让放宽污染现有 `.ime` 的 CI 门**。

---

## 5. 三种路线对比

| 维度 | A. 仅 IMM32（现状） | B. 双前端（L1，推荐触发后做） | C. 仅 TSF |
|---|---|---|---|
| ReactOS 0.4.16 | ✅ 唯一可行形态 | ✅ IMM 产物照常发布 | ❌ 平台无 TSF |
| LiberNT | ⚠️ 可行但需阶段 0–3 移植 | ✅ 可按平台选择产物 | ✅ 与 Mozc/Rime 同栈 |
| 引擎/数据复用 | 100% | 100% | 100% |
| 新增代码 | 无 | 一个新前端 + 新装配目标 | 一个新前端，但失去 IMM 主线 |
| 安装器 | 已有 `/step1..4` | 两套注册分支 + 互斥策略 | 重写为新注册链路 |
| 风险 | Preload / 64 位 / WOW64 | A 的风险 + TSF 平台缺口 | 放弃 ReactOS 使命，风险最高 |
| 与 G6 关系 | 当前路线 | **G6 触发后的新项目** | 与章程冲突 |

**结论：B 是唯一"不牺牲 ReactOS 主线"的双栈形态；C 不建议。**

---

## 6. 触发后的分阶段方案（T0→T2）

| 阶段 | 目标 | 关键动作 | 门禁 |
|---|---|---|---|
| **T0 空 TIP 探针** | 证明 TSF 链路能承载我们 | 在 LiberNT `master` VM 上构建最小 COM DLL：注册 CLSID/Profile → 被 TSF 激活 → `OnTestKeyDown` 收到按键 → 上屏一个固定字符。**不接引擎、不做中文** | ① COM 注册成功 ② 输入语言对话框能列出并选中 ③ 记事本能上屏 ④ 卸载后无残留 |
| **T1 前端接入** | 达到 IMM32 的 M2 水平 | 接 `imfw-engine` + 拼音 Scheme + `.dat`；实现组合串/候选/工具条；对齐 `M2-ACCEPTANCE.md` 的操作序列 | 真实手打"你好中国"、翻页、选字、退格、Esc、中英切换；`imfw::Host` 双实现统一测试 |
| **T2 双包交付** | 可发布 | 安装器加 `/tsf` 分支与互斥卸载；CI 增 TSF 目标；VM 矩阵加 LiberNT amd64/i386；文档标注"ReactOS 用 .ime，LiberNT 可用 TIP" | 双包互不干扰；卸载任一方不影响另一方；G6 状态更新 |

**触发条件（与 G6 / 前文补遗一致）**：LiberNT 稳定成为正式目标平台且有明确社区需求；或 ReactOS 64 位/蓝屏问题使主线受阻；或 v1.0 后进入维护模式有空闲算力。**当前均不满足。**

---

## 7. 未决问题（只能实机回答）

1. LiberNT 的 `ITfKeyEventSink` 在记事本（EDIT 控件）路径上给出的按键信息，能否完整映射到 `KeyEvent`（特别是 Shift 临时英文、Ctrl+Shift+G/[快]/[全] 这类组合）？
2. `ITfContextView::GetTextExt` 在 LiberNT 的 WDDM/DWM 桌面上是否与 Mozc 表现一致？候选窗定位若退化到 `GetCaretPos`，可用性是否可接受？
3. `RemoveLanguageProfile = E_NOTIMPL` 是否只影响 API 卸载路径？`UnregisterProfile` 的直接删表能否覆盖我们写入的全部 CTF 键？
4. 两个实体（IMM `.ime` 与 TSF TIP）共用 Scheme 静态实例时，在**同一进程**被同时加载是否会发生窗口类重注册冲突？（安装互斥可规避，但需验证）
5. MinGW `msctf.h` 在 CI 固定版本上是否覆盖 TIP 所需的全部接口定义？若否，自带头的许可证与维护成本如何计入？

---

## 8. 证据来源

- 本仓库：`framework/README.md`、`framework/include/imfw/{engine,host}.hpp`、`framework/src/host_key.cpp`、`framework/platform/win32/CMakeLists.txt`、`framework/platform/win32/imm32/session_store.cpp`、`ime/CMakeLists.txt`、`tools/install-rospinyin/install.cpp`、`docs/projectoverall.md`、`docs/plan/ROADMAP.md`、`docs/plan/CROSSCUTTING-SCHEDULE.md`
- LiberNT（出片分支 `master`）：`base/ctf/msctf/inputprocessor.cpp`、`base/ctf/msctf/composition.cpp`、`dll/cpl/input/layout_or_tip.c`；PR #110/#426/#430/#454，issue #758
- TSF 参考实现：[microsoft/Windows-classic-samples 的 SampleIME 镜像说明](https://github.com/baochenw/SampleIME)、[rime/weasel 的 WeaselTSF 目录](https://github.com/rime/weasel/tree/master/WeaselTSF)及其 `Register.cpp`
- 工具链：[mingw-w64 的 msctf.h](https://mingw.googlesource.com/mingw-w64/+/refs/heads/master/mingw-w64-headers/include/msctf.h)

> 本文是静态分析。所有"可行"判断都需在 LiberNT VM 上用 T0 空 TIP 探针收口；在 T0 之前不应为 TSF 改动现有 IMM32 主线代码。
