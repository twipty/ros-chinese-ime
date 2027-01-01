# 文档地图（docs/）

> 本仓库的工程文档全部在 `docs/` 下，本文件是**唯一索引**。
> 根目录只允许出现 `README.md`（项目门面）、`LICENSE`、`NOTICE.txt`（法律声明）
> 和 `CMakeLists.txt`（构建入口）——其余 `.md` 一律不进根目录。
> 这套规则由 `tools/check_docs.py` 强制（CI 里跑），新增文档不登记进本索引就会失败。

## 1. 先读什么

| 你要做什么 | 读这一串 |
| --- | --- |
| 第一次接手这个项目 | [项目总览](projectoverall.md)（根目录 `README.md` 是简短门面）→ [HANDOVER §1–§3](handover/HANDOVER.md) → [PLAN §3](plan/PLAN.md) → 当前里程碑报告 |
| 每轮开工前对齐状态 | [PLAN §3 进度](plan/PLAN.md)、[ROADMAP 退出标准](plan/ROADMAP.md)、[HANDOVER §3 状态表](handover/HANDOVER.md) |
| 准备发版 / 打 tag | [HANDOVER §12](handover/HANDOVER.md) + 先写 `docs/releases/<product>/<tag>.md`（`pipa-*` 枇杷 / `rubus-*` 悬钩子） |
| 要动字体、字形、生僻字 | [font/](font/) 整个目录；**先看 [FONT-PLAN-REVIEW](font/FONT-PLAN-REVIEW.md)，那是裁决** |
| 要动框架结构 / 想移植平台 | [reviews/](reviews/) |
| 想验证"某个改动是否合规" | 跑 `python3 tools/check_m1.py`（Win32 平台契约闸门）+ `python3 tools/check_core.py`（A0-7 核心跨平台契约，8 项），不要靠读文档判断 |
| 要接入 / 替换输入法图标 | [icos/README.md](icos/README.md)：两枚 ICO 的规格与十个 PNG 的场景用法；UI 图标设计稿在 [icos/ui-icons/UI-ICON-SPEC.md](icos/ui-icons/UI-ICON-SPEC.md) |
| 要改工具条 / 软键盘 / 设置界面 | [UI-ICON-REQUIREMENTS.md](plan/UI-ICON-REQUIREMENTS.md)：三块 UI 的图标清单、状态语义、全键盘布局与解耦裁定；设计稿对照见 [UI-ICON-SPEC.md](icos/ui-icons/UI-ICON-SPEC.md) |

## 2. 目录约定

| 目录 | 放什么 | 生命周期 | 使用时机 |
| --- | --- | --- | --- |
| `plan/` | 计划与路线：里程碑拆解、退出标准 | **活文档**，随进度持续改 | 每轮开工必读，改完必更新 |
| `handover/` | 交接手册、变更日志 | 活文档（追加为主） | 开工对齐、收工登记、发版前查流程 |
| `milestones/` | 阶段报告：结论、证据、已知限制 | **只读**，阶段结束后不再改（勘误另起注记） | 回溯"当时为什么这么定" |
| `font/` | 字体与字形专题：评估、两个候选方案、裁决、落地计划 | 阶段内活、定案后只读 | 做 F 里程碑时整目录读 |
| `reviews/` | 跨切面评估：框架路线、平台可移植性 | 只读 | 做架构或移植决策前 |
| `releases/` | 两个产品通道各一子目录（`pipa/`、`rubus/`），每个 tag 一份说明 | 追加，**一个 tag 一个文件** | 由 CI 与版本门禁按 tag 前缀机器读取，不要改名或移动 |
| `icos/` | 两款输入法图标的用法与规格说明，`ui-icons/` 存工具条/软键盘 UI 图标设计稿与源资产 | 活文档，随图标替换更新 | 接入托盘 / 工具条 / 按钮图标前 |

## 3. 文件索引（全量）

### 项目总览

| 文件 | 内容 |
| --- | --- |
| [projectoverall.md](projectoverall.md) | 原根目录 `README.md` 全文归档：项目章程、立项依据、目标与非目标、技术基线、数据与许可证、M0–M2 历程与框架抽取记录（历史只读，现状以本索引所列活文档为准） |
| [DEFECTS.md](DEFECTS.md) | L1 局部缺陷及修复清单：分级判据、逐条根因、修复范围、验证证据与当前状态；L2 跨域缺陷走 dev-loop，不在此登记 |

### plan/ — 计划与路线

| 文件 | 内容 |
| --- | --- |
| [PLAN.md](plan/PLAN.md) | 总计划：M0–M8 里程碑分项、当前状态、F 字形里程碑（§12）、横切与并行工作统一排期（§13） |
| [ROADMAP.md](plan/ROADMAP.md) | 路线图与每个里程碑的退出标准（含 M2 首次实测注记、横切并行泳道） |
| [CROSSCUTTING-SCHEDULE.md](plan/CROSSCUTTING-SCHEDULE.md) | 非 xingma 横切与并行工作详表：K0 锚点、P1–P14 排期、G1–G7 门控、并行关系图与估时口径 |
| [INTERFACE-STATUS.md](plan/INTERFACE-STATUS.md) | 契约头文件的 status（freeze/candidate/draft）清单与门禁断言：draft 不得进 .def 导出（P5） |
| [PLAN-MODULARIZATION.md](plan/PLAN-MODULARIZATION.md) | 框架抽取（引擎宿主 / UI / 工具条独立成可复用模块）的分步计划 |
| [PLATFORM-ABSTRACTION-PLAN.md](plan/PLATFORM-ABSTRACTION-PLAN.md) | 面向 HaikuOS 等第二平台的 framework 抽象化改造清单：X4 触发判定、平台污染点、Haiku 机制映射、A0–A4 文件级修改与门禁 |
| [HAIKU-IME-PLAN.md](plan/HAIKU-IME-PLAN.md) | HaikuOS 版输入法端到端计划：以 A0 为起点，补 A0.5（Scheme 的 IMM32 窗口类名契约收口）与 A5（配置/打包/发布），阶段 A1–A5、测试策略、V1–V8 验收序列与风险登记 |
| [HAIKU-IME-REFERENCE.md](plan/HAIKU-IME-REFERENCE.md) | Haiku 既有输入法参照分析（不引用第三方代码）：BeCJK（HaikuPorts 官方入库范式）与海酷拼音（跨平台同引擎 + 自发布 hpkg）的实现机制、安装布局、软件包入库路径，及对 RosPinyin A2–A5 的启示 |
| [RUBUS-UI-SYNC-PLAN.md](plan/RUBUS-UI-SYNC-PLAN.md) | 基于 pipa `67058fa` 基线快照的 rubus（悬钩子/RosXingMa）UI 同步计划：可复用内容抽象化、框架层装配对齐、非 Win32 预适配，含 S0–S4 阶段门与风险登记；pipa 侧 U6 已 12-06 双机验收、R23 已 12-08 收口，rubus 侧 S3 仍需独立验收 |
| [DAT-FORMAT-V2.md](plan/DAT-FORMAT-V2.md) | **码表 dat 统一格式 v2 冻结规范（拼音侧落地文本）**：80B 自描述头 / 24B 条目 / 16B 编码项 / `flags` bit1 = tier、v1 完全不兼容、拼音三条校验红线；上位文本见 `xingma/docs/glyph-tier/UNIFIED-DAT-FORMAT.md` |
| [COMPATIBILITY-TEST-PLAN.md](plan/COMPATIBILITY-TEST-PLAN.md) | 兼容性与可用性测试计划：平台/应用控件/输入功能/数据字体/稳定性五轴用例，C0–C3 兼容性等级与 U0–U2 可用性等级，6081+6082 成对验收口径 |
| [UI-ICON-REQUIREMENTS.md](plan/UI-ICON-REQUIREMENTS.md) | 工具条/软键盘/设置界面的图标与交互需求：7 枚工具条图标状态语义（含独立中英标点按钮）、搜狗式全键盘 13 页符号菜单、一键双符号、全半角与中英标点解耦裁定、设置去重清单 |
| [DEF-030-COMPAT-COMMIT-PLAN.md](plan/DEF-030-COMPAT-COMMIT-PLAN.md) | DEF-030 兼容优先修复方案（已实施，2026-12-18）：腿 A 提交改走 IMM32 标准 `WM_IME_COMPOSITION + GCS_RESULTSTR`（写 IMC 组合串，覆盖 Firefox/Chromium/GTK/SDL/AWT/Tk/Qt 且经 DefWindowProc 覆盖原生控件）；腿 B 锚点先 `IMR_QUERYCHARPOSITION` 查询再回退 `GetCaretPos`；含 ReactOS imm32 能力核验、代码落点、风险兜底与门禁 |
| [DEFERRED-BACKLOG.md](plan/DEFERRED-BACKLOG.md) | 待排期与未落计划事项总账（2026-12-25；2027-01-01 回写 U1/M6-F2 已实现并收口；P2 轮 O9/O10 覆盖安装已知坑已实现并收口，新登记「GUI 文津提示按态显示」候选）：A 层登记不排期（M6-F1、F3–F8、G1–G7）、B 层已排号未开始、C 层挂起/待裁决、D 层贯穿开放、E 层文档债与维护纪律 |

### handover/ — 交接与历史

| 文件 | 内容 |
| --- | --- |
| [HANDOVER.md](handover/HANDOVER.md) | 交接手册（最大的一本）：状态表、操作手册、踩坑记录 §11.x、发版与验收流程 §12 |
| [CHANGELOG.md](handover/CHANGELOG.md) | 变更日志：按版本记录行为变化、门禁变化、新增文档 |

### milestones/ — 阶段报告

> **路径按当时的结构记，不回填。** 2026-11-18 的 X1 目录归位把 `framework/host/` 与
> `framework/ui/` 移到了 `framework/platform/win32/{imm32,ui}/`；本目录与 `reviews/` 里的
> 旧路径**故意保留原样**，因为它们记录的是"当时代码长什么样"。要看当前路径，查
> `framework/README.md` 或直接用 `git ls-files`。

| 文件 | 内容 |
| --- | --- |
| [M0-REPORT.md](milestones/M0-REPORT.md) | M0 实测报告：蓝本崩溃根因、BSOD 0xF4、上游许可证变更、四条红线的由来 |
| [M0-REDLINE-REVIEW.md](milestones/M0-REDLINE-REVIEW.md) | 四条 M0 红线逐条复核与降级记录（§13） |
| [M1-REPORT.md](milestones/M1-REPORT.md) | M1 报告：16 个 IMM32 导出、安装器分步注册、VM 实机结论 |
| [m2/M2-REPORT.md](milestones/m2/M2-REPORT.md) | M2 报告：结论、交付物、10 条根因修复、已知限制 |
| [m2/M2-ACCEPTANCE.md](milestones/m2/M2-ACCEPTANCE.md) | 15 项真机验收操作单（含判定口径，唯一能在真机暴露 ABI 缺陷的用例在这） |
| [m2/M2-REMAINING.md](milestones/m2/M2-REMAINING.md) | M2 剩余事项与优先级（现全部关闭） |
| [m2/M2-DATA-PLAN.md](milestones/m2/M2-DATA-PLAN.md) | 数据源选型、声调与 `ü` 的规范形、规模核算 |
| [m2/M2-EXIT-GAP.md](milestones/m2/M2-EXIT-GAP.md) | M2 距离准出的逐条对照与三条记录缺口 |

### font/ — 字体与字形专题

| 文件 | 内容 |
| --- | --- |
| [FONT-PLAN-REVIEW.md](font/FONT-PLAN-REVIEW.md) | **裁决**：全量字形（A）与最少字体（B）的取舍，B 取代 A 作实施依据；含待决策点 D-F1。（2026-11-19：F 里程碑改为分级码表+全字形开关，本文阶段表作废，见 plan/ROADMAP.md §F） |
| [MINIMAL-FONT-SET-PLAN.md](font/MINIMAL-FONT-SET-PLAN.md) | 方案 B（实施依据）：最小字体集、实测覆盖率与体积 |
| [FULL-GLYPH-COVERAGE-PLAN.md](font/FULL-GLYPH-COVERAGE-PLAN.md) | 方案 A（已被取代）：全量字形覆盖推算；§6 非 BMP 渲染退路仍有效 |
| [FONT-BUNDLING-ASSESSMENT.md](font/FONT-BUNDLING-ASSESSMENT.md) | 是否捆绑字体的早期评估：体积、授权、P1/P2 风险清单（针对 16 MB 全量 CJK；RoseSymbol 的结论见下条） |
| [ROSE-SYMBOL-FONT.md](font/ROSE-SYMBOL-FONT.md) | **M6 软键盘符号字体交付链**：216 KB 子集、OFL 独立授权单元、入仓文本头、双线 GUI 自动安装/卸载、release 资产与门禁；含旧评估为何不再否决的理由 |
| [WENJIN-PACK.md](font/WENJIN-PACK.md) | **F-T4 可选字体包**：文津 v2.100 三件套（57,009,988 B）的固定输入与 sha256、100% 覆盖 dat 的实测、OFL 1.1 保留字体名约束（原样分发 ≠ 子集化）、可复现打包脚本用法 |
| [RARE-CHAR-AND-GLYPH-SOLUTION.md](font/RARE-CHAR-AND-GLYPH-SOLUTION.md) | 生僻字与字形过滤的完整方案：rank 语义、渲染可见性、入口策略 |
| [GLYPH-PROBE-GUEST-STEPS.md](font/GLYPH-PROBE-GUEST-STEPS.md) | P1 验证阶段：guest 内 GDI 字体族名回退探测工具的手工步骤与数据判读表（先验证、不实现） |

### reviews/ — 跨切面评估

| 文件 | 内容 |
| --- | --- |
| [FRAMEWORK-ROUTE-A-REVIEW.md](reviews/FRAMEWORK-ROUTE-A-REVIEW.md) | 框架路线 A 的评审：可复用宿主 / UI 模块的边界与代价 |
| [PORTABILITY-UPSTREAM-64BIT-ARM64.md](reviews/PORTABILITY-UPSTREAM-64BIT-ARM64.md) | 上游 64 位与 ARM64 可移植性评估（与 libernt 自研分支区分，结论不可互换） |
| [ARCH-AUDIT-VERIFICATION.md](reviews/ARCH-AUDIT-VERIFICATION.md) | 架构审计的逐条复核：13 条结论的判定、3 处需修正、3 条审计漏项、与 X1–X4 的映射 |
| [GUI-INSTALLER-FP-AND-WINDOWS-GUARD.md](reviews/GUI-INSTALLER-FP-AND-WINDOWS-GUARD.md) | GUI 安装器杀毒误报与非白名单平台误装防护评估 |
| [WINDOWS-GUI-COMPATIBILITY-ASSESSMENT.md](reviews/WINDOWS-GUI-COMPATIBILITY-ASSESSMENT.md) | P3 Windows GUI 兼容性评估（不登记白名单，Windows 仍走 CLI） |
| [TOOLBAR-P9-READINESS-ASSESSMENT.md](reviews/TOOLBAR-P9-READINESS-ASSESSMENT.md) | P9 状态工具条与软键盘开工前置评估（v1.2）：前置已满足可开工、M5 并行边界、非 Win32 移植的分层约束（不重构，新增窄接口+平台后端） |
| [NAME-RARE-CHAR-COVERAGE.md](reviews/NAME-RARE-CHAR-COVERAGE.md) | 两款输入法对中国人姓名冷僻字的覆盖评估：规范三级字 1605 / 媒体实证 80 字，入表≠默认可达；含可复现脚本与补字优先级 |
| [NAME-RARE-CHAR-VURLS-CHECK.md](reviews/NAME-RARE-CHAR-VURLS-CHECK.md) | 用 name.vurls.cn 真实登记清单复核：站点 686 正式字 + 352 PUA，媒体样本高估可用性；枇杷 [全] 87.3% / [快] 4.1%，悬钩子 86 版 6.7% / 98 版 100% |
| [NAME-CHAR-FILL-AND-WEIGHT-PLAN.md](reviews/NAME-CHAR-FILL-AND-WEIGHT-PLAN.md) | 姓名生僻字补字与中间权重方案：补 42 字（支付宝 Z 字库 37 + vurls 真实个案 5）、690 字赋 rank=500000（真实字频之后、无字频之前），含 mkdat 改动与验证口径 |
| [NAME-UNCOVERED-AUDIT.md](reviews/NAME-UNCOVERED-AUDIT.md) | 未入字库核查：枇杷缺 632 / 形86 缺 1323 / 形98 全覆盖；补字表仅覆盖缺口 6.6%，大头卡在无读音（扩展I 522 字）；含补字漏收 5 个真实个案字的修正 |
| [NAME-ZDIC-READING-FILL.md](reviews/NAME-ZDIC-READING-FILL.md) | 汉典网补全无音字读音：523 字中 226 字查到带调读音（直接 137+源字类比 88+变体 1），补字表 42→268 字，枇杷扩展 I 覆盖 15.9%→52.4%；含抓取/解析/对接脚本与验证 |
| [NAME-MULTISOURCE-READING-PROBE.md](reviews/NAME-MULTISOURCE-READING-PROBE.md) | 剩余 298 个扩展 I 无音字的多源探源：康熙字典不可能收录（早 308 年）、Unihan 变体链仅补回 1 字、可达字典均无拼音；结论为公开源已穷尽，52.4% 是上限，其余需商业授权 |
| [WIN32-GUI-IME-COMPATIBILITY-SURVEY.md](reviews/WIN32-GUI-IME-COMPATIBILITY-SURVEY.md) | 各 Win32 GUI 框架 IME 提交与定位机制调研（源自 DEF-030）：逐框架上游源码物证判定「靠 `WM_IME_CHAR` 还是 `GCS_RESULTSTR` 上屏」「是否给系统 caret 或要求 `IMR_QUERYCHARPOSITION`」；结论为不上屏是通病（Firefox/Chromium/GTK/SDL/AWT），定位问题是 Firefox 特性 |
| [U-MODE-RESEARCH.md](reviews/U-MODE-RESEARCH.md) | U 模式（部件拼音组字/笔画输入）全面调研（2026-12-25，供 U1/M6-F2 的 S0 澄清；已于第 21 轮落地首版、S0–S4 已过）：主流输入法交互规则对照、开源拆字/IDS/笔顺数据源与许可证矩阵、RosPinyin 架构接入设计与 PLAN §14 五项待答建议 |

### releases/ — 发版说明

单仓库双产品通道：`pipa/` = 枇杷 / RosPinyin，`rubus/` = 悬钩子 / RosXingMa。
tag 前缀决定说明所在目录，由 `tools/check_release_version.py` 强制。

#### pipa/ — 枇杷（RosPinyin）

| 文件 | 内容 |
| --- | --- |
| [alpha0.0.2.md](releases/pipa/alpha0.0.2.md) | alpha0.0.2 的发布说明（CI 用它作为 release notes） |
| [alpha0.0.3.md](releases/pipa/alpha0.0.3.md) | alpha0.0.3 的发布说明（M3 中文标点逐键验收；CI 用它作为 release notes） |
| [alpha0.0.4.md](releases/pipa/alpha0.0.4.md) | alpha0.0.4 的发布说明（自包含 GUI 安装器候选，已发布 prerelease） |
| [v0.1.0.md](releases/pipa/v0.1.0.md) | v0.1 正式发布说明（已发布正式 release；仅含安装、使用与字体依赖） |
| [alpha0.1.1.md](releases/pipa/alpha0.1.1.md) | alpha0.1.1 发布说明（M4 词组库内嵌必装 + SHA-256 双校验；CI 用它作为 release notes） |
| [alpha0.1.2.md](releases/pipa/alpha0.1.2.md) | alpha0.1.2 发布说明（Enter 原文上屏；CI 用它作为 release notes） |
| [pipa-v0.1.2.md](releases/pipa/pipa-v0.1.2.md) | v0.1.2 正式发布说明（M4 词组库内嵌必装 + M5 整句输入与自学习；6081/6082 双机实机验收通过） |
| [pipa-v0.2.1.md](releases/pipa/pipa-v0.2.1.md) | v0.2.1 正式发布说明（M6 U6 软键盘重构与双机验收、RoseSymbol 全码点覆盖；DEF-010 反引号 VK 映射修复） |
| [pipa-v0.2.2.md](releases/pipa/pipa-v0.2.2.md) | v0.2.2 正式发布说明（ArtCraft 工具栏矢量重绘双构建同步、GUI 安装器集成 RoseSymbol 软键盘字体、LiberNT TIP 线补齐、M7 兼容性矩阵 6082 侧退出判据达成） |
| [pipa-v0.2.3.md](releases/pipa/pipa-v0.2.3.md) | v0.2.3 正式发布说明（DEF-030 标准 WM_IME_COMPOSITION/GCS_RESULTSTR 提交与 IMR_QUERYCHARPOSITION 锚点、DEF-028 软键盘「其他」抬键弹出、DEF-029 payload 门禁） |

#### rubus/ — 悬钩子（RosXingMa）

| 文件 | 内容 |
| --- | --- |
| [rubus-v0.1.0.md](releases/rubus/rubus-v0.1.0.md) | 悬钩子首个里程碑 0.1.0（对应历史 tag `Rubus-v0.1.0`，2026-11-29 起统一小写前缀） |
| [rubus-v0.2.0.md](releases/rubus/rubus-v0.2.0.md) | 0.2.0 正式发布说明（共享 UI 同步、S0 三项裁决、软键盘缓存与 L1 中文 UI 字体回退修复；6081/6082 双档回归） |
| [rubus-v0.2.1.md](releases/rubus/rubus-v0.2.1.md) | 0.2.1 正式发布说明（共享 UI 的 DEF-010 反引号 VK 映射修复；22 条 static_assert 防漂移 + 全键位单测） |
| [rubus-v0.2.2.md](releases/rubus/rubus-v0.2.2.md) | 0.2.2 正式发布说明（ArtCraft 工具栏矢量重绘、GUI 安装器集成 RoseSymbol 软键盘字体、DEF-011 卸载残留修复） |
| [rubus-v0.2.3.md](releases/rubus/rubus-v0.2.3.md) | 0.2.3 正式发布说明（共享层 DEF-030 标准提交/查询式锚点、DEF-028 软键盘「其他」抬键弹出） |

### icos/ — 输入法图标

| 文件 | 内容 |
| --- | --- |
| [README.md](icos/README.md) | `ico/` 目录两枚单帧 16×16 ICO 与十个 PNG（16/24/32/48/512）的清单、场景用法、色值与使用约束；含 2026-11-29 拼音枇杷 / 形码聚花果双切换、b64 真源与 DIB 帧候选稿 |
| [ui-icons/UI-ICON-SPEC.md](icos/ui-icons/UI-ICON-SPEC.md) | 七枚工具条图标 + 软键盘标题栏图标的双产品设计稿：状态语义、矢量几何、ArtCraft 母版（`.vectorcraft`）/SVG/18–288 px 六档位图资产与运行时落地；总览图 `ui-icon-sheet.png` |

### 留在原处的子系统文档（不归 docs/）

这些是代码说明书，跟着代码走比跟着文档库走更合理：

- `framework/README.md`、`framework/platform/win32/ui/README.md` — 框架层复用指南
- `pinyin/README.md` — 引擎层说明
- `libernt/PORTABILITY-ASSESSMENT.md` — libernt 自研分支的可移植性评估
- `libernt/DEVELOPMENT-PLAN.md` — LiberNT 移植执行层开发计划（IMM32 + TSF/TIP 双轨）：逐行修改清单、阶段门禁与 owner 待决项
- `libernt/ROUTE.md` — LiberNT 实测路线与各轮取证记录（T0→T2、逐轮修复与证据目录索引）
- `m0/vm/NOVNC-GUIDE.md`、`m0/vm/PRELOAD-PROBE.md`、`m0/vm/evidence/m2-acceptance/result.md` — 虚拟机操作与实测证据

## 4. 归置规则（新文档该放哪）

| 新文档是什么 | 放这里 |
| --- | --- |
| 会持续更新的计划 / 路线 | `plan/` |
| 操作手册、踩坑记录、变更日志 | `handover/` |
| 某个里程碑结束时的报告 | `milestones/<Mx>/` |
| 字体、字形相关的评估与方案 | `font/` |
| 跨切面的架构 / 平台评估 | `reviews/` |
| 某个 tag 的发版说明 | `releases/pipa/<tag>.md` 或 `releases/rubus/<tag>.md`（由 tag 前缀决定，一个 tag 一个文件） |
| `ico/` 图标资源的用法与规格 | `icos/README.md` |
| 讲某个代码目录怎么用 | 跟着代码走，放该目录下 `README.md` |

**三条硬规则**

1. 根目录不放文档（`README.md`、`LICENSE`、`NOTICE.txt`、`CMakeLists.txt` 除外）。
2. 新增或移动文档必须同步更新本索引，否则 `tools/check_docs.py` 失败、CI 红。
3. `docs/releases/<product>/` 被 `tools/check_release_version.py` 与 CI 的两条发布 job 按 tag 前缀直接读取，**不要改名、不要移动、不要放错目录**。

## 5. 引用约定

- **markdown 链接**用相对路径（`[X](../milestones/M0-REPORT.md)`），由 `tools/check_docs.py` 校验可解析。
- **行内代码里的路径**统一写仓库根相对形式：`` `docs/milestones/m2/M2-ACCEPTANCE.md` ``，便于全局检索。
- **裸文件名**（如 `HANDOVER.md §11.20`）允许出现在正文里，表示"按名字查"；实际位置以本索引为准。
- 引用小节号（`§11.20`）比引用行号可靠——行号会随编辑漂移。
