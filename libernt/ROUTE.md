# LiberNT 路线裁定（2026-12-14）

> 本文是 LiberNT 平台**当前唯一口径**：把 [DEVELOPMENT-PLAN.md](DEVELOPMENT-PLAN.md) 的双泳道、
> 12-12 平台结论、12-14 源码复核（`../m0/vm/libernt/evidence/tsf-t0/source-confirm-20261214.md`）
> 与 S8 实机验收（`../.devloop/S8-实机验收.md`）收敛为一条可执行路线。
> 冲突时以本文为准；历史段落按 K8 保留原文不改写，只在句首挂指向本文的更正提示。
> 源码基准：镜像对应 commit `8e478a22a1e8f8a22bab17131f3184a7b4548c3d`。

---

## 0. 结论速览

1. **LiberNT 走 TSF/TIP 单线。** 传统 `.ime`（IMM32 按布局）在 Cicero 常开下不可用，替换 Cicero 桥代价不可接受。
2. **不是推演，是实测。** T0 四项在 6084 已实质通过：注册 ✔、上屏 ✔（0804 为活动布局时真实应用无需宿主）、卸载 ✔、激活可按等价判据成立。
3. **双泳道收敛。** `LiberNT = TIP`、`ReactOS = IMM32`；**LiberNT 不做 IMM32 x64 适配**——x64 IMM32 若仍要做，只为 ReactOS 未来 64 位，与本计划解耦、不进本路线。
4. **一份引擎两个前端不变。** 引擎 / Scheme / `.dat` 零平台分支，TIP 只换宿主层。

---

## 1. 三条候选路线的裁决

| 候选 | 机制 | 硬约束 | 代价 | 裁决 |
|---|---|---|---|---|
| **A 传统 `.ime` 按布局加载** | `ImmLoadLayout` 读 `Keyboard Layouts\<HKL>` | ① Cicero 开启时该分支被跳过（`imm32/imm.c:83-93`，只认全局 `CurrentVersion\IMM\IME File`）② `Imm32LoadCtfIme` 硬编码 `0x04090409`，`IME_MASK=0xE0000000` 故永不判为 IME HKL（`ctf.c:364-368`）③ 即便强行加载，Cicero 下还要求 `CtfImeInquireExW/SelectEx/EscapeEx/GetGuidAtom/IsGuidMapEnable` 五个导出，缺一即 `FreeLibrary`（`imm32/ime.c:232-249`），我方 16 个传统导出一个都没有 | 必须先关 Cicero 或改全局桥 | **否决**（三道锁，锁锁致命） |
| **B 替换 Cicero 桥** | 把全局 `IMM\IME File` 指向自己的 DLL，实现 `CtfImeTable.h` 8 个 + `imetable.h` 5 个导出，自当 `msctfime` | 全系统只有一份桥 | 改错则所有应用输入法一起失效；等于重写一遍 `msctfime` | **登记备选，不实施** |
| **C TSF/TIP 文本服务** | 标准 `ITfTextInputProcessor` + key sink + edit session，桥在应用进程内 | 需 0804 为活动布局；UI 面板不枚举 TIP | 已实测可用，工作量在 T1 宿主层 | **✅ 唯一主线** |

**否决 A/B 的共同理由**：两条都要动全局键（`IMM\IME File` 或 `DontLoadCTFIME`），而 LiberNT 自身在向 TSF 演进
（上游 PR #110 Mozc 端到端可用、#430 逐线程激活），逆着平台方向做兼容层的长期成本高于接一次 TIP。
`DontLoadCTFIME=1`（`ntuser/metric.c:32-38`，冷重启生效）虽能关 Cicero 让 A 复活，但等于关掉整个系统 TSF 栈，
**不采纳**，仅作为平台异常时的诊断开关记在此处。

---

## 2. 路线分段

```
R0 空 TIP 探针 ──✔──▶ R1 决策收口 ──✔──▶ R2 T1 前端接入 ──✔──▶ R3 T2 交付
                                                    （12-14 实机打通，见 §12）
R4 i386 TIP：默认不做，随 R3 结束后再议
```

### R0 — 空 TIP 探针（已完成，2026-12-11/12）

| 项 | 结果 | 证据 |
|---|---|---|
| T0.1 注册 | ✔ `HKLM\SOFTWARE\Microsoft\CTF\TIP\{A45DA680…}` 的 `Category` + `LanguageProfile` 冷重启仍在，`regsvr32 /s` 返回 0 | `tsf-t0/repair-result.md`、`harness/s8-*` |
| T0.2 激活入口 | **按等价判据 ✔（owner 2026-12-14 正式确认）**：用户把 0804 设为活动语言后，TIP 作为该语言默认 profile 自动激活；按原判据（面板列出 TIP）✘，面板只读 `Preload`（`dll/cpl/input/input_list.c:218-240`，上游 PR #2085 未合入） | `harness/s8-preload-0804-default/result.md`、§6-2 |
| T0.3 上屏 | ✔ 记事本 `Shift+A`→`a`、`x`→`x`、`Shift+B`→`B`（`axBb`，大写对照证明 Shift 真的到达）；宿主 `--keys "a,Shift+a,x,b"` 得 `aaxb` | `harness/s8-final-keys-a/`、`s8-final-seq/` |
| T0.4 卸载 | ✔ 目标 CLSID/GUID 无残留；`RemoveLanguageProfile`/`SubstituteKeyboardLayout` 在 guest 是 `E_NOTIMPL`，走 `UnregisterProfile` 直删表 | `tsf-t0/iid-fix/` |

**R0 期间定死的两件事**（后续不再重开）：
- 真根因是 `tip/guids.hpp:35` 的 `IID_IClassFactory` 错值（`{0x00000101}` vs 标准 `{0x00000001}`），已由 `53fbd33` 修正入库。此前所有「平台不支持 TSF」的归因都建立在该错值之上，已逐条作废或降级。
- 6084 注入计入验收（owner 12-08「模拟键鼠与手打等效」），不再要求 A/B 手操基线。

### R1 — 决策收口（下一轮，短期）

只做两件不必写产品代码的事：

1. **S9 未闭合项实测 —— ✅ 已完成（2026-12-14）**。八点采样锁定 `AtsList.active` 由 0→1 的**唯一翻转点在 `create_window()`**：
   进程起点与首次 `apply_layout` 后 `active=0`，`create_window` 后即 `=1`，其后（含 `ImmGetContext`、`TF_CreateThreadMgr` 前后）恒为 1。
   裁定第 1 类解释成立（窗口创建触发布局重激活 → 进程内调 `ActivateLanguageProfile` → `add_active_textservice` 写 AtsList），第 3 类 sink 回调排除。
   证据 `../m0/vm/libernt/evidence/tsf-t0/harness/s9-fine-grain-20261214/s9-result.md`。**机制可写「已确认」，不影响产品功能**。
2. **M0 红线解法拍板**（见 §3 / §9）。这条是 R2 的前置，不拍板则 R2 的交付形态无法定。
   owner 裁决：先实测方案②（只加语言不设默认），可行定②、不可行为 LiberNT 松绑走③；实测结论见 §9。

### R2 — T1 前端接入

- 接 `imfw-engine` + 拼音 Scheme + `.dat`；新增 `framework/platform/win32/tsf/`（`TsfHost`、`tsf_session_store`、`tsf_key_map`）。
- 会话 key 由 `HIMC` 改为不透明句柄（`ITfContext*` 转换），UI 层同步（`ime_ui.cpp`、`session_store.cpp`）。
- 组合/候选/翻页/退格改字/Esc 取消/中英切换/Ctrl+Shift+G `[快]`/`[全]`/整句开关/软键盘可见性。
- **候选定位**先实测 `ITfContextView::GetTextExt`（DWM 下）；退化 `GetCaretPos` 必须记为已知限制并测可用性。
- **门禁**：与 `../docs/milestones/m2/M2-ACCEPTANCE.md` 对齐的操作序列在 6084 记事本 + 宿主两侧通过；
  引擎/数据零平台分支由 `check_m1.py`、`check_core.py` 守护。

### R3 — T2 双包交付

- 安装器 `/tsf` 分支（`DllRegisterServer` 已有，补用户态启用与互斥）；与 IMM 包 **强制互斥**。
- 装 TIP 时不写 `Preload` 默认值；激活 TIP 时 deactivate IMM keyboard category；卸载任一方不影响另一方。
- CI 增加 `rospinyin-tip.dll`（PE32+）目标与 `ole32`/`msctf` 导入表断言，与 i686 断言分档。
- **门禁**：同一 `0804` 下无选择歧义；IMM/TIP 双包互不干扰；G6 文档改为「LiberNT 专项已触发」；发布说明分列「ReactOS 用 `.ime` / LiberNT 用 TIP」。

### R4 — i386 TIP（默认不做）

LiberNT 官方只有 amd64/arm64/riscv 预装盘，i386 仅源码构建。待 R3 结束、且有 i386 实机需求时再议。

---

## 3. 唯一的真阻塞：M0 红线与「0804 默认语言」

> **12-14 实测更新（K8：挂更正不改写历史）**：owner 裁决先试方案②，实测**不可行**（`hkl=0409`、`active=0`、TIP DLL 未加载，见 §9 /
> `../m0/vm/libernt/evidence/tsf-t0/m0-option2-result.md`），按裁决走③。
> 另需纠正本节口径：「不写 Preload / 不设默认」这条 **2026-11-18 已由红线降为部署偏好**
> （`../docs/milestones/M0-REDLINE-REVIEW.md` §13.3、`../docs/plan/PLAN.md:41`），`check_m1.py:522-530` 注释亦明写 "preference now, not a red line"；
> 硬门只剩三键 allowlist。故③的「松绑」无需新改门禁，只需在 `/tsf` 分支实现写 Preload 首位。下文原文按 K8 保留。

不变量 1（`../tools/check_m1.py:479-495` 的三键 allowlist）禁止安装器写 `HKCU\Keyboard Layout\Preload`、不设默认输入法。
但当前唯一实测可用的激活入口，正是「用户把 0804 设为活动语言」。三条解法：

| 方案 | 做法 | 合红线 | 代价 |
|---|---|---|---|
| ① 用户手动加语言 | 安装器只做 COM/Profile 注册，文档+首启向导提示用户自行到语言设置加「中文(简体)」 | ✔ 完全 | 体验断裂；面板不枚举 TIP，用户只能看到「中文(简体) - 美国键盘」 |
| ② 安装器只加语言不设默认 | 只写 `SortOrder`/语言项，不动 `Preload` 序号 1 | 待验 | 平台上「加语言」与「设默认」在当前实现里不可分离（面板只读 `Preload`），大概率仍不可见 |
| ③ 向导显式确认后代写 | 弹窗写明「将修改键盘布局列表」，用户点「是」才写 `Preload` | ✘ 需 owner 松绑 | 需要改一条长期不变量，影响面不止 LiberNT |

**建议**：以 ① 为默认基线（R2 期间即可开工，不阻塞），③ 作为可选增强，是否松绑由 owner 定。
不建议 ②：它看起来最像折中，实际最可能两头落空。

---

## 4. 已知缺口与缓解（都不影响「能不能用」）

| 缺口 | 现状 | 缓解 |
|---|---|---|
| UI 不可见 | 面板不枚举 TIP（`input_list.c:218-240`，`settings_page.c:271` 注释 `keyboard only`） | T0.2 等价判据已于 12-14 正式确认（§6-2）；跟上游 PR #2085；文档写清「看到中文(简体)即可」 |
| `AtsList` 写入路径未闭合 | ~~现象确凿、静态定位不到调用方~~ **已由 S9 闭合（12-14）** | 翻转点在 `create_window`（布局重激活 → `ActivateLanguageProfile`）；产品文档可写「机制已确认」，见 `s9-fine-grain-20261214/s9-result.md` |
| 候选定位未验 | `GetTextExt` 在 LiberNT 无实测 | R2 先实测，退化记限制 |
| 卸载 API 缺失 | `RemoveLanguageProfile` / `SubstituteKeyboardLayout` = `E_NOTIMPL` | 走 `UnregisterProfile` 直删表，已实测无残留 |
| `ActivateProfile` = `E_NOTIMPL` | `inputprocessor.cpp:756` | 不影响：实际入口不是 ProfileMgr，实测已上屏 |
| 环境遗留 | 6084 残留 `C:\rospinyin-tip.dll`（被镜像加载器占用，重启可删）、`Preload` 已改 `1=00000804` 未还原 | 还原命令在 `tsf-t0/harness/s8-preload-0804-default/result.md` 第四节 |

---

## 5. 不做清单（明确排除，避免反复讨论）

- ❌ LiberNT 上按布局装 `.ime`（三道锁，见 §1-A）
- ❌ 替换 / 改写 Cicero 桥（§1-B，仅登记）
- ❌ 把 `DontLoadCTFIME=1` 作为交付方案（等于关 TSF 栈，仅留作诊断）
- ❌ LiberNT 的 IMM32 x64 适配（A 泳道从本计划剥离）
- ❌ i386 TIP（R4 待议）
- ❌ 引擎 / 数据格式 / 键策略出现平台分支

---

## 6. 决策收口（全部已裁决，无待拍板项）

1. ~~**M0 红线**：①/②/③ 选哪条？~~ **已裁决并执行**：先试② → 实测不可行 → 走③（为 LiberNT 松绑写 Preload 首位）。见 §9。
2. ~~**T0.2 判据**：是否正式改写为「用户能把 0804 设为活动语言」？~~ **已裁决并正式确认（2026-12-14，owner 指令「完成P0 — R2」）**：判据正式改写为「用户把 0804 设为活动语言后，TIP 作为该语言默认 profile 自动激活，并在记事本/宿主上实际激活上屏」；原判据（输入语言面板列出并勾选 TIP）降级为**平台缺口**，不再作为门禁。实现此前已按等价判据执行，见 §2 R0 表与 §10.1-2。
3. ~~R1 与 R2 顺序：S9 先单独跑一轮，还是并进 R2？~~ **已裁决并执行**：单做一轮 S9，2026-12-14 完成，见 R1 段。

---

## 7. 与既有文档的关系

| 文档 | 关系 |
|---|---|
| [DEVELOPMENT-PLAN.md](DEVELOPMENT-PLAN.md) | §3 双泳道本文收敛为单线；A 泳道对 LiberNT 关闭，T 泳道升为主线。历史段落保留原文 |
| [DUAL-STACK-FEASIBILITY.md](DUAL-STACK-FEASIBILITY.md) | 11-29 的静态可行性分析，结论方向一致，细节被本文与 12-14 复核取代 |
| [IME-CLAIM-VERIFICATION.md](IME-CLAIM-VERIFICATION.md) | 「TSF 是否需要」的历史讨论；现已由实测定论 |
| `../docs/plan/CROSSCUTTING-SCHEDULE.md` G6 | 需改「LiberNT 专项已触发，ReactOS 仍不启用」，属 R3 文档项 |

---

## 8. B 义多输入法共存轮（2026-12-14 追加，已通过）

owner 裁决「B 义，LiberNT + Win11 双平台」后单开的一轮，现已完成，结论：**竞争输入法保持启用时，本 TIP 可在两平台稳定激活并上屏**。证据 `../m0/vm/win11/evidence/tsf-tip-win11/coexist-20261214/result.md`（含两平台四要素判据与全部日志/截图）。

- **LiberNT 6084**：Weasel `A3F4CDED` 全程在 0804 profile 列表内（active=0，未禁用），本 TIP `active=1`；`smoke-baseline-reset` 与 `smoke-coexist-repeat2-20261214` 两轮 `harness.log` 逐字段一致，`a` 上屏、`fail=0`。
- **Win11 26200.9974**：Microsoft Pinyin `{81D4E9C9…}` 最终回读仍 `enabled=1`，本 TIP `active=1`；修复版 DLL（SHA `569dbf39…`）经 `regsvr32 /s` + `InstallLayoutOrTip` 注册，`Win+Space` 切走再切回两次，记事本均上屏小写 `a`，`tasklist /m` 确认目标进程加载 DLL、无 Event 1000。
- **边界**：Win11 切换用公开 TSF API + 系统 `Win+Space`，纯鼠标点选浮层未打通（不作为本轮判据）；本轮不改产品代码、不提交，不闭合 §6 的 S9 / M0 拍板项。Win11 与 LiberNT 因硬件虚拟化冲突必须串行运行。

---

## 9. R1 收口：S9 与 M0② 实测（2026-12-14 14:39–14:52）

owner 裁决「单做一轮 S9；M0 先试②，可行定②、不可行为 LiberNT 松绑走③」，两项均已执行完毕。

### 9.1 S9 —— ✅ 闭合，指向 create_window 布局重激活

宿主 `tools/tip-harness` 加自包含 active 探针（只动诊断宿主、不碰产品代码，改前备份），八点采样锁定 `AtsList.active` 0→1 的**唯一翻转点在 `create_window()`**：进程起点与首次 `apply_layout` 后 active=0，`create_window` 后即 1，其后（含 ImmGetContext、TF_CreateThreadMgr 前后）恒为 1。裁定 `source-confirm-20261214.md` §3 第 1 类解释成立（窗口创建触发默认布局重激活 → 进程内调 `ActivateLanguageProfile` → `add_active_textservice` 写 AtsList），第 3 类 sink 回调排除。两类信号（枚举 fActive / GetActiveLanguageProfile）逐点一致。证据 `../m0/vm/libernt/evidence/tsf-t0/harness/s9-fine-grain-20261214/s9-result.md`。

### 9.2 M0② —— ❌ 不可行，按裁决走③

Preload 改 `1=0409 / 2=0804`（中文为语言之一但非默认）、SortOrder/Profile 注册不动、冷重启后：`hkl=0x04090409`、本 TIP `active=0`、`rospinyin-tip.dll loaded=0`、`result_strs=0`，字符 `a` 由英文键盘直出。与 S9 自洽——激活只认默认布局=0804，中文不在 Preload 首位则 TIP 永不进 AtsList。实验后已还原 `1=0804` 并冷重启。证据 `../m0/vm/libernt/evidence/tsf-t0/m0-option2-result.md`。

### 9.3 ③的松绑边界（无需新改门禁）

「不写 Preload / 不设默认」这条 **2026-11-18 已由红线降为部署偏好**（`../docs/milestones/M0-REDLINE-REVIEW.md` §13.3、`../docs/plan/PLAN.md:41`、`check_m1.py:522-530` 注释 "preference now, not a red line"）。故③在门禁层面已获准，落地只需：① R2/R3 安装器 `/tsf` 分支实现写 Preload 首位（0804 首、0409 顺延）；② 首启向导按方案③原文显式确认；③ R2 文档按等价判据表述 T0.2。本节不改产品代码、不提交；§3 按 K8 挂更正提示保留历史原文。

---

## 10. 验证结果总账与后续方向（2026-12-14 收口）

本轮把散在多处的实测结果收敛成一张总账，并据此定 R2 的开工口径。所有结果为实机/宿主实测，非推演；均未改产品代码、未提交。

### 10.1 五项验证结果总账

| # | 验证项 | 结论 | 关键判据 | 证据 |
|---|---|---|---|---|
| 1 | 宿主程序冒烟（R1 首轮） | ✅ 通过 | 真实 Win32 EDIT + `SendInput`，`fail=0`、`a` 上屏、`edit_len 0→1`、`hkl=08040804`、`active=1` | `../m0/vm/libernt/evidence/tsf-t0/harness/smoke-baseline-reset/smoke-result.md`（guest 图形栈冻结→冷重启后同二进制复跑通过） |
| 2 | B 义多输入法共存（双平台） | ✅ 通过 | 竞争输入法保持 `enabled=1` 下本 TIP 仍激活上屏；LiberNT 两轮日志逐字段一致、Win11 切走切回两次均小写 `a`、无崩溃 | §8；`../m0/vm/win11/evidence/tsf-tip-win11/coexist-20261214/result.md` |
| 3 | S9 `AtsList` 写入路径 | ✅ 机制闭合 | 八点采样锁定 0→1 唯一翻转点在 `create_window`（布局重激活），两类信号逐点一致 | §9.1；`../m0/vm/libernt/evidence/tsf-t0/harness/s9-fine-grain-20261214/s9-result.md` |
| 4 | M0② 只加语言不设默认 | ❌ 不可行 → 走③ | `hkl=04090409`、`active=0`、`loaded=0`、`result_strs=0`，`a` 由英文键盘直出 | §9.2；`../m0/vm/libernt/evidence/tsf-t0/m0-option2-result.md` |
| 5 | 64 位类型长度 / 偏移断言 | ✅ 已修复、当前全通过 | x64 全量构建 55/55、`exit=0`；`check_m1` 180/180、`verify_t0_iid` 50/50；`tsf_probe.cpp` 两条 `sizeof` 断言通过 | §10.2；6 份文档头部已挂 12-14 更正 |

### 10.2 64 位断言复核结论（本轮新增）

- **`offsetof(TransMsgList, TransMsg)` 偏移断言**（史称 P0-A）：12-08 已改为 ILP32/LLP64 双分支，`key_translate.cpp:101-117`；本轮 x64 全量构建实测 `exit=0`，不再有 `(8==4)` 硬失败。
- **`tsf_probe.cpp:17,19` 两条类型长度断言**（`sizeof(TfEditCookie)`/`sizeof(TfClientId)` == `sizeof(DWORD)`）：在 `win64-cross` 构建中编译通过。
- **门禁**：`check_m1` 180/180、`verify_t0_iid` 50/50、`check_docs` 7/7。
- **文档偏移**：6 份历史文档的「只有 i686 / 64 位硬失败 / 双轨未收敛 / TSF 是否可用 / 不写 Preload 红线」表述已按 K8 挂 12-14 更正提示（见 §10.3），正文原文保留。

### 10.3 本轮更新的文档偏移清单（K8：挂更正不改写历史）

| 文档 | 更正要点 |
|---|---|
| `WINDOWS-LIBERNT-UNIFICATION.md` | §3.3「只有 i686」、§5「修 64 位硬阻塞」已过时；A 泳道剥离 |
| `PORTABILITY-ASSESSMENT.md` | §0/§3.3-E「无 64 位构建」已实装；Preload 红线降级；单线收敛 |
| `DUAL-STACK-FEASIBILITY.md` | G6 已变为「专项进行中」；TSF 已实测走单线 |
| `IME-CLAIM-VERIFICATION.md` | 第三方 TIP 讨论已实测定论；6084 注入已授权 |
| `DEVELOPMENT-PLAN.md` | A 组表 A1–A8 已实施；A 泳道剥离，头部另有单线更正 |
| `docs/reviews/PORTABILITY-UPSTREAM-64BIT-ARM64.md` | P0-A 已实测修复；正文「必然失败」按 K8 保留，按复核段读 |

### 10.4 后续开发方向

1. **R1 已收口**：§6 三项全部裁决完毕，T0.2 判据已于 2026-12-14 正式确认为等价判据（实现此前已按此执行）。S9/M0 两项亦已执行完毕，无遗留拍板项。
2. **R2（T1 前端接入）可开工**，前置与口径：
   - 引擎/Scheme/`.dat` 零平台分支不变，新增 `framework/platform/win32/tsf/`；会话 key 改不透明句柄。
   - **交付形态按方案③**：安装器 `/tsf` 分支写 `Preload` 首位（0804 首、0409 顺延）+ 首启向导显式确认；门禁层已获准（偏好非红线），无需改长期不变量。方案①作不写 Preload 的降级备选，②不选。
   - 候选定位先实测 `ITfContextView::GetTextExt`，退化记限制。
3. **R3（T2 双包交付）**：`/tsf` 与 IMM 包强制互斥、卸载对称；CI 增 PE32+ TIP 目标与导入表分档断言；同步 G6 文档与发布说明（ReactOS 用 `.ime` / LiberNT 用 TIP）。
4. **本轮明确不做**：LiberNT IMM32 x64（A 泳道剥离）、i386 TIP（R4 待议）、双包互斥的实测（R3 才有对象）、Win11 纯鼠标点选浮层自动化（按四要素判据已足够）。
5. **环境约束**：Win11（VirtualBox）与 LiberNT（QEMU）因硬件虚拟化互斥，须串行运行；6084 现处可用态（0804 默认、TIP 可激活），恢复验证轮 `m0-restored-verify-20261214` 全绿。

---

## 11. P0 收口记录（2026-12-14 15:23，owner 指令「完成P0 — R2」）

| P0 项 | 落地动作 | 出口 |
|---|---|---|
| T0.2 判据确认 | owner 正式确认等价判据；§2 R0 表、§4、§6-2、§10.4 同步；原「面板列出并勾选 TIP」降级为平台缺口 | ✔ 已确认，R2 门禁无歧义 |
| 文档提交与推送 | 本文（原未跟踪）、6 份 K8 更正、S9 诊断宿主探针一并提交并推送；提交见 git log `docs(libernt): P0 收口` | ✔ 见提交记录 |
| R2 门禁引用修正 | §2 R2 行的 `../docs/plan/M2-ACCEPTANCE.md` 改为实际路径 `../docs/milestones/m2/M2-ACCEPTANCE.md` | ✔ 链接已修 |

P0 完成后 R2（T1 前端接入）开工条件全部具备；R2 已于当日完成，见 §12。

---

## 12. R2 完成记录（2026-12-14，T1 前端接入实机打通）

**结论**：TIP 前端从 T0 固定字符探针升级为接入真实拼音引擎的 T1；6084 LiberNT（0.4.17 amd64）上 `nihao` + `space` 正确上屏「你好」。正式构建（诊断 trace 清理、`ROSPINYIN_TRACE=OFF`）同样通过。证据与排查全过程见 `../m0/vm/libernt/evidence/tsf-t0/t1-acceptance-20261214.md`。

**落地代码**：`framework/platform/win32/tsf/`（`TsfHost` / `tsf_session` / `tsf_key_map`）、`ui/ui_instance.cpp`，以及 tip 与 UI 层的对接改动（详见验收文档「提交口径」）。

**排查中修复的两个真根因**：
1. **TSF session 漏调 `on_select(true)`**（产品缺陷）：`PinyinSession::feed()` 首行 `if (!active_) return {}`，IMM32 在 `activate_session()` 有这一步而 TSF 的 `Store::acquire()` 漏了；导致字母被 claim 但 composition 恒空。TSF acquire 创建 engine 后补 `on_select(true)`。
2. **x64 TIP 与 32 位下载工具的 System32 视角不同**（部署口径）：`d:\wget.exe` 是 32 位，写 `C:\Windows\System32` 被 WoW64 重定向到 `SysWOW64`；x64 TIP 读真 System32 得到 `dat MISSING err=2` → 空表 → 无候选。须用 64 位进程把 dat/lexicon 放进真 System32。**R3 安装器 `/tsf` 分支必须按 64 位视角写这两个文件**。

**门禁**：check_m1 180/180、check_core 10/10、check_docs 7/7、verify_t0_iid 50/50；产物 PE32+ x86-64。T1 实机证据已从 T0 门禁扫描的 `harness/` 移到 `t1-harness/`，避免污染 `verify_t0_iid.py` 的 AC6。

**未取证（非门禁项）**：数字选字（harness 的 `VkKeyScanW` 在 0804+TIP 下把 `'1'` 误映射为字母 a，工具局限）、候选窗 `GetTextExt` anchor（自建 EDIT 无 document manager，走 caret fallback）、翻页键。留 R3 或有真实 document 的宿主窗口下补测。

---

## 13. T1 基线留档与 R3/T2 开工（2026-12-15）

- **T1 安装基线已留档**：从 Dec `4b393a4` 的字体基线 `snapshots/libernt-amd64-base-4b393a4-font.qcow2`
  完整重跑 `/tsf` → `/tsfdefault` → 重启 → 判定，压平为
  `snapshots/libernt-amd64-4b393a4-font-tip.qcow2`（sha256 `6e91353b…c888a`）。全过程、判据、哈希与测试通道
  坑见 `../m0/vm/libernt/T1-INSTALL-BASELINE-20261215.md`，恢复复验见
  `../m0/vm/libernt/evidence/tsf-t0/r3-harness/snap-restore-check/`。实测 `plain_load_flag` 全程 =2（不翻 1）、
  `prop=0x000D000A`、三模块 `loaded=1`、无显式 `ACT` 即 `ours=1`、实机 `nihao`+空格→「你好」。
- **R3/T2 开工**（`../m0/vm/libernt/evidence/tsf-t2/T2-ENTRY-20261215.md`）：TIP 在位时 `/step1` 被互斥门拒绝、
  重复 `/tsf` 幂等——两项首测通过；下一步 `/tsfu` 对称卸载 + 重装闭环，随后 T6 测试、T7 文档（G6）、CI 实跑验证。

## 14. R3/T4 TSF 工具条与托盘图标（2026-12-15，DEF-020）

- **问题**：Dec 基线上 TIP 能打「你好」，但任务栏无输入法图标、浮动工具条不出现（owner 实机反馈）。
- **根因**：①IMM32 的工具条由 `activate_session()` 显示并以 `ImeSessionState`/`Win32Host(himc)` 驱动，
  TIP 无此路径且会话键为 `ITfContext*`；②默认镜像不起 `ctfmon.exe`，且 `msutb`/`langbarmgr` 的
  浮动语言栏接口均为 `E_NOTIMPL`；`Shell_NotifyIconW` 经 explorer 托盘实测可用。
- **实现**：共享 UI 层新增 `imfw::UiToolbarBridge`（`state`/`action`/`reload`）；TIP 新增
  `tip/tsf_toolbar.cpp`（`Activate`/`Deactivate`/`OnSetFocus`/按键同步、`adopt_focus_context` 兜底）
  与 `tip/tsf_tray.cpp`（`Shell_NotifyIconW`、左键切中/英、右键菜单、`TaskbarCreated` 重建）；
  `tip/CMakeLists.txt` 链 `shell32`。IMM32 路径与桥全空行为不变。
- **实机**（clone QMP 6615，基线 `libernt-amd64-4b393a4-font-tip.qcow2`）：工具条 7 图标出现；
  托盘图标 + tooltip 出现；点托盘切中/英首图标玫瑰↔A；Width/Glyph 生效；齿轮打开「RosPinyin 设置」
  模态框（取消可关）；Keyboard 弹出软键盘标点页；最终产物 `e9668d01…`（3,563,533 B）重部署
  `nihao`+空格→「你好」；`check_m1` 195/195、`check_docs` 7/7。
  证据 `../m0/vm/libernt/evidence/tsf-t2/toolbar-tray-20261215/README.md`（截图 11 张 + 通道坑）。
- **残余（T4 后续）**：设置对话框子控件在 LiberNT 不绘制（标题/取消可见）；托盘溢出区 3 个玫瑰图标
  （每进程单窗，疑 explorer 同 `(hWnd,uID)` 重加不回收旧项）；explorer 激活后桌面常驻工具条；
  托盘右键菜单未取证；`INST64.EXE` 未重建（`pkg/rospinyin-tip.dll` 已更新，安装器哈希 T2 同步）。

## 15. 第 20 轮 A 方案：前台唯一自画（2026-12-15）

- **采纳**：S1 第 14 版（owner 确认「确认 S1，按此方案实施」）选 A 为第一阶段：
  每进程自判前台、只删自己的通知图标；H/M0 为条件追加。owner 同时更正「真 Windows 只走 IMM32」
  的错误说法——真 Windows 正是 TSF/TIP 与 ctfmon 输入指示器的原生来源，本 TIP 即按其语义实现。
- **实现**：`tip/tsf_tray.cpp` 提供单一判据 `tip_has_foreground_focus()`（TSF top document 为主，
  Win32 前台线程交叉验证；cmd 等控制台宿主没有 TSF top document 时按前台线程回退），
  隐藏托盘窗挂 350 ms `WM_TIMER` 看门狗；`TaskbarCreated` 只经同一判据重建；
  `tip/tsf_toolbar.cpp` 维护每进程 `TextService` 槽位，失焦调现成
  `imfw::UiToolbarHide` + `imfw::UiHide` 级联收起工具条/候选窗/软键盘，非前台不再重绘。
  共享层与 `ime/` 零改动，`shell32` 仍只在 `tip/CMakeLists.txt`。
- **取证**：clone（快照 `libernt-amd64-4b393a4-font-tip.qcow2`，`m0/share-clone`，QMP 6615）
  新 DLL `aabe3b0f…`（3,566,782 B）`/tsf` 幂等重装后，记事本 `nihao` 仍出「你好」候选；
  工具条在记事本前台可见、cmd 前台隐藏。`check_m1` 201/201（DEF020-A1..A6）、ctest 33/33。
  证据 `../m0/vm/libernt/evidence/def020-a/clone/README.md`。
- **真 Win11 验证门（R1/K8，2026-12-15；原裁决撤回后复测澄清）**：同一 A 版 DLL（`aabe3b0f…`）
  部署到 VirtualBox `win11` 26200.9974，注册/激活成功。owner 12:58 反馈「只有 `简体` 无品牌图、
  组合有候选无且字不上屏」后复测：①首轮手工部署**漏了 64 位 System32 的 dat/lexicon**，
  补 `db0c7bcf…`/`a89ec5e5…` 后 `nihao` 出候选并上屏「你好」——功能链路无产品缺陷（DEF-022 澄清）；
  ②`INSTALLTIP.EXE` 写出的 `IconFile` 为空，手动写入 `C:\fixA.dll` 后通知区出现玫瑰品牌图——
  平台通道一直在，缺的是交付元数据（DEF-023 已定位）。`tip/tsf_register.cpp` 已改为
  `AddLanguageProfile`/`register_machine_profile` 写自身 DLL 路径的 `IconFile`/`IconIndex=0`，
  `check_m1` 增 DEF020-A7（202/202），待 Win11 重新注册自动复验。原「维持 A，不追加 H/M0」不再作为裁决引用；
  新结论是「A 的功能/注册需补齐交付步骤，H/M0 是否追加仍待品牌图固化后重新裁决」。
  证据 `../m0/vm/win11/evidence/def020-a-win11/result.md` §12:58 复测。
- **未闭环**：通知区玫瑰图标总数 ≤1 的 10 次切换截图序列、右键菜单、设置框 21 子控件仍未取证；
  `IconFile` 正式路径固化（DEF-023）、Win10 补 dat 复验（DEF-022）、输入条显隐 owner 宿主复验，
  均需后续处理，不并入已提交的 `7251be8`。

## 16. 第 20 轮 A 判据在真 Win11 的修正（2026-12-15 下午，DEF-024）

- **问题（owner 真机反馈）**：Win11 上用本 TIP，记事本激活并打字时**绝大部分时间不显示输入条/工具条**；
  同时复现 Win+D 回桌面工具条残留、Win+Space 切微软拼音后浮工具条仍残留。
- **根因（实机 trace + 源码）**：
  1. 真 Win11 Notepad 顶层窗口线程（2068）与 TSF TIP 线程（4844/2284）**不同但同进程**；A 方案
     `tip_has_foreground_focus()` 原判据只接受 `thread == GetCurrentThreadId()`，导致记事本进程内
     所有槽位 `want=0`，工具条/托盘出炉后被压低。
  2. Win+D 恢复后 Notepad 虽在前台，但同一 TIP 的 `ITfThreadMgr::GetFocus` 仍为空（连续 492 个
     看门狗 tick `tsf=0`），仅凭 focus document 仍会拒绝该槽位。
  3. Win+D 回桌面时 `Progman` 属 explorer 进程且其 TIP 线程 4748 正是前台窗口线程、`tsf=1`，
     原同线程分支把桌面当文本宿主，工具条与托盘图标留在桌面。
- **修复（只改 `tip/` 前端 + 门禁；共享层/引擎零改动）**：
  - `tip_has_foreground_focus()`：前台为 `Progman`/`WorkerW`/`Shell_TrayWnd`/`Shell_SecondaryTrayWnd`
    直接 false；同线程仍 true；同进程异线程需 `service->has_input_focus()`（进程门拒绝其他应用）。
  - `TextService` 新增 `m_tsf_foreground`：`OnSetFocus(TRUE/FALSE)` 记录/清除（失焦同时清 stale
    `m_active_ctx`），`set_active_context(pic!=nullptr)` 标记 live TIP 线程；`has_input_focus()` =
    `m_tsf_foreground || m_active_ctx != nullptr || has_focus_document()`。`Deactivate` 清标志。
  - `check_m1.py` 新增 DEF020-A8/A9/A10（205/205）；`check_docs` 7/7、`check_core` 10/10。
- **真 Win11 复验（VirtualBox `win11` 26200.9974，RDP 3390；admin cmd 同口径部署）**：
  - clean DLL `ef3f9866…`（3,568,268 B）装到 `C:\Windows\System32\rospinyin-tip.dll` + regsvr32 +
    `INSTALLTIP.EXE` 退出 0；`IconFile=C:\Windows\System32\rospinyin-tip.dll`/`IconIndex=0` 自动写出；
    dat `db0c7bcf…` / lexicon `a89ec5e5…` 在 64 位 System32。
  - 截图 `m0/vm/win11/evidence/def020-a-win11-r2/`：`102/103`（`nihao` 出经典候选 `1.你好…9.腻`
    `- 1/7 +`，空格上屏「你好」）；`112/113`（重启后新记事本激活，7 图标工具条+托盘玫瑰+候选）；
    `114-wind-clean2.png`（Win+D 桌面不再残留工具条）；`121/122`（Win+D 后 Alt+Tab 激活记事本，
    `zhongwen` 出候选 `1.中文 2.中 3.种…`，空格上屏「中文」且工具条全程可见）。
  - 注：Win+D 直接恢复后若 edit 未取键盘焦点，按键不进 TIP；Alt+Tab 激活窗口后正常（属 Win11 焦点行为）。
- **残余（记录不掩蔽）**：Win+Space 切到微软拼音后我们的自画工具条仍显示（`123-switch-ms.png`；
  TSF 未给 OnSetFocus(FALSE)/Deactivate，需按活动 TIP profile 过滤，另开单）；Win10 补 dat 复验未做；
  托盘右键菜单、设置对话框 21 子控件、图标 ≤1 切换序列仍未取证。

## 17. 逐项清扫轮：T2 缺陷修复、字体度量与安装器字体集成（2026-12-15 晚）

- **本轮授权**：owner「逐项清扫，另增加需求：安装器集成软键盘字体；暂不管 arm64 和
  riscv 架构的实测，这两个架构发行时给出实验性构建即可」。
- **① 设置对话框子控件空白（DEF-020 残余，立项 DEF-025）**：
  - `dlgprobe2` 证实 42 个子控件全部存在、`vis=1`、样式/坐标正确；`DLGTRACE.TXT`
    消息追踪显示 `dlg_paint` 后 42 次 `child_paint` 与 22 次 `dlg_erase` 交错——
    LiberNT 对自建父窗口的背景擦除不遵守 `WS_CLIPCHILDREN`，后擦覆盖前画，只剩
    最后绘制的「取消」。独立 `dlgtest` 证明子控件类本身可正常绘制。
  - 修复 `framework/platform/win32/ui/settings_dialog.cpp`：`WM_ERASEBKGND`
    自行灰底填充前遍历 `GW_CHILD` 用 `ExcludeClipRect` 排除全部子窗口矩形；
    `WM_PAINT` 只 `BeginPaint/EndPaint`；临时追踪代码全部移除。
- **② RoseSymbol 字体纵向度量异常（新立项 DEF-026）**：U6 合并沿用
  NotoSansMath `OS/2.usWinAscent/usWinDescent=3105/2550`（hhea 1480/-738），
  GDI 正 lfHeight 按 win 单元映射，键面字形只剩约 1/3（实测 16 px 墨迹宽 21 px，
  Droid 对照 78 px）。`build_rose_symbol.py` 新增确定性 `remediate()`/
  `fix_vertical_metrics()`（`recalcTimestamp=False`），新度量 hhea/typo
  `1069/-293/0`、win `1069/293`；新 pin `3c5047061e82dfceb0c6f6a7822bcc1495944c11cf8d5b82e0a22bb462041756`
  / 221,504 B；重新生成 `rose_symbol_font_data.hpp` 并同步 `rose_symbol_font.hpp`、
  `tests/installer_logic_test.cpp`、`docs/font/ROSE-SYMBOL-FONT.md`。实测 16 px
  `asc=13 desc=3`、墨迹宽 84 px。
- **③ 安装器集成软键盘字体（DEF-027）**：`tools/install-rospinyin/install.cpp`
  的 `/tsf`、`/tsfdefault` 末尾调用 `install_tip_font()` → `rose::install()`；
  `/tsfu` 先采样 `rose::owned()` 再 `remove_tip_font()`。已有字体一律保留，
  只清理自己拥有的副本。64/32 位安装器均重建嵌入新字体头。
- **④ 产物与门禁**：
  - `build-cross64/tip/rospinyin-tip.dll` `caec75fc…`（3,573,712 B，无追踪代码）；
    `build-cross64/.../install-rospinyin.exe` `1337a4ae…`（3,165,739 B）；
    `build-cross/.../install-rospinyin.exe` `86507960…`（1,209,501 B）。
  - 升级/卸载补强：自有字体被 GDI 占用时写 `ROSESYM.NEW` 并登记
    `MOVEFILE_REPLACE_EXISTING|MOVEFILE_DELAY_UNTIL_REBOOT`，重启替换生效；
    `/tsfu`（及 `/u`、桥组件）对占用中的 DLL/font 改为真实登记
    `MoveFileExW(..., MOVEFILE_DELAY_UNTIL_REBOOT)`——此前只打印「重启后消失」而未登记，
    实测重启后 `rospinyin-tip.dll` 残留；实机验证重启后 DLL/dat/lexicon/字体均消失
    （仅保留 200 B 用户设置 `rospinyin-settings.dat`）。
  - `check_m1` **218/218**（新增 DEF025-B1..B3、DEF026-B1..B3、TIPFONT-B1..B4、
    DEF015-B1/B2、DEF016-B1）；`check_docs` 7/7、`check_core` 10/10；
    `ctest` 两配置各 33/33；CI 同款 Win32 语法桩 `SYNTAX_OK`（`tools/syntax_stub/windows.h`
    补 `GetTickCount`/`GetWindow`/`GetWindowRect` BOOL/`MapWindowPoints`/
    `ExcludeClipRect`/`SaveDC`/`RestoreDC`/`GW_CHILD`/`GW_HWNDNEXT`）；
    `build_rose_symbol.py --check` OK；`objdump -p` 复核 TIP 导入 `ole32/msctf`、
    IME 导入 `IMM32`。
- **⑤ 干净 clone 实机复验**（QMP 6615，`start-clone.sh reset` 回
  `libernt-amd64-base-4b393a4-font.qcow2`）：`/tsf` 安装新 TIP/数据/字体并写
  `Locale=0804` → `/tsfdefault` 幂等（字体 `already present; left untouched`）→
  `rhash ROSESYM.TTF`=`3c504706…`/221,504 B → 重启 → 工具条 7 图标 → 软键盘标点/
  注音/数学页键面正常可读 → 设置框全部字段可见 → 点「确定」正常关闭。证据
  `../m0/vm/libernt/evidence/def020-cleanup-20261215/verify-final-20261215/README.md`
  与 10 张截图。
- **⑥ arm64 / riscv 口径（owner 2026-12-15）**：暂不做实机测试；发行时仅为
  arm64、riscv 提供**实验性构建**（标注 experimental / 未验收，不纳入支持矩阵，
  不阻塞 amd64/x64 发行门）；该口径同步写入 `libernt/DEVELOPMENT-PLAN.md` 与
  `docs/plan/COMPATIBILITY-TEST-PLAN.md`。
- **2026-12-15 补（第二轮清扫）**：T2 反向互斥实机取证通过（clone：`/tsfu` →
  `/step1` 装 IMM → `/tsf` 明确拒绝 `[error] the IMM package (rospinyin.ime) is
  installed…Run /u first, then /tsf.`（RC≠0）→ `/u` → `/tsf` 恢复成功；`/step1`
  对 TIP 在位同样拒绝）；owner 手测确认**数字选字（1–9）与翻页键（- = , .）成功**。
  证据 `m0/vm/libernt/evidence/def020-cleanup-20261215/t1-mutex3/`（MUTEX3.TXT，
  putfile 回传）+ owner 手测口述。外观项 owner 目检确认（2026-12-15 21:37）：**工具条
  不消失、托盘多图标（枇杷重复）均已无**。仍未闭环：托盘右键菜单自动取证、Win11 侧
  DEF-022/023/024 的 owner 实机复验。
