# 待排期与未落计划事项总账

> 基线：`main` = `19a7bc7`（2026-12-21）；盘点日 2026-12-25；**2027-01-01 第 21 轮 S4 回写 U1/M6-F2 已实现（见 §2）**；**2027-01-01 P1 小轮次登记观察项 O9 覆盖安装已知坑（见 §5.2，待裁决是否立项）**；**2027-01-01 第 22 轮 P1 S4：O10 并入 §5.2 O9 条目、§2 U1/M6-F2 行更新为已收口**；**2027-01-01 第 23 轮 P2 S4：O9/O10 已实现并收口（安装器 R3 自动关闭已加载布局，S8 实机闭环，见 §5.2）；新登记「GUI 文津提示按态显示」候选**；**2027-01-01 第 24 轮 P3 S4：「GUI 文津提示按态显示」（O-S8-2）已实现并收口（GUI 两表面按态文案 + 探测单点实现，见 §5.2）**。
> 本文把散落在 `PLAN.md` §14、`CROSSCUTTING-SCHEDULE.md` §6、`DEFECTS.md`、各支线计划与评审报告中的**未排期 / 未开工 / 挂起 / 待裁决**事项收拢为一份总账，便于开工前一次对齐。
> 本文是**索引与状态快照**，不替代各源头文档；源头更新后须同步回写本文与 [docs/README.md](../README.md)（否则 `tools/check_docs.py` 失败）。

## 1. 分层口径

| 层 | 含义 | 是否有人日 / 排期窗口 | 启动条件 |
|---|---|---|---|
| **A 登记但不排期** | 已记需求或触发条件，未过 dev-loop S0 澄清门 | 无 | owner 决定启动 → 先走 S0 澄清确认门 |
| **B 已排号未开始** | 有编号、排期窗口、退出判据与估时，状态为 ⬜ | 有 | 进入对应窗口并立轮次 |
| **C 挂起 / 待裁决 / 长期候选** | 缺陷尾巴、跨部门裁决、外部依赖或红线冲突 | 无或待定 | 对应裁决 / 前置条件满足 |
| **D 贯穿开放** | 周期性持续项，不按人日计 | 不按人日计 | 按周期执行 |
| **E 文档债** | 事项已落地但文档状态未回写 | — | 下次文档同步时清理 |

---

## 2. A 层：PLAN.md §14 待评估需求（U1 + M6-F1–F8）

来源：[PLAN.md](PLAN.md) §14。owner 2026-11-27 提出 U1，2026-11-30 M6 设置 UI 轮次扩充 8 项功能级设置项。M6 裁决「先搭 UI、功能先记下来、标记为待排期」，设置框对这 8 项只渲染**禁用占位 +「以下功能待排期（本轮不可用）」**，不接任何读写路径、不做假开关（`pinyin/src/scheme.cpp:318-326`、`framework/platform/win32/ui/settings_dialog.cpp:214-226`）。

> 9 行登记对应 8 项功能：U1 与 M6-F2 为同族需求，评估时合并。全部为**需求登记，不构成实现承诺**；任一项启动前按 dev-loop S0 走澄清确认门，并把 PLAN §14 对应行更新为「已排期」。**2027-01-01 更新**：U1 / M6-F2 已完成第 21 轮 dev-loop 并收口（S0–S8 全过；第 22 轮 P1 小轮次补安装器第 5 payload），A 层剩余 M6-F1、F3–F8。

| 编号 | 事项 | 行为描述 | 为何待排期（缺口） | 评估待答问题 |
|---|---|---|---|---|
| U1 / M6-F2 | **u 模式（部件/笔画组字）** | 对标搜狗 u 模式：`u` + `ri` + `yue` →「明」等按部件拼音组合拆字 | ~~仓库零实现~~ **已实现并收口（第 21 轮 S0–S8 全过；第 22 轮 P1 小轮次补安装器第 5 payload 与 O1/O3/O4/O5/O6/O8 收口，数据随安装器/CI 发布链分发）**：首版只做部件拼音，独立 `RPU1` dat + 按需加载 + 候选带调标注；宿主 `ctest` 36/36 + `check_m1` 236/236 + 6081/6082 成对实机通过；见 [U-MODE-RESEARCH.md](../reviews/U-MODE-RESEARCH.md) 与 `.devloop/rounds/U1-U模式部件拆字/` | ① 部件拆分数据来源、授权与体积；② 与组合串 / Enter 原文上屏 / Esc / 退格的状态机交互；③ 码表格式需新增段还是独立数据文件（参考 v2 80B 头契约）；④ 与 M5 整句、M4 词库的优先级；⑤ 宿主可测边界与 Windows-only 实机盲区。专项调研见 [U-MODE-RESEARCH.md](../reviews/U-MODE-RESEARCH.md) |
| M6-F1 | **双拼** | 声母/韵母各一键 | 需整套双拼键位方案 + 声母/韵母码表，仓库零实现 | 选哪套方案（自然码/搜狗/微软）、码表授权与体积、与全拼码表共存与切换语义、候选与整句解码如何适配 |
| M6-F3 | **v 模式符号** | `v` 起头进入符号/分类输入 | 需符号表与分类数据；当前 `v` 键仅作 `ü` 输入 | 符号表来源、与拼音 `v=ü` 的键位冲突裁决、符号页与 P9 软键盘是否共用数据 |
| M6-F4 | **自定义短语** | 缩写触发展开为用户短语 | 需短语存储格式、冲突管理与输入触发逻辑 | 与用户自学习词库（`rospinyin-user.dat`）是否共用文件、缩写触发键、导入导出格式 |
| M6-F5 | **简繁字符集** | 简繁输出切换 | 需繁体字表与简繁映射，当前仅简体码表 | 字表来源与授权、是否影响 `.dat` v2 格式（80B 头契约）、与字形 tier 0/1 过滤的关系 |
| M6-F6 | **导入/导出自学习词库** | 用户词库备份与迁移 | 需定义文件格式与版本、冲突合并策略 | 与 M5 用户词库二进制格式是否统一、跨版本兼容、覆盖/合并语义、导入损坏数据的校验 |
| M6-F7 | **拼音纠错 / 容错匹配**（智能纠错） | 常见误拼自动容错 | 仓库**零基础**：`pinyin.cpp:129-201` 只有声调归一化，无纠错/容错匹配 | S0 原误列「本轮实现」，S1 复核纠偏到待排期；纠错算法（编辑距离/常见误拼表）、误判代价与开关默认值 |
| M6-F8 | **模糊音**（z/zh、s/sh、l/n 等） | 平翘舌、前后鼻音等容错 | 仅加载期别名钩子（`code_table.cpp:470-474` 的 `KeyOfReading`），无运行期可切换路径 | 匹配层映射方案、与候选排序/词频打分的关系、与整句解码的交互；M6 本轮不改底层钩子 |

---

## 3. A 层：G1–G7 门控 / 未来触发项

来源：[CROSSCUTTING-SCHEDULE.md](CROSSCUTTING-SCHEDULE.md) §6。只登记触发条件，**不排人日**，触发时另立轮次。

| 编号 | 工作项 | 状态 | 触发条件 |
|---|---|---|---|
| G1 | X4 前端抽象 | 只立门，不排期 | 第二个前端消费者出现，或 `imm_entry.cpp` > 1,200 行，或 csrss 崩溃面成为真实痛感（任一）；触发后按最新代码重做 MANIFEST 逐文件处置，给 `on_key` 补 commit 输出通道 |
| G2 | 阶段 2：引擎/UI 挪出 csrss（进程隔离） | 不做 / 未排期 | 仅随 G1 重新评估；先证明确有第二个前端或 csrss 痛感 |
| G3 | C ABI 运行期插件工厂 | 由 X3 源码级接入替代 | 出现「第三方二进制、单独发版」需求才冻结 ABI；不得提前写接口 |
| G4 | 上游 64 位 / ARM64 兼容性 | 观察列表，不进 v1.0 支持矩阵 | CORE-18200 到「user-mode apps work」且 IMM32 启用有证据；阶段 0/1 已完成，剩余阶段 2/3 的注册/加载探针与双机验收 |
| G5 | Windows GUI 白名单登记 + 免费签名通道 | 本轮不做 / 可选 | 完成 5 项 Windows 真机最小验证，或误报成为真实阻塞；先验证清单，再谈 SignPath Foundation，不购买 EV/OV 证书 |
| G6 | TSF / Cicero 支持 | **LiberNT 专项已触发并推进**（ReactOS 仍不启用） | owner 2026-12-08 指令启动 IMM32 + TSF/TIP 双轨；T1/T2 已实机通过，后续 pipa/rubus 大版本 release 一并出 LiberNT 构建 |
| G7 | `tools/snapshot_sizes.py` | 不排期 / 可选 | X4 触发需重做 MANIFEST 时；优先把行数并进 `ctest` / `check_m1` 输出 |

---

## 4. B 层：已排号但 ⬜ 未开始

| 编号 / 事项 | 排期窗口 | 估时 | 退出判据 / 说明 | 出处 |
|---|---|---|---|---|
| **P5** 接口状态标记 | 与 P1 同期，X4 门之前 | 0.5 人日 | 头文件 `status: freeze \| candidate \| draft`，`check_m1` 新增断言、draft 接口零 DLL 导出 | [CROSSCUTTING-SCHEDULE.md](CROSSCUTTING-SCHEDULE.md) §3 |
| **P13** 卸载 + 安全模式救援文档 | 随 M8 交付 | 0.5–1 人日 | 卸载幂等、救援步骤可在 guest 复现；Release 说明含升级警示 | 同上 §5 |
| **P14** 异常退出回归与字体包收口 | 并入 M8 9.1 / 9.3 | 计入 M8 | 断电/杀进程后词库、设置、工具条状态不损坏；字体包随发行说明给出获取路径 | 同上 §5 |
| **M8 收尾与发布** | v0.3 之后 | 2–4 周 | 全量测试、双语文档、发行工程、RAPPS 收录、CORE-19268 汇报、ReactOS 论坛与社区新闻稿；「新用户下载到输入成功 ≤ 10 分钟、无隐藏前置步骤」 | [ROADMAP.md](ROADMAP.md) §M8、[HANDOVER.md](../handover/HANDOVER.md) §3 |
| **xingma/ W1 编码** | 未排期（被横切总表明确排除） | — | `ShapeScheme`/`ShapeStore`/`ShapeDatLoader`；规划与文档已完成，框架侧缺口全部关闭，可直接复用宿主层 | [HANDOVER.md](../handover/HANDOVER.md) §1.7、§11.2 |
| **Haiku A4 / A5** | Haiku 支线 A1–A3 之后 | — | A4：`ROSPINYIN_REQUIRE_SYSTEM_TABLE` 宏作用域收窄或补 user_lexicon/settings_blob 强实现 + CI Haiku job；A5：自绘首选项窗、安装/卸载脚本、数据权利声明、`docs/releases/haiku-0.1.0.md`、文档补行 | [HAIKU-IME-PLAN.md](HAIKU-IME-PLAN.md) §5、§7.1 第 4 条 |
| **LiberNT R4 i386 TIP** | 待议 | — | 仅当有 i386 实机需求时再议；LiberNT IMM32 x64 已按双泳道收敛剥离 | [libernt/ROUTE.md](../../libernt/ROUTE.md) §5、§13 |

---

## 5. C 层：挂起 / 待裁决 / 长期候选

### 5.1 缺陷与优化尾巴（[DEFECTS.md](../DEFECTS.md)）

| 编号 | 事项 | 状态 / 卡点 |
|---|---|---|
| **DEF-033** | 公共 `CodeTable` 码表加载优化（约 25 万次堆分配） | 中优先级，owner 裁决提前实施（原 M8）；2026-12-21 实测重估建议 M7 末 / M8 初做 companion 索引原型 + benchmark，目标 O2 TOTAL < 300ms；前期「零拷贝 view 无新增文件」方案已被实测证伪 |
| **DEF-034** | 框架 Win32 `Ctrl+Shift+G/S/Space` 热键与系统 `Ctrl+Shift` 布局切换全局热键冲突（多布局共存时按 `Ctrl+Shift+G` 切走输入法、`[快]/[全]` 不翻，2026-12-31 6082 实测） | L2 跨模块，**未修待排期**；U1 第 21 轮验收中登记（2027-01-01），需另开 dev-loop S0 重选热键；详见 [DEFECTS.md](../DEFECTS.md) DEF-034 |
| **DEF-031 公共框架根治** | `apply_commit()` commit 先 `hide()` 发 STOPPED 的跨平台时序债务 | L2 候选，挂起；当前仅在 Haiku adapter 层绕过，待第三平台接入且同依赖「confirmed CHANGED 先于 STOPPED」时统一处理 |
| **DEF-032 后台线程预热** | Haiku「add-on 不起线程」红线下的彻底无感方案 | 长期候选不实施（与 SIGILL 教训冲突）；同步预热已因 8.18s 桌面冻结被撤销，根治转 DEF-033 |
| **DEF-021** | 托盘「语言图标」纯白方块 | 独立平台侧问题单，**待定位**；kbswitch `CreateTrayIcon` 取 IME 首个图标组为高置信来源但未实机证实，需先补分支取证再开 dev-loop |
| **DEF-022 / DEF-024 残余** | Win10 TIP 补 dat 复验；Win+Space 切微软拼音时自画工具条残留 | Win10 待按 Win11 同口径补 dat；工具条残留需按活动 TIP profile 过滤，**另开单**；右键菜单 / 设置框 21 子控件 / 图标计数序列未取证 |
| **DEF-018 / DEF-020 残余** | 记事本 Lucida Console 下 `测`/`试`/`输` 出点；托盘右键菜单未自动取证 | 前者为 GDI fontlink 局部缺字（控制台路径不受影响）；后者属取证缺口 |
| **DEF-031 / DEF-032 真机复验** | Haiku adapter 已落地 | 待 owner 在 Haiku 终端跑 `build_imhost.sh` + `build-a3.sh` 重部署，StyledEdit 敲 `nihao` 确认只剩「你好」、首次打字不再假死 |

### 5.2 待 owner 裁决 / 取证

| 事项 | 状态 / 卡点 | 出处 |
|---|---|---|
| **O9（P1 观察项）安装器覆盖安装遇已加载 IME — ✅ 已实现并收口（第 23 轮 P2）** | 登记时状态：GUI/CLI 覆盖安装时 `/step2` 的 `ImmInstallIMEW` 因同名 IME 已加载而失败（错误码 3，串口 `install.c:563 Can't unload laybout`，win32k 唯一硬守卫是 base layout）。**第 23 轮 P2 R3 治本**：安装器 `/step2` 开头自动探测已加载的本输入法布局（`ime_prep.hpp`：`GetKeyboardLayoutList`+`ImmGetIMEFileNameW`），`LoadKeyboardLayout("00000409", KLF_ACTIVATE\|KLF_REORDER)` 换走 base 后 `UnloadKeyboardLayout`，免重启完成覆盖安装；失败则打印 M4 §9.1 指引并中止。**S8 实机 6082 正面闭环**：激活态打字中直接覆盖安装 → `[prep] existing RosPinyin layout unloaded (was E0210804)` → `ImmInstallIMEW` 成功（对照 P1 错误码 3/1813）；幂等（未加载时无 `[prep]`）；GUI 内嵌 CLI 单点覆盖双通道。**O10 一并销项**：旧装升级路径（缺 umode.dat 触发覆盖升级）叠加的 O9 场景已被同一 prep 兜住，CHANGELOG P1 条目的「升级前置重启」指引降级为兜底路径。手工 §9.1 流程保留为失败兜底 | `.devloop/rounds/P2-CLI字体安装与卸载清理/S8-实机验收.md` §2-4、`S3-变更审计.md`、`tools/install-rospinyin/ime_prep.hpp` |
| **GUI 完成弹窗文津提示按态显示（P2 S8 观察项 O-S8-2）——✅ 已实现并收口（第 24 轮 P3，2027-01-01）** | 原状：GUI「安装完成」弹窗与主窗 banner 的文津指引为固定文案，文津已 3/3 时仍提示「请从 HTTP 下载」。落地：探测两函数（`wenjin_font_path`/`wenjin_present_mask`）从 install.cpp 拆至共享头 `wenjin_probe.hpp`（CLI/GUI 单点实现，OS-free 的 `wenjin_font.hpp` 保持不拖 windows.h）；`font_hint_message(present_mask)`/`font_hint_banner(present_mask)` 按态化——齐备态弹窗一行确认、banner 两行确认（保持 STATIC 布局），缺失态保留下载指引并首行插「尚缺：<缺片清单>」；GUI 弹窗+banner 两表面接入。S3 审计抓出并修复 payload IME 段被本地构建顶替的回归（`c741ce3`，段级哈希复验仅 CLI 段变化）；6082 三轮回归（齐备/缺失/装回）见 P3 S8。实现记录 `.devloop/rounds/P3-GUI文津提示按态显示/` | `.devloop/rounds/P2-CLI字体安装与卸载清理/S8-实机验收.md` §3、`S3-变更审计.md` §3 |
| **M7 B6 三方应用名单** | [COMPATIBILITY-TEST-PLAN.md](COMPATIBILITY-TEST-PLAN.md) §7 唯一待拍板项；剩余 C2/C6/C8–C10/D3/E2–E4 记 P3/M8，不阻塞 M7 退出 | [ROADMAP.md](ROADMAP.md) §M7 |
| **M6 R11 与 R14 优先级冲突** | 待 owner 裁决 | [HANDOVER.md](../handover/HANDOVER.md) §3 |
| **M1 Windows 参照机遗留** | 裸 LoadLibrary/FreeLibrary 验证、双机行为比对、中文 locale；按 `PLAN.md:47` 搁置，不作为门限 | [M1-REPORT.md](../milestones/M1-REPORT.md) |
| **XP 双机比对** | 搁置，不作为门限 | [PLAN.md](PLAN.md) §10、[CROSSCUTTING-SCHEDULE.md](CROSSCUTTING-SCHEDULE.md) P7 |

### 5.3 人名用字读音数据待办

来源：[NAME-UNCOVERED-AUDIT.md](../reviews/NAME-UNCOVERED-AUDIT.md) §5 及 `NAME-*` 系列评审。原则：**没有可靠读音就不臆造**。

| 待办 | 内容 | 状态 |
|---|---|---|
| rVrynx / rUCCsA | 632 缺口中 42 字补字入库（mkdat 两参数、CSV + sha256 钉死） | 待执行 |
| rQEBUp | 补字表漏收 5 个真实个案字，数据已修正 | 待执行 |
| rLrkzW | 690 字调权静态验证 | 待执行 |
| rLMMYf | 𰞔 读音分歧 | 待复核 |
| rJolnd | 采购公安部人口汉字读音数据（扩展 I 522 字无 kMandarin） | 外部依赖 |

---

## 6. D 层：贯穿开放（不按人日计）

| 编号 | 事项 | 节奏 |
|---|---|---|
| P6 | 上游 JIRA 月检（CORE-19268/18950/19455/20799/18923）、nightly 破坏性变更适配、CORE-18923 联动 M7 | 每月首个工作日 / 重大变更当周 |
| P7 | 质量基线：引擎单测覆盖率 ≥80%、发布前 ReactOS 冒烟清单 | 每次发版门禁 / 新增代码后复测 |
| P8 | 社区运营：每里程碑一篇中英进展帖（JIRA + 论坛）、反馈 issue 分诊 | 里程碑准出后 3 个工作日内 |

---

## 7. E 层：文档债（已落地但未回写）

- [CROSSCUTTING-SCHEDULE.md](CROSSCUTTING-SCHEDULE.md) 顶部基线仍为 `main = 5c2b625`（2026-12-11）；P9/P10/P11/P12 实际已于 2026-12-13 完成，P4 状态列仍标「判据措辞待同步」，§7 并行关系图仍写「6082 待补」。
- [HANDOVER.md](../handover/HANDOVER.md) §3 里程碑表与 §11.2 仍留有「M7 执行中 / 6081 对照待补 / M5 实机复验待补 / M4 6082 对照待补」等过期表述，而 [ROADMAP.md](ROADMAP.md) 已记 M7 达成收口（2026-12-18）。
- [HAIKU-IME-PLAN.md](HAIKU-IME-PLAN.md) 头部与 §8 风险 10 仍写「A1/A2 待编译验证/提交」「DEF-033 低优先级排期 M8」，均已被 2026-12-21 的 `19a7bc7` 与实测重估推翻。

> 这些不是真实缺口，是状态回写滞后；清理时按「K8 挂更正不改写历史」纪律处理。

---

## 8. 维护纪律

1. 任一项从 A/B/C 层进入实施时，先按 dev-loop **S0 澄清确认门**过门，再更新源头文档（PLAN §13/§14、CROSSCUTTING-SCHEDULE、DEFECTS）与本总账对应行。
2. 状态变更必须同步更新 `CROSSCUTTING-SCHEDULE.md`、`PLAN.md` §13 与 `ROADMAP.md` 横切段落，不允许只改一处（CROSSCUTTING-SCHEDULE §1 第 5 条）。
3. 新增或移动文档同步更新 [docs/README.md](../README.md) 索引，否则 `python tools/check_docs.py` 失败。
