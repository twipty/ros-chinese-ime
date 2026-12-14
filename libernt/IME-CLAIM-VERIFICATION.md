# LiberNT 现代输入法传闻核查与移植决策补遗

> 日期：2026-11-29
> 状态：证据核查完成；涉及微信输入法的结论为「有条件推断」，未经本机实机验证。
> 配套文档：`PORTABILITY-ASSESSMENT.md`（2026-11-17 静态评估，结论「中等偏高可行」）、[`DUAL-STACK-FEASIBILITY.md`](DUAL-STACK-FEASIBILITY.md)（IMM32+TSF 双栈）、[`WINDOWS-LIBERNT-UNIFICATION.md`](WINDOWS-LIBERNT-UNIFICATION.md)（真正 Windows 与 LiberNT 的适配能否合并）。本文不推翻其结论，只补充新证据、修正分支事实、给出决策建议。
> 核查范围：LiberNT 官网/仓库/issue 原始数据、微信输入法官网页与二手技术分析、本仓库源码与既有红线。
> **2026-12-08 口径注**：§4.4 第 6 步「不做键鼠注入」只针对 **6084 LiberNT（尚未授权）**；6080/6081/6082 三台按 owner 12-08 裁定，模拟键鼠与手打等效，可用 `guestctl.py` 注入并直接计入验收证据。
>
> ⚠️ **2026-12-14 口径更正（K8）**：本文关于「第三方 TIP 能否在 LiberNT 用」的历史讨论已由实测定论——6084 上 TIP 真正激活并上屏、机制闭合、竞争输入法共存双平台通过，且 6084 键鼠注入已获 owner 单独授权（qmp.py 计入验收）。当前唯一口径见 [ROUTE.md](ROUTE.md)；上文「尚未授权」按 K8 保留原文，不再适用。

---

## 0. 三句话结论

1. **传闻的骨架是真的**：LiberNT 是真实活跃的 NT 系开源系统，其出片分支 `master` 已实现 TSF/Cicero，并通过官方 PR 把用户自行安装的 Google 日文输入法（Mozc）端到端跑通；第三方报告也记录了在 LiberNT 上安装 Rime 并可用。
2. **「在布局中设置后生效」有明确的代码对应**：LiberNT 的 `input.dll` 已实现 `InstallLayoutOrTip` / `SetDefaultLayoutOrTip` / `EnumEnabledLayoutOrTip`，且修复了「文本服务不出现在输入语言对话框」的问题；这正是"添加一个输入法、在布局/输入语言里选它、随后生效"的底层机制。
3. **「例如微信输入法」是传闻中最弱的一环**：没有找到任何官方或社区实证表明微信输入法在 LiberNT 上可用。它的 TSF TIP 身份使基础拼音输入**具备可行性**，但其服务进程、Flutter 渲染、云同步/语音/AI 等外围依赖超出了 LiberNT 目前已验证的范围。因此判定为「技术上可能，个案未证实」，不宜作为移植决策的前提。

---

## 1. 传闻分层核查

| 层级 | 命题 | 判定 | 置信度 | 核心依据 |
|---|---|---|---|---|
| A | LiberNT 是真实项目、仍在活跃开发 | 真 | 高 | 官网 libernt.com；GitHub `LiberNT/LiberNT`；`master` 分支 2026-11-29 仍有提交 |
| B | 可安装现代输入法（TSF 类），在布局/输入语言中设置后生效 | 真 | 高 | PR #110（Mozc 端到端）、#426/#430（TIP 安装与对话框）、#454（每线程激活）；iwTL 2026-10-18 Rime 实测 |
| C | 具体例子「微信输入法」可用 | 未证实，有条件可行 | 低—中 | 微信输入法确为 TSF TIP（`wetype_tip.dll` + `CTF\TIP`），但 LiberNT 仓库/issue 中零记录，外围依赖多 |

**综合判定：传闻应理解为「B 真、C 待证」。** 若传播者用微信输入法作为"现代输入法"的例子，其想表达的机制（TSF 输入法可安装并生效）是成立的；若字面断言微信输入法完整可用，则目前缺乏证据。

---

## 2. 证据链

### 2.1 LiberNT 侧：TSF 不是空中楼阁

出片分支为 `master`（2026-11-29 00:58 UTC 仍在提交，`7fb0c25e421e`）。注意 `main` 分支最后提交停在 2026-06-12，旧评估引用的 `main-nt10` 分支现已不存在；**本文所有源码结论均以 `master` 为准**。

`master` 树中输入法相关组件：

- `base/ctf/msctf/`（35 个文件）、`base/ctf/msctfime/`（34 个）、`base/ctf/ctfmon/`（11 个）、`base/ctf/cicero/`、`base/ctf/msutb/`
- `dll/cpl/input/layout_or_tip.c`：实现 `InstallLayoutOrTip`、`InstallLayoutOrTipUserReg`、`SetDefaultLayoutOrTip`、`EnumEnabledLayoutOrTip`，支持 `LANGID:{CLSID}{GUID}` 形式的文本服务条目
- `subsystems/win/win32k/user/imm32/`：完整 IMM32 栈（安装、加载、消息、组合串、候选、软键盘、IME 菜单）

关键 issue（均为仓库一手数据）：

| 编号 | 状态 | 内容要点 |
|---|---|---|
| #110 | 已合并 2026-10-30 | 用户安装的 Google Japanese Input / Mozc 通过 TSF 与 CUAS 工作：激活、假名输入、转换、上屏、组合窗口、候选窗口；修改覆盖 msctf、msctfime、input.dll 等，并在 Windows 11 24H2 与 LiberNT 双环境逐项测试 |
| #426 | 已关闭 | `InstallLayoutOrTip` 安装 TIP 时按 Windows 11 语义写 `CTF\SortOrder\AssemblyItem`，并正确处理用户级 `Enable` |
| #430 | 已关闭 | 输入语言对话框开始列出已注册的 TSF 文本服务；此前"只能通过代码调用 InstallLayoutOrTip 才能装回来" |
| #454 | 已关闭 | 每个使用 TSF 的线程都创建/激活文本服务；修复只有第一个线程能输入日文的问题 |
| #758 | **仍开放**（2026-11-24 提出） | 「需求中文简体输入法」；维护者回复 "will call our chinese friend for that!"；评论者指出 "Actually Supporting TSF is enough. Rime can utilize that" |

**推论**：#758 说明 LiberNT **没有内置中文输入法**，但社区已认识到"支持 TSF 即可让第三方中文输入法可用"。这与传闻的措辞高度一致，也说明该说法更可能是对 TSF 能力的转述，而不是微信输入法被官方适配过的证明。

### 2.2 第三方实测佐证

- EDK Piepaint，《Libre NT 作業系統體驗》，2026-10-18：在 QEMU x86 镜像上「支援簡體中文和正體中文。然而系統並未內建中文輸入法，需要使用者自行安裝」，作者安装 Rime（中州韵）输入法并可用。
- Rime Windows 前端 Weasel 在新版本中仅保留 `WeaselTSF/` 目录，旧 `WeaselIME`（IMM 路径）已于 2026-02 移除，且 README 标注适用于 Windows 8.1–11。因此 2026-10 的这份成功记录，实质上是 **TSF 输入法在 LiberNT 上可用** 的旁证。

### 2.3 微信输入法侧：TSF 身份成立，外围依赖未验证

可交叉印证的事实：

- 第三方技术文章与输入法管理工具截图均显示微信输入法注册为 `HKLM\SOFTWARE\Microsoft\CTF\TIP\{86598FB9-66A2-…}`，模块名为 `wetype_tip.dll`，语言 Profile 位于 `0x00000804`（简中）。这是 TSF TIP 的标准注册形式。
- 同一文章描述其进程结构：Session 0 服务 `wetype_service.exe` → `wetype_server.exe`（TSF 通信/语音）→ `wetype_renderer.exe`（Flutter 候选框/浮窗），另有 `wetype_update.exe`；云同步、语音转写、AI 助手等功能依赖网络与 Windows 权限模型（如 ConsentStore 麦克风授权）。
- 官网 z.weixin.qq.com 显示 Windows 版最新为 3.0.3（2026-11 下旬），未列出具体系统架构要求；第三方下载站标注 32/64 位通用。

**判断**：基础拼音链路（TIP 注册 → 键盘按键 → 组合/候选 → 上屏）与 Mozc/Rime 走的是同一套已验证机制，因而"能装、能打"具备现实基础。但服务启动、Flutter 窗口、云同步、语音/AI 是否能在 LiberNT 上完整工作，目前**没有任何证据**；尤其 ConsentStore、UWP 权限、现代服务宿主等是 LiberNT 尚未被输入法场景覆盖的区域。

> 证据质量说明：CTF TIP GUID 在两篇独立文章中一致，可信度中等；进程结构与权限细节来自单一二手技术文章，仅作风险提示，不作为定论。

---

## 3. 与既有静态评估的关系

旧文档 `PORTABILITY-ASSESSMENT.md` 的总评「中等偏高可行」**维持不变**。本次补遗的影响如下：

- **增强项**：TSF 栈的可用性从"代码存在"提升为"有端到端实测（Mozc/Rime）"。这降低了"LiberNT 输入栈整体不成熟"的系统性风险。
- **不变项**：RosPinyin 是 IMM32 `.ime`，与 TSF 是两条并行路径。Mozc/Rime 能跑**不能推导出**我们的 16 导出 `.ime` 无需改造；旧文档 §3.3 的 A–H 项仍然有效。
- **已复核项**：出片分支 `master` 的 `subsystems/win/win32k/user/imm32/install.c` 仍保留 `Imm32WriteImeLayout` 写 `HKCU\Keyboard Layout\Preload`、`ImmInstallIMEW` 末尾 `LoadKeyboardLayoutW(..., KLF_REPLACELANG)`、`HandleToUlong + L"%08X"` 序列化 HKL。旧文档 §2.2 的"Preload 红线重验"结论在最新出片分支上依然成立。
- **修正项**：旧文档记录的代码路径基于 `main-nt10`（现已不存在）与 2026-11-17 快照；当前应统一引用 `master`。`main` 已滞后，不应作为证据源。

---

## 4. 对项目的决策建议

### 4.1 主线不变

继续按旧文档 §6 的阶段 0→3 推进 IMM32 路线（i386 低成本探针 → amd64 构建 → 安装器改造 → 双机验收）。传闻不构成改变主线的理由：它证明的是别人的 TSF 输入法可用，而不是我们的 IMM32 包可免测。

### 4.2 把 TSF 从"非目标"升级为"条件触发的观察项"

项目文档目前把 TSF 列为明确非目标（G6）。根据新证据，建议把触发条件写实：

- 触发条件：LiberNT `master` 上 TSF 端到端可用（已满足，#110/#430/#454）；且项目决定把 LiberNT amd64 纳入正式支持矩阵。
- 触发后的动作：另立轮次，评估用现有引擎（纯 C++、平台无关）加一层 `ITfTextInputProcessor` 壳，而不是把 IMM32 `.ime` 直接丢弃。
- 不触发时：维持 IMM32 + ReactOS 主线，仅跟踪上游。

> 2026-11-29 补充：针对"本项目同时兼容 IMM32 与 TSF"的可行性分析见 [DUAL-STACK-FEASIBILITY.md](DUAL-STACK-FEASIBILITY.md)。结论：代码库双前端可行（引擎/数据/键策略可复用，新增 TSF COM 适配层），但属 G6 触发后的新项目，不进 v1.0 关键路径。

### 4.3 微信输入法的定位

将其作为 **TSF 兼容性压力测试用例**，而不是验收目标。若 owner 手工实测成功，可作为"LiberNT 现代输入法生态"的强证据；若失败，需先区分是基础 TIP 链路失败，还是外围服务/Flutter/云功能失败——前者会动摇传闻，后者只是该产品的额外依赖问题。

### 4.4 建议的实机验证顺序（owner 手工操作，助手只做只读抓图与记录）

1. 起 LiberNT amd64 VM，确认 `input.dll` 能列出已注册文本服务（对应 #430）。
2. 先用已被官方验证过的 Mozc 走一遍"添加布局/输入法 → 记事本输入"，建立基线。
3. 再装微信输入法，记录安装器是否成功注册 `CTF\TIP`。
4. 在输入语言/布局界面添加简中微信输入法，尝试拼音输入、候选、翻页、上屏。
5. 分别记录：基础输入是否可用；候选框是否显示；设置面板/云同步/语音是否可用。
6. 用 HMP `screendump` 留证，按项目纪律不做键鼠注入。

---

## 4.5 必要性判断：用户已有可用输入法，还要移植吗？

**结论：对终端用户"不必要"，对项目"不是必选项，而是一份低成本战略期权"。不建议把 LiberNT 移植放进 v1.0 关键路径。**

| 视角 | 判断 | 说明 |
|---|---|---|
| 终端用户（LiberNT 上已能装 Rime/Mozc） | 不必要 | 用户要的是"能打中文"，这一点已被别的输入法满足；再装一个 RosPinyin 不增加用户价值 |
| 项目使命 | 不在范围内 | 章程写死"为 ReactOS 提供原生简体中文拼音输入法"，产品形态为独立软件包；README 明确 GUI 安装器只在 `ProductName == "ReactOS"` 时放行，`libernt` 会被拒绝 |
| 工程机会成本 | 当前不划算 | M4 的 6082 stable 对照、M5 整句、M6 设置、M7 遗留场景、M8 收尾尚未完成；64 位构建 + 安装器改造 + 新 VM 矩阵是真金白银的成本 |
| 长期战略 | 值得保留为期权 | ReactOS 0.4.16 有 CORE-20720 蓝屏且 64 位长期滞后；LiberNT 更活跃且面向现代 NT。若 ReactOS 路线停滞，一份已验证的移植方案是保险 |

与现有输入法的能力差异（仅说明"差异"，不夸大必要性）：

| 维度 | RosPinyin | Rime / Weasel | 微信输入法 |
|---|---|---|---|
| 许可 | MIT | GPLv3 | 闭源 |
| 架构 | IMM32 `.ime`，无 TSF 依赖 | TSF TIP | TSF TIP + 服务进程 |
| 云/账号/遥测 | 无 | 无（可离线） | 有（可单机模式） |
| ReactOS 0.4.16 可用性 | 是（本项目验收目标） | 否（TSF 缺失） | 否 |
| LiberNT 已验证 | 否 | 是（第三方实测） | 未证实 |
| 特色 | v=ü、`[快]/[全]` 字形、CC-CEDICT 词组、确定性 dat | 高度可定制方案 | 跨设备同步、AI/语音 |

**"已有可用输入法"削弱的是用户侧必要性，不是工程侧可行性。** 真正会让移植变得必要的触发条件只有四个：

1. ReactOS 64 位长期停滞，且 0.4.16 的 CORE-20720 蓝屏无法在验收路径上规避；
2. LiberNT 稳定到成为主要目标平台，且出现明确的 RosPinyin 移植需求；
3. 决定走 TSF TIP 路线——此时引擎可复用，移植成本显著下降；
4. v1.0 之后进入维护模式，有空闲算力做平台扩展。

**当前建议动作**：不启动移植；把 `PORTABILITY-ASSESSMENT.md` 和本文作为"待触发方案"维护；在 README 或 issue #758 中客观说明"LiberNT 用户可使用 Rime 等 TSF 输入法"，避免社区误以为本项目是唯一选择；待上述任一触发条件出现，再执行旧文档 §6 的阶段 0 探针。

## 5. 未决问题

1. 微信输入法的 `wetype_tip.dll` 在 LiberNT 上能否完成 COM 注册与 TSF Profile 注册（其安装器可能调用 `InstallLayoutOrTip` 之外的 Windows 专有 API）。
2. 其 Session 0 服务能否在 LiberNT 的服务宿主下启动；`wetype_renderer.exe` 的 Flutter/GPU 依赖能否被 WDDM 栈满足。
3. 简中 LANGID 下 `preload` 与 `CTF\SortOrder` 的交互，是否会出现与 #426 已修复的日语场景不同的行为。
4. 若基础输入可用，候选框定位（`ITfContext` / `GetTextExt`）在 DWM 合成桌面下是否与 Mozc 表现一致（#110 已修 Mozc，未必覆盖所有实现）。

---

## 6. 证据来源

- LiberNT 官网：<https://libernt.com/zh-hans>
- LiberNT 仓库（出片分支）：<https://github.com/LiberNT/LiberNT/tree/master>
- Issue #758：<https://github.com/LiberNT/LiberNT/issues/758>
- PR #110：<https://github.com/LiberNT/LiberNT/issues/110>
- PR #426 / #430 / #454：<https://github.com/LiberNT/LiberNT/issues/426>、<https://github.com/LiberNT/LiberNT/issues/430>、<https://github.com/LiberNT/LiberNT/issues/454>
- 源码：`base/ctf/msctf/inputprocessor.cpp`、`dll/cpl/input/layout_or_tip.c`、`subsystems/win/win32k/user/imm32/install.c`（均为 `master` 分支，2026-11-29 读取）
- 第三方体验报告：<https://blog.cloudflare88.eu.org/posts/libre-nt-introduction>（2026-10-18）
- Weasel（Rime for Windows）：<https://github.com/rime/weasel>
- 微信输入法官网：<https://z.weixin.qq.com/>
- 微信输入法 TSF/进程结构二手分析：hqwc.cn《微信输入法 Win+Ctrl 语音输入没反应》及 InputCtrl 输入法列表截图（两处独立来源交叉印证 CTF TIP GUID）
- 本仓库：`libernt/PORTABILITY-ASSESSMENT.md`、`ime/rospinyin.def`、`framework/platform/win32/imm32/imm_entry.cpp`、`tools/install-rospinyin/install.cpp`

> 本文所有源码与 issue 结论均可通过上述链接复核；微信输入法的具体行为仍需实机验证，不应据本文直接下"可用"或"不可用"的最终结论。
