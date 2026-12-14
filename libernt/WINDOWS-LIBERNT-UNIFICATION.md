# 真正 Windows 与 LiberNT 的适配能否合并

> 状态：静态分析 + 已有证据交叉核对，**未做 Windows / LiberNT 实机验证**。本文不改动任何白名单、构建目标或发布资产。
> 分析日期：2026-11-29。
>
> ⚠️ **2026-12-14 口径更正（K8：挂更正不改写历史）**：当前唯一口径见 [ROUTE.md](ROUTE.md)。本文 §3.3「只有 i686 构建路径」与 §5 第 1 条「修 64 位硬阻塞」已被实装取代——`offsetof(TransMsgList, TransMsg)` 断言 12-08 已改为 ILP32/LLP64 双分支（`../framework/platform/win32/imm32/key_translate.cpp:101-117`），12-14 本机 x64 全量构建 exit=0、`check_m1` 180/180 复核通过；但 LiberNT 的 A 泳道（IMM32 x64）已从当前计划剥离（`LiberNT = TSF/TIP` 单线），「先补 64 位构建再合并」不再是当前方向。下文原文按 K8 保留，不再作为门禁依据。
> 配套文档：[PORTABILITY-ASSESSMENT.md](PORTABILITY-ASSESSMENT.md)（LiberNT 单栈移植）、[IME-CLAIM-VERIFICATION.md](IME-CLAIM-VERIFICATION.md)（现代输入法传闻与必要性）、[DUAL-STACK-FEASIBILITY.md](DUAL-STACK-FEASIBILITY.md)（IMM32+TSF 双栈）、[PLATFORM-ABSTRACTION-PLAN.md](../docs/plan/PLATFORM-ABSTRACTION-PLAN.md)（Haiku 抽象化）。

---

## 0. 结论速览

**能合并，而且大部分已经天然合并了——因为 RosPinyin 本来就是一份 Win32 IMM32 IME。**

Windows 是 IMM32 契约的**定义者**，LiberNT 是 ReactOS imm32 的**原样继承者**，ReactOS 是当时对 Windows 的**仿制品**。三者共用同一套 16 导出 ABI、同一套 `ImmInstallIMEW`/HKL 语义。因此"Windows 适配"和"LiberNT 适配"不是两套移植，而是**同一份 Win32 二进制在三个 IMM32 实现上的部署差异**。

真正的分叉只有三处，且都不在引擎：

| 层 | 能否合并 | 说明 |
|---|---|---|
| 引擎 / 词库数据 / 编码 / UTF-8 | ✅ **已合并** | 纯 C++、`uint32_t` 小端、`memcpy` 逐字段，三者共用同一份 `.ime` 与 `.dat` |
| IMM32 IME 本体（16 导出） | ✅ **已合并** | `.def` 无修饰名导出，正是 Windows 原生契约；Windows 是主场，不是移植 |
| 安装器 CLI 注册链路 | ⚠️ **可合并，需收敛平台差异** | `GetSystemDirectoryW`+动态 HKL 已是可移植写法；但 `ImmInstallIMEW` 副作用、HKL 宽度、WoW64 视图必须按平台探测 |
| GUI 白名单放行 | ⚠️ **可合并成一张表，但受证据门禁** | `kSupportedProductNames[]` 天然支持加 `Windows`/`libernt` 项；但项目纪律要求"登记伴随实机证据" |
| TSF TIP（若未来做） | ⚠️ **Windows+LiberNT 合并，ReactOS 除外** | 两者都有 TSF；ReactOS 0.4.16 整体缺失 TSF |
| 实机验证证据 / 发布资产 | ❌ **不能合并** | 每平台独立验收；不能拿 ReactOS 的成功代替 Windows，也不能拿 Mozc 的成功代替我们自己的 IME |

**一句话**：代码层合并几乎零成本，**障碍在证据与策略层**——不是"能不能合并"，而是"有没有资格一次放行三个平台"。

---

## 1. 先澄清"合并"的两种解读

用户的问题可以有两种读法，结论不同，必须分开：

| 解读 | 含义 | 结论 |
|---|---|---|
| **A. 把两份适配工作合成一份** | 开发期用 Windows VM 做 IMM32 对照验证 + 面向 LiberNT 的移植准备，能否共用同一套代码/工具链 | ✅ **能，且已经在共用**。RosPinyin 的 Win32 二进制对三者都是同一份 |
| **B. 把三个平台变成统一支持目标** | 让正式发布同时覆盖 Windows 真机、LiberNT、ReactOS | ⚠️ **技术上能，策略上不建议现在做**。见 §6 门禁 |

项目章程对 B 有明确反对：`docs/projectoverall.md` 把"在真实 Windows 上做产品级输入法"列为**非目标**，Windows VM 仅作开发期对照验证。`README.md` 与 `WINDOWS-GUI-COMPATIBILITY-ASSESSMENT.md:3-9` 也固定了"GUI 白名单仅 ReactOS，Windows 真机只走 CLI `/step1..4`"的现状。因此**"合并适配工作"是被鼓励的，"合并发布目标"是新增范围**。

---

## 2. 为什么能合并：同源于 IMM32 契约

### 2.1 三者不是三个平台，是一套契约的三个实现

| 平台 | IMM32 来源 | 与 RosPinyin 的关系 | 证据 |
|---|---|---|---|
| **真正 Windows** | IMM32 契约定义者 | **原生主场**，不是移植 | `ImmInstallIMEW` 微软文档：最低 XP/Server 2003、桌面应用、需东亚语言支持、DLL=`Imm32.dll`（learn.microsoft.com，2024-11-20 更新）；该 API 至今仍在 Win32 文档体系内，未被移除 |
| **ReactOS 0.4.16** | 仿 Windows 2003 的实现 | **已验证目标**（M1/M2 实机） | 项目 M1 报告：分步注册、HKL=`e0210804`、50 次切换压测无崩溃 |
| **LiberNT（`master`）** | ReactOS imm32 原样继承 | **定向部署差异**，不是重写 | 官方声明"user-mode libraries not in this step"；源码树 `subsystems/win/win32k/user/imm32/install.c` 存在且逐行核对过；`ImmInstallIMEW` 的 HKL 序列化与版本资源校验字段与本项目 M1 设置吻合 |

关键反直觉点：**LiberNT 与 ReactOS 的相似度 > LiberNT 与 Windows 的相似度**（同源代码 vs 契约实现），但三者对 IME 二进制的 ABI 要求是**同一份**。

### 2.2 已经天然合并的四件事

1. **16 导出 ABI**：`ime/rospinyin.def:8-26` 用无修饰名导出 `ImeInquire`/`ImeProcessKey`/`ImeToAsciiEx`/`NotifyIME` 等 16 个函数——这正是 Windows IMM32 IME 的标准导出集。Windows 上是原生，ReactOS/LiberNT 上是兼容实现，但**二进制不需要变**。
2. **零私有头**：全库唯一系统头是 `<windows.h>`（`<imm.h>` 仅安装器），手写 `framework/host/imm32_abi.h` 明确"不依赖 immdev.h"。没有把任何一家的私有结构编进代码。
3. **指针宽度中性化**：`emit_text.hpp` 用 `uintptr_t`、`utf8.cpp` 用 `sizeof(wchar_t)` 编译期适配、`TransMsg` 直接用 `WPARAM/LPARAM` 随目标变宽。一份源码可编 32/64 位。
4. **安装器用 API 而非硬编码**：`install.cpp:85-96` 用 `GetSystemDirectoryW()` 取系统目录——在 Windows 返回 `C:\Windows\system32`，ReactOS 返回 `C:\ReactOS\system32`，LiberNT 返回其自身系统目录。**这是已经写好的跨平台适配**，不需要为每个平台改路径。

---

## 3. 真正需要"合并"的三处差异

### 3.1 `ImmInstallIMEW` 的副作用（核心风险）

- ReactOS / LiberNT：`ImmInstallIMEW` **内部写** `HKCU\Keyboard Layout\Preload` 并立即 `LoadKeyboardLayoutW(..., KLF_REPLACELANG)`（LiberNT `master` 的 `imm32/install.c` 已逐行核对，行为与 ReactOS 一致）。项目自己不写 Preload ≠ 注册表里没有。
- Windows：微软文档**只**说明"安装 IME / 返回 input locale identifier / 仅供 IME setup 使用"，**没有**承诺写 Preload 或立即激活。现代 Windows 的布局管理还叠加了 TSF、语言栏、每应用历史记录等层（二手资料普遍指出 `Preload` 顺序、TSF/语言栏策略会干预结果）。
- **合并做法**：安装器不假设副作用，改为**探测式**——调用后读回 HKL 与 `HKCU\Keyboard Layout\Preload`，记录实际落点；`/status` 输出差异。把"平台行为差异"收敛到一处能力探测，而不是散落在代码里 `if (isWindows)`。
- **红线**：M0 建立的"安装器自身不写 Preload、不设默认"必须在三平台一致保持（`tools/check_m1.py` 的 allowlist 闸门锁死），合并不能突破这条线。

### 3.2 位数与 WoW64（三者策略不同）

| 平台 | 主流位数 | WoW64 | 32 位 `.ime` 可用性 |
|---|---|---|---|
| Windows | x64 为主 | 有 | 可加载，但**只能注入 32 位进程**；64 位进程用不了 |
| LiberNT | amd64 主打，保留 i386 | 有 WoW64/FEX | 同 Windows；另有原生 i386 构建 |
| ReactOS 上游 x64 | 新建中 | **无** | **完全不可用**，必须原生 64 位 `.ime` |

现有仓库**只有 i686 构建路径**（`PORTABILITY-UPSTREAM-64BIT-ARM64.md:95-106` 列出 A/B/L 等 P0/P1 阻塞：`offsetof` 断言在 64 位下 `(8==4)` 硬失败、无 x64 目标、MSVC 弱符号重复定义）。所以"合并"在这层意味着**先补一套 64 位构建**，然后三者共用同一份 64 位 `.ime`——这是收益最大的一处合并，但也是当前最大的工程缺口。

### 3.3 GUI 白名单与信任策略

`tools/install-rospinyin/platform_guard.hpp:22` 的 `kSupportedProductNames[] = {L"ReactOS"}` 是**表驱动**的：注释明确写"adding a compatible branch (e.g. libernt) is a table edit plus real-machine evidence, not a special case in the GUI callback"。因此：

- **代码合并成本**：加两项字符串 + 同步 `installer_logic_test.cpp` 的 allowlist 测试，几乎为零。
- **策略门禁**：`WINDOWS-GUI-COMPATIBILITY-ASSESSMENT.md:26-32` 与 `GUI-INSTALLER-FP-AND-WINDOWS-GUARD.md:2.1/2.3` 明确——**未登记平台默认拒绝**；登记必须伴随实机验证证据（Windows 32/64 各一、GUI/CLI 一致性、卸载无残留、SmartScreen 处置），LiberNT 同理。
- 因此"合并白名单"是**最后一步**，不是第一步。先有证据，再改表。

---

## 4. 推荐合并方式：平台能力表（profile-driven）

把三处差异收敛成一张表驱动的能力描述，避免到处写平台判断：

| 能力项 | ReactOS 0.4.16 | Windows x86/x64 | LiberNT i386/amd64 |
|---|---|---|---|
| 系统目录 | `GetSystemDirectoryW` | `GetSystemDirectoryW` | `GetSystemDirectoryW` |
| `ImmInstallIMEW` 副作用 | 写 Preload + 立即激活 | **待实机探测** | 写 Preload + 立即激活（同源） |
| HKL 宽度 / 序列化 | 32 位 `HandleToUlong+%08X` | x64 下需核 | 同源，amd64 需核 |
| WoW64 视图 | 无（上游 x64 也无） | 有 → 32 位进程限制 | 有 → 32 位进程限制 |
| TSF 可用性 | ❌ 无 | ✅ 有（主场） | ✅ 有（部分 `E_NOTIMPL`） |
| ProductName | `"ReactOS"` | Windows 变体 | `"libernt"`（待确认串值） |
| 白名单状态 | ✅ 已登记 | ❌ 未登记 | ❌ 未登记 |
| 实机证据 | ✅ M1/M2/M4 | ❌ 无 | ❌ 无 |

**原则**：
1. 能力差异进表和能力探测函数，不进业务逻辑。
2. 引擎、IME 本体、`.dat` 格式**保持一份**，不做平台分支。
3. 白名单是"证据的投影"，不是"技术的开关"——没有证据就不登记。

---

## 5. 不能合并的三件事（硬边界）

1. **实机验证证据**：Windows 32/64、LiberNT i386/amd64、ReactOS 0.4.16 各自独立验收。同一份二进制在不同 imm32 上的注册/切换/卸载行为必须分别实测收口。不能用 ReactOS 的 15/15 或 Mozc/Rime 的成功代替。
2. **发布资产与验收单**：每个平台需要自己的证据目录与验收章节（类似 `docs/milestones/m2/M2-ACCEPTANCE.md` 的 platform 段）。合并发布包会让失败点不可定位。
3. **策略放行决定**：GUI 白名单登记、SmartScreen/签名处置（`G5` 门控，`CROSSCUTTING-SCHEDULE.md:60`）是逐平台决策，不能"一次合并"打包做。

---

## 6. 建议路径与触发条件

**当前（v1.0 关键路径内）：不启动三平台合并发布。** 理由：M4–M8 未完成；G5（Windows 白名单）明确"本轮不做"；LiberNT 移植属于"待触发方案"（见 `IME-CLAIM-VERIFICATION.md` §4.5 的四个触发条件）。

**现在就能做、且无悔的"合并预处理"**（不依赖任何新平台环境）：

1. **修 64 位硬阻塞**：`imm_entry.cpp:226` 的 `offsetof` 断言守卫改为 `defined(_WIN32) && !defined(_WIN64)` 或 `sizeof(void*)==4`，并补 LP64 对应断言；CI 加带 `_WIN32` 的 64 位语法检查（细节见 `PORTABILITY-UPSTREAM-64BIT-ARM64.md` §5 目标①阶段 0）。这一步对三个平台都有益。
2. **安装器能力探测原型**：在 `/status` 里增加"调用 `ImmInstallIMEW` 后读回 HKL 与 Preload 实际落点"的只读诊断输出，先在 ReactOS VM 上验证探测正确性。属于可观测性增强，不碰 M0 红线。
3. **能力表骨架**：在 `platform_guard.hpp` 旁增加 profile 结构的**设计草案**（不落地到构建），供触发时直接用。

**触发后（任一条件出现才启动合并发布）**：

- Windows：`G5` 的 5 项真机最小验证全部归档 → 白名单加 `Windows` 显式项 + 同步 allowlist 测试。
- LiberNT：`IME-CLAIM-VERIFICATION.md` §4.5 四触发条件之一（如 ReactOS 64 位长期停滞且 CORE-20720 无法规避，或 LiberNT 成主流且社区明确要求）→ 先跑 `PORTABILITY-ASSESSMENT.md` 的阶段 0→3。
- 两平台都具备证据后，才谈"一次发布覆盖三者"。

---

## 7. 与既有文档的关系

- 本文回答的是**横向合并**（三平台适配能否共用），是 `PORTABILITY-ASSESSMENT.md`（LiberNT 单栈）与 `WINDOWS-GUI-COMPATIBILITY-ASSESSMENT.md`（Windows 单平台）的上位问题。
- `DUAL-STACK-FEASIBILITY.md` 讲的是**纵向双栈**（IMM32+TSF）；本文 §3.3/§4 说明：若走 TSF，合并边界变成"Windows+LiberNT 一对、ReactOS 除外"，与 G6 门控一致，**不改 G6 状态**。
- `PLATFORM-ABSTRACTION-PLAN.md` 讲的是 Haiku（X4）；本文结论相反——Haiku 需要真正的新前端，Windows/LiberNT 不需要，它们是 IMM32 同契约。

---

## 8. 证据来源

**本地（一手）**：`README.md`、`docs/projectoverall.md`、`docs/plan/ROADMAP.md`、`docs/plan/CROSSCUTTING-SCHEDULE.md`、`docs/reviews/WINDOWS-GUI-COMPATIBILITY-ASSESSMENT.md`、`docs/reviews/GUI-INSTALLER-FP-AND-WINDOWS-GUARD.md`、`docs/reviews/PORTABILITY-UPSTREAM-64BIT-ARM64.md`、`tools/install-rospinyin/platform_guard.hpp`、`tools/install-rospinyin/install.cpp`、`ime/rospinyin.def`、`libernt/` 三份既有评估。

**外部（一手）**：Microsoft Learn `ImmInstallIMEW function (imm.h)`（最低 XP/Server 2003、东亚语言支持、`Imm32.dll`，2024-11-20 更新）；LiberNT GitHub `master` 源码树（`subsystems/win/win32k/user/imm32/install.c`、`base/ctf/msctf/`、`base/ctf/ctfmon/`）。

**外部（二手，仅作背景）**：关于 Windows 10/11 `Preload` 顺序、TSF/语言栏策略与旧版 IMM32 兼容模式的社区资料——只用于说明"Windows 的布局管理比 ReactOS 多几层"，不作为行为结论。

> 所有"可合并"结论均为静态核查 + 已归档证据的推演；三平台的注册/加载/切换行为必须在各自实机上收口。本文不改变任何白名单、构建目标、源码或 VM 状态。
