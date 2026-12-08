# 状态工具条 P9 · 开工前置评估

| 项 | 内容 |
|---|---|
| 文档版本 | **1.2**（2026-11-29，修正 K0 判定 + 新增移植分层约束；v1.0 曾把本地证据副本缺失误判为团队闭环失败） |
| 评估对象 | `CROSSCUTTING-SCHEDULE.md` P9「状态工具条与软键盘」（原 `PLAN.md` §11 全部 11.1–11.4） |
| 触发问题 | 输入法工具条前置状态是否已满足、现在能否开工 |
| 判据来源 | `docs/plan/CROSSCUTTING-SCHEDULE.md` §4 P9 行、§2 K0 行；`docs/plan/PLAN.md` §11、§13（含第 277 行 K0 裁定）；`docs/plan/ROADMAP.md` F-T3 行；owner 2026-11-29 口述（6081 在其他协作者处测试成功、M5 已并行开工） |
| 写操作边界 | 本文只在 `docs/reviews/` 内新增；不改 `framework/`、`ime/`、`pinyin/`，不碰 `xingma/`（另一代理在写） |
| **总判定** | **前置已满足，可开工**：团队侧 K0 实机闭环成立（协作者处 6081 已测成功，M5 并行开工即为硬前置已闭环的旁证）；宿主逻辑可立即 TDD，真机验收走协作者环境 |

---

## 1. 一句话结论

P9 的六项前置全部成立：M3 状态机、状态显示、F-T3 并入、框架缝、质量基线均绿灯，K0 实机闭环由 `PLAN.md:277` 的 owner 裁定与协作者 6081 的成功测试共同佐证，**M5 已经并行开工**更是 K0 已闭环的实际证据（owner 不会在硬前置未满足时启动 M5）。本地工作区的 6081 空盘与截图缺失只是**本地证据副本未同步**，不是团队闭环失败——v1.0 把这两件事混为一谈，本版予以更正。结论：**P9 可以开工**，且按计划与 M5 并行，不抢关键路径。

## 2. 前置判据逐条核对

| # | P9 前置（文档口径） | 实测状态 | 判定 | 证据 |
|---|---|---|---|---|
| 1 | K0（M4 部署链）闭环 | 宿主完成；团队侧 6080+6081 实机已裁定闭环，协作者处 6081 测试成功；M5 并行开工反证硬前置已过 | ✅ | `PLAN.md:277`；`CROSSCUTTING-SCHEDULE.md` §2 K0；owner 2026-11-29 口述 |
| 2 | M3 状态机完成 | 中文标点 23 键映射、`拼:开·中[快]`、`Ctrl+Shift+Space` 备用热键、shift 映射均已落地并有宿主断言 | ✅ | `ROADMAP.md` M3 段；`framework/src/toolbar_text.cpp`；`tests/toolbar_text_test.cpp` |
| 3 | 4.5 状态窗 / 状态显示完成 | 现有 `Toolbar` 为右下角只读文本条（`拼:开·中[快]`），**可点击按钮窗 `toolbar_window.*` 尚不存在**——这正是 P9 要新建的主体，不算缺失前置 | ✅ | `framework/platform/win32/ui/toolbar.{h,cpp}`；`ui/README.md` |
| 4 | F-T3 未实现的工具栏点击并入 P9 | F-T3 指示器已用 `Ctrl+Shift+G` 热键落地于 `host_key.cpp`，工具栏点击未实现，按计划并入 P9 | ✅ | `ROADMAP.md` F-T3；`framework/src/host_key.cpp` |
| 5 | 框架可复用缝（X2-a0 / A0） | `SchemeRegistry` 注入缝、A0 平台抽象已落地；`UiToolbarShow/Refresh` 接口齐备，P9 新建 UI 不改变装配契约 | ✅ | `framework/include/imfw/scheme_registry.hpp`；`ime_ui.cpp`；commits `65261f5` |
| 6 | 质量基线无新增回归 | 见 §4，五项闸门与既存基线逐项一致 | ✅ | 本次实测 |
| 7 | 并行窗口兼容性 | M5（整句/自学习）已并行开工；P9 与 M5 同在"M4 闭环后 → M6 前"窗口，文件面可隔离（见 §6） | ✅ | `PLAN.md` §13；`ROADMAP.md` §横切排期；owner 口述 |

## 3. K0 证据归属澄清（v1.1 更正）

v1.0 曾判定"账实不符"，依据是本地 `m0/vm/evidence/` 缺三张 m4 截图、本地 `reactos-nightly.qcow2` 仅 197,120 B 空盘。**这个推论的前提错了**：本地工作区只是众多协作者之一的工作副本，不是团队验收记录的唯一载体。

更正后的事实链：

1. **权威裁定**：`PLAN.md:277` 明写"dev-loop「M4 落地」轮次已走完 S0–S7……6080 开发机、6081 nightly 与 6082 stable 实机均由 owner 截图裁定闭环；6082 milestone 对照已闭环，不阻塞 M5"（2026-12-08 按 `m4-enter-6082-stable-20261127.png` 更新口径）；
2. **协作者实证**：owner 2026-11-29 确认 6081 VM 在其他协作者处测试成功，截图与验收记录随该协作者的工作副本保存；
3. **M5 旁证**：`PLAN.md:186`、`ROADMAP.md:124` 均把 K0 定为 M5 硬前置；M5 已并行开工，说明该前置在团队决策层已判定通过；
4. **本地空盘的性质**：本地 6081 是从未在本机装系统的稀疏盘，属于**本地环境未同步团队进度**，不能反证团队闭环。

处置建议：本地若要独立复现验收，向协作者索取三张截图归档回 `m0/vm/evidence/`，或在本地 6081 重装系统；这些属于"本地环境对齐"待办，**不阻塞 P9 开工**。

## 4. 质量基线复测（本次实测）

| 闸门 | 结果 | 说明 |
|---|---|---|
| `tools/check_icons.py` | **20/20 PASS** | 图标一致性 |
| `tools/check_core.py` | **8/8 PASS** | A0 核心跨平台契约 |
| `tools/check_m1.py` | **119/120** | 唯一失败 `MIT SPDX header on all source files`，即 `miniz.h` 反斜杠路径假阳性，Linux CI 通过 |
| `tools/check_docs.py` | **6/7** | 唯一失败为既存 `COMPATIBILITY-TEST-PLAN.md` 指向不存在的 `M4-GUEST-VERIFY-STEPS.md`；本文新增链接均可达，未新增失败 |
| `ctest --test-dir build-host` | **23/24** | 唯一失败 `m1-contract`，同一 Windows 路径假阳性；`mkdat-e2e` 等 23 项通过 |

全部与 2026-11-29 既有基线逐项一致，**无新增回归**。工具链使用 `C:/msys64/mingw32/bin` 在 PATH 中的 Git Bash。

> 历史值提示（2026-12-06）：上表是本评审当时的实测快照，**不是当前门禁基线**。当前值为 `check_icons` 33/33、`check_core` 10/10、`check_m1` 136/136（含 5 条 S0 类名/裁决断言）、`check_docs` 7/7、宿主 `ctest` 32/32、`seams` 全在限额内。旧的 `miniz.h` 路径假阳性与缺失文档链接均已修复，不得再按 119/120 或 6/7 判读。

## 5. 实机环境风险矩阵

P9 退出判据要求"常驻可点击工具条 + 软键盘符号页实机 PASS"，涉及点击按钮、拖动/避让工具条窗口——恰好落在 `win32k` 缺陷的触发路径上。但团队已有可用的 6081（协作者处），故这是**验收环境调度**问题，不是开工阻塞。

| Profile | 系统 | 状态 | CORE-20720 蓝屏 | 适合 P9 验收 |
|---|---|---|---|---|
| 6080 dev | 0.4.16 | 本地已装 | 受影响（拖动/缩放窗口触发 `REGION_vSyncRegion` AV） | ❌ 只做只读回归 |
| 6081 nightly | 0.4.17-dev-1420 | **协作者处已测成功**；本地副本空盘 | 含修复（`640e39c`） | ✅ 主验收环境（走协作者环境） |
| 6082 stable | 0.4.16 | 本地已装 | 同 6080 受影响 | ❌ 只做只读回归 |
| 6083 | Haiku R1/beta6 | 本地已装 | 非 Win32 IMM32 目标 | 不适用 |

蓝屏根因见 `m0/vm/logs/BSOD-6080-DIAGNOSIS.md`：与 RosPinyin 代码无关，但**拖动工具条是触发条件之一**，故 P9 真机验收应锁定 6081（协作者环境），0.4.16 两档不做拖动/缩放操作。

## 6. 与 M5 并行的边界

M5（整句与自学习，估 16–24 人日）已并行开工，`PLAN.md` §13 与 `ROADMAP.md` 都把 P9 排在"M4 闭环后 → M6 前"，与 M5 同窗口。两者文件面可隔离：

| 维度 | M5 | P9 | 冲突风险 |
|---|---|---|---|
| 主改目录 | `pinyin/`（Viterbi 解码、用户词库）、可能的宿主候选装配 | `framework/platform/win32/ui/`（新建 `toolbar_window.*`、`soft_keyboard.*`） | 低，目录不重叠 |
| UI 刷新路径 | 候选窗内容更新 | 工具栏按钮/状态刷新 | 中：若 M5 改 `ime_ui.cpp` 的 UI 调用点，需提前同步，避免同一函数两处改 |
| 注册表持久化 | 用户词库频度（M5 6.x） | 工具条位置/开关状态（11.3，与 M6 7.1/7.2 合并） | 中：键名前缀须分开（建议 `RosPinyin\Learning\` vs `RosPinyin\Status\`），避免互相覆盖 |
| 测试面 | 整句解码、自学习跨会话保留 | 逐按钮真机、软键盘上屏 | 低，可独立跑 |

纪律：P9 不写 `pinyin/`；若确需改 `framework/` 公共接口（如 `ime_ui.h`），先在协作者间同步再动；与 M5 共享的注册表操作各用独立键前缀。

## 7. 移植到非 Win32/ReactOS 平台：是否需要重构

**结论：按现有计划不需要重构，只需"核心不动 + 新增窄接口 + 另写平台后端"。** 但 P9 的落码位置决定这句话是否成立——若把按钮/软键盘的逻辑与 Win32 GDI 混写，移植时就会从"加后端"退化成"拆代码"。

依据 `PLATFORM-ABSTRACTION-PLAN.md` §4/§6 与 `HAIKU-IME-PLAN.md` A3-2：

| 层 | 内容 | 移植处置 | 判定 |
|---|---|---|---|
| 可移植核心 `framework/src/toolbar_text.cpp`、`include/imfw/toolbar_text.hpp` | 文本拼装 `拼:开·中[快]`、`toolbar_text()` / `toolbar_text_with_mode()` | **原样复用**；已在核心、Linux 可测，`check_core` 守着核心无 OS 头 | 不用改 |
| Scheme 契约 `toolbar_label()` / `toolbar_state_label(open)` | 标签与中英态，零 Win32 类型 | 原样复用，`toolbar_state_label` 默认 nullptr 对无状态方案零改动 | 不用改 |
| `ui_backend.hpp` 窄接口（A3-2，**尚未落地**） | `set_toolbar(ctx, label, state)` / `show_composition` / `hide` / `anchor` | 新增；Win32 后端包装现有 `Ui*`，不改窗口内部 | 新增，不重构 |
| Win32 渲染 `platform/win32/ui/toolbar.cpp` | 右下角停泊、`CreateCompatibleDC` / `TextOutW` / `SystemParametersInfoW` 测宽与定位 | **原样留在 win32 目录**；计划明令"不把 Win32 UI 全量重写成平台无关" | 不用改 |
| Haiku 后端 `platform/haiku/ui_haiku.cpp`（A3-1/A3-2） | `BWindow` 自绘状态窗、`MethodActivated(bool)` + Deskbar 菜单 | 新增平台实现，经窄接口接核心 | 另写，不重构 |

两个必须记账的约束：

1. **A0.5 前置收口**（`HAIKU-IME-PLAN.md` §3）：Scheme 的四个窗口类名方法（含 `toolbar_class()`）目前是纯虚且带 IMM32 的 ≤15 字符约束，Haiku 没有窗口类名。计划是把它们改为默认返回 `nullptr` 的非纯虚，Win32 装配侧加非空断言——这是"第二个前端"的前置，**P9 不得依赖这四个方法的纯虚性**。
2. **P9 落码纪律**：`toolbar_window.*` 的按钮语义/状态机桥接、`soft_keyboard.*` 的符号页数据与键位映射属于平台无关逻辑，应放 `framework/src/` + `include/imfw/`，让 `check_core` 能守；只有绘制、命中测试、停泊、注册表路径落 `platform/win32/ui/`。若反过来把逻辑埋进 Win32 TU，未来移植就得先"拆一遍"——那才是真重构。注册表持久化路径经 `Port::system_data_dir()` 取，不硬编码 `GetSystemDirectoryW`。

> 一句话：引擎/文本层天生可移植，窗口层天生平台专属，中间那层窄接口还没造。P9 只要不把平台无关逻辑写进窗口 TU，非 Win32 移植就是"新增一个后端"，工程上不需要重构。

## 8. 开工建议（按顺序）

1. **立即开工（不依赖真机）**：`toolbar_window.*` 的按钮布局、状态机桥接与 `soft_keyboard.*` 的符号页数据/键位映射，宿主 TDD 先行；纯逻辑层用现有 `toolbar_text_with_mode` 与 M3 状态机接口，不引入新平台依赖。
2. **与 M5 并行推进**：按 §6 边界隔离文件面；注册表键名先约定再落码；不碰 `pinyin/`。
3. **真机验收调度**：走协作者处已验证的 6081 环境，按 `PLAN.md` 11.4.1 逐按钮验收；键鼠由 owner/协作者手工执行，助手只做构建、部署、截图与结果整理；0.4.16 两档只做只读回归、不拖窗口。
4. **本地环境对齐（可选，不阻塞）**：向协作者索取三张 K0 截图归档，或在本地 6081 重装系统以便独立复现。
5. **持久化合并**：11.3 的注册表持久化与 M6 WBS 7.1/7.2 合并实现，不单独开工；键前缀与 M5 协调。

## 9. 复查触发条件

出现以下任一情况，应重跑本评估并升版本：

- `check_m1`/`check_docs`/`ctest` 出现非既存假阳性的新增失败 → 质量基线重估；
- M5 改动触及 `framework/platform/win32/ui/` 或 `ime_ui.h` → §6 边界重核；
- 协作者 6081 环境不可用或升级到新 nightly → §5 验收矩阵重估；
- `xingma/` 代理提交合入改变了 `framework/` 契约 → 复用缝判据重核。
