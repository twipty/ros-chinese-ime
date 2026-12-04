# 面向 HaikuOS 等第二平台的 framework 抽象化改造清单

> 日期：2026-11-29
> 状态：**A0 已实施并回测通过（2026-11-29）**；A1–A4 仍为待执行清单。
> A0 实施记录：16 改 + 5 新增 + 1 删除，分布在 `framework/`/`tests/`/`tools/`/`docs/`（其中 `framework/README.md` 模块地图与三份 docs 为合回后补记）；新增 `tools/check_core.py` 承担核心跨平台契约，`check_m1.py` 保持 Win32 平台闸门不变。回测：check_core 8/8、check_m1 119/120（唯一失败为既存 SPDX 假阳性）、check_docs 6/7（既存 M4 证据缺失）、host ctest 23/24（同 SPDX 假阳性）、Win32 与 trace 两个 preset 均构建成功。A0 在项目外工作副本完成后定点合回，未触碰并行开发中的 `xingma/`。
> 与清单的偏差：A0-1 的 `kTracePath` 保留在核心头（纯数据常量，X2-e6 断言绑定，Win32 Port 实现需要）；A0-4 的 `TransMsgSlot`/WM_IME_CHAR 常量保留在核心头（check_m1 绑定），但新增纯 `to_utf16_units()`，`emit_text()` 改为委托它；A0-6 中 `GlyphProbe` 在当前 HEAD 已不存在（X2-b 已处理），`g_hInst` 因属 DLL 实例生命周期语义保持不变。
> 依据：[`PLAN-MODULARIZATION.md`](PLAN-MODULARIZATION.md) 的 X4 门控、[`FRAMEWORK-ROUTE-A-REVIEW.md`](../reviews/FRAMEWORK-ROUTE-A-REVIEW.md) 的架构复核、[`ARCH-AUDIT-VERIFICATION.md`](../reviews/ARCH-AUDIT-VERIFICATION.md) 的 A-P1-8，以及 Haiku 官方 Input Server 文档。
> 与计划的关系：**Haiku 正是 X4 里"出现第二个前端消费者（非 Win32）"这个触发条件**。本文只把"触发后先做什么"写成可执行清单，不修改 G1/G6 状态，也不冻结任何 ABI。

---

## 0. 结论速览

1. **引擎与方案层不用改**。`Engine` / `Scheme` / `session_state` 已经零 Windows 类型，X4 门控里"方案可插拔"早就兑现；Haiku 需要的是**宿主前端**，不是重写引擎。
2. **真正要改的是五处**：平台服务注入（时钟/日志/锁/路径）、键码归一化、`emit_text` 的 IMM 语义、会话 key、UI 后端接口。其中 `trace_stamp.hpp` 在 `ROSPINYIN_TRACE` 下把 `<windows.h>` 带进了公共头，是必须先摘掉的那根刺。
3. **Haiku 与现有 `Result.segments` 天然对口**：Haiku 的 `B_INPUT_METHOD_CHANGED` 用 `be:clause_start` / `be:clause_end` 表达切分，正好对应 `Result.segments`；`be:string` 是 UTF-8，也对应框架的 UTF-8 composition 契约。这是"抽象化可行"的最强证据。
4. **先做与平台无关的预处理，再碰 Haiku 代码**：X3-b 的 per-instance 隔离是 P0——Haiku 输入法 add-on 在 `input_server` 单进程里服务所有应用，现有 `g_hInst` / `g_stats` / `g_last_geometry` 全局状态会直接串味。

---

## 1. 为什么 Haiku 触发 X4，而 TSF 不算

[`PLAN-MODULARIZATION.md`](PLAN-MODULARIZATION.md) §3 写死 X4 的触发条件之一是"出现第二个前端消费者（非 Win32 / 非进程内 / 独立进程）"。逐条对照：

| 候选 | 是否触发 X4 | 原因 |
|---|---|---|
| RosXingMa（形码） | ❌ | 只是第二个 **Scheme**，不是第二个宿主；走的仍是 IMM32 |
| TSF TIP | ⚠️ 部分 | 仍是 Win32 进程内前端，但契约完全不同；见 [`DUAL-STACK-FEASIBILITY.md`](../../libernt/DUAL-STACK-FEASIBILITY.md) |
| **HaikuOS 输入法 add-on** | ✅ **完全触发** | 非 Win32、跑在 `input_server` 进程、API 是 C++ add-on 而非 DLL 导出 |

同时，[`FRAMEWORK-ROUTE-A-REVIEW.md`](../reviews/FRAMEWORK-ROUTE-A-REVIEW.md) §4 明确写过"不重写 UI 层为平台无关，**因为 Win32 窗口代码没有第二个平台消费者**"。Haiku 出现后这个前提不再成立——但结论仍不是"全量重写 UI"，而是"给 UI 加一层窄接口，Win32 代码原样留在自己的目录"。

---

## 2. 现状分层与污染点

### 2.1 已经干净的部分（不要动）

| 位置 | 规模 | 判定 |
|---|---:|---|
| `framework/include/imfw/engine.hpp` | — | 纯 C++，明确 "no Windows headers, no IMM32" |
| `framework/include/imfw/host.hpp` + `framework/src/host_key.cpp` | — | 键策略无 `VK_*`，`Host` 是平台半边的抽象；`KeyResult::commit` 是**显式输出通道** |
| `framework/include/imfw/session_state.hpp` | — | 引擎 + 分页器 + 状态标志，零平台类型 |
| `framework/include/imfw/candidate_pager.hpp` / `src/candidate_pager.cpp` | — | 纯逻辑，可值传递 |
| `framework/include/imfw/utf8.hpp` + `src/utf8.cpp` | — | 已按 `sizeof(wchar_t)` 适配 UTF-16 / UTF-32 |
| `framework/include/imfw/scheme.hpp` | — | 零 Win32 类型（评审实测逐字节未变） |
| `pinyin/`（除 Windows 数据源） | 1,596 行 | 平台无关 |

### 2.2 需要处理的污染点

| # | 位置 | 问题 | 影响 |
|---|---|---|---|
| **P1** | `framework/include/imfw/trace_stamp.hpp:27,81-94` | 在 `ROSPINYIN_TRACE` 下 `#include <windows.h>`，调用 `GetLocalTime` / `GetTickCount`，还硬编码 `C:\rospinyin-trace.log` | 公共头不再是"无 OS 依赖"；Haiku trace 编译直接断 |
| **P2** | `framework/include/imfw/key_char.hpp` | VK 数值表（`0x20`/`0xBD`…）虽无 `windows.h`，但语义是 Win32 键码 | Haiku 的 `B_KEY_DOWN` 给的是 `raw_char` / UTF-8 `bytes`，不需要 VK 表；留在核心会诱导后来者继续塞平台常量 |
| **P3** | `framework/include/imfw/emit_text.hpp` + `src/emit_text.cpp` | `TransMsgSlot` / `WM_IME_CHAR`(0x0286) / `kMaxEmitMessages` 都是 IMM32 契约，却放在 `imfw-engine` | "核心无平台语义"被破坏；Haiku/TSF 都不能用 |
| **P4** | `framework/platform/win32/imm32/session_store.cpp` + `ui/ime_ui.cpp` | 会话 key 是 `rpimm::InputContext`（HIMC）；`CRITICAL_SECTION` 是 Win32 专用 | TSF/Haiku 需要各自的 key 与锁 |
| **P5** | `framework/platform/win32/{imm32,ui}/` | `g_hInst` / `g_stats` / `g_last_geometry` / `GlyphProbe` / `WindowRegistry` 全局单例（A-P1-8） | **Haiku 是 P0**：`input_server` 单 add-on 服务所有应用，全局状态必然串味 |
| **P6** | `pinyin/host/dat_source_win.cpp` | `GetSystemDirectoryW` + `CreateFileW` + 词库哈希校验；`pinyin/CMakeLists.txt` 的 `if(WIN32)` 把它接进 `rospinyin-engine` | 框架外隐藏平台锚点；Haiku 需要 `dat_source_haiku.cpp` |
| **P7** | `tools/check_m1.py` | 63 项断言硬编码 `framework/platform/win32/...` 路径与 16 导出 | 新平台目录加入后，静态闸门需拆成"核心通用断言 + 平台专属断言" |
| **P8** | `CMakeLists.txt` / `framework/CMakeLists.txt` | `if(WIN32)` 之外无平台分支；`ime/`、安装器、`httpdl` 全挂 WIN32 | Haiku add-on 目标无处安放 |

> 注意：`KeyResult::commit` 已经解决了旧评审 §3.3 指出的"`on_key` 没有输出通道"缺陷。现在的问题不是"commit 能不能出来"，而是"出来之后由谁、以什么平台语义送出去"。

---

## 3. Haiku 输入法机制对照

依据 Haiku Book / Be Book 的 Input Server 文档：

- add-on 类型：`BInputServerMethod`，放在 `input_server/methods` 目录，开机由 `input_server` 加载；
- 入口：C 函数 `instantiate_input_method()` 返回实例；构造后调 `InitCheck()`；用户从 Deskbar 输入法菜单选中时调 `MethodActivated(bool)`；
- 按键：继承 `BInputServerFilter::Filter(BMessage*, BList*)`，处理 `B_KEY_DOWN`（含 `key` / `modifiers` / `states` / `bytes` / `raw_char` 字段）；
- 组合：`EnqueueMessage()` 投递 `B_INPUT_METHOD_EVENT`，opcode 为 `B_INPUT_METHOD_STARTED` / `CHANGED` / `STOPPED` / `LOCATION_REQUEST`；`be:string` 是 UTF-8，`be:clause_start`/`be:clause_end` 表达切分，`be:confirmed` 表示确认；
- 定位：`LOCATION_REQUEST` 的回复带 `be:location_reply` / `be:height_reply`，是候选窗锚点；
- 应用侧视图带 `B_INPUT_METHOD_AWARE` 标志时自行绘制组合串；否则 input server 弹窗并补发 `B_KEY_DOWN`；
- 约束：add-on 在启动早期加载，Media/Network 等服务可能尚未就绪；必须自己清理内存与线程。

映射表：

| 本项目概念 | Win32 / IMM32 | Haiku |
|---|---|---|
| 宿主形态 | 每进程加载 `.ime` DLL | `input_server` 单进程加载 add-on（服务所有应用） |
| 会话 key | `HIMC` | `be:reply_to` 的 `BMessenger` / target view |
| 按键入口 | `ImeProcessKey` → `ImeToAsciiEx` | `BInputServerFilter::Filter()` 的 `B_KEY_DOWN` |
| 键→字符 | `key_char(vk, shift)` | `bytes` / `raw_char`（已有 UTF-8，无需 VK 表） |
| 组合串 | 自绘组合窗 + `WM_IME_*` | `B_INPUT_METHOD_CHANGED` 的 `be:string` + `be:clause_start/end` |
| `Result.segments` | 组合窗下划线 | **直接映射** `be:clause_start/end` |
| 候选窗 | 自绘候选窗，`GetCaretPos` 定位 | `BWindow` 候选窗，`LOCATION_REQUEST` 定位 |
| 上屏 | `WM_IME_CHAR` TRANSMESSAGE | `be:confirmed` + `B_INPUT_METHOD_STOPPED` + `EnqueueMessage(B_KEY_DOWN(bytes))` |
| 中英状态 | `ImmGetOpenStatus` + 自绘工具条 | `MethodActivated(bool)` + Deskbar 菜单 / 自绘状态窗 |
| 锁 | `CRITICAL_SECTION` | `BLocker` / `BAutolock` |
| 数据目录 | `GetSystemDirectoryW` | `BPath(B_USER_ADDONS_DIRECTORY...)` / 数据文件目录 |
| 启动红线 | `DllMain` 零工作 | `InitCheck()` 轻量，不碰 Media/Network |

**结论**：Haiku 的组合协议比 Win32 IMM32 更贴近框架现有的 UTF-8 契约（`Composition` 与 `segments` 都是 UTF-8），真正别扭的反而是 Win32 侧那套 `WM_IME_CHAR` 消息。

---

## 4. 目标分层

```
imfw-core/  （纯 C++17，零 OS 头、零 OS 常量、Linux 可测）
  engine / scheme / session_state / candidate_pager
  key_route / host_key / Host / KeyResult::commit
  utf8 + u32_to_utf8                 ← 新增，给 Haiku be:string / TSF 用
  Port（平台服务接口：时钟/日志/锁/路径）  ← 新增，摘掉 windows.h
  UiBackend（渲染接口：show/hide/anchor/toolbar） ← 新增，窄接口

framework/platform/win32/
  imm32/   （现有 16 导出，改为实现 Port + UiBackend）
  ui/      （现有窗口代码原样保留，只改调用签名）
  ts/      （未来 TSF TIP，可选）
framework/platform/haiku/
  ime_addon.cpp          instantiate_input_method / InitCheck / MethodActivated
  key_translate_haiku.cpp B_KEY_DOWN → KeyEvent（填 ch，不用 vk 表）
  haiku_host.cpp         Host 实现：EnqueueMessage + B_INPUT_METHOD_EVENT
  session_store_haiku.cpp key = be:reply_to / BMessenger
  ui_haiku.cpp           BWindow 候选窗 + LOCATION_REQUEST 锚点
  port_haiku.cpp         BLocker / 时钟 / 日志路径
pinyin/host/
  dat_source_win.cpp     （保留）
  dat_source_haiku.cpp   （新增：BFile 读取 + 同样的哈希校验）
```

**接口纪律**（沿用 X4）：只定义 **C++ 内部接口**，不冻结 `Frontend` C ABI。等出现"第三方二进制方案插件"需求时再谈 ABI——Haiku 只是第二个消费者，不是外部插件需求。

---

## 5. 文件级修改清单

### A0 与平台无关的预处理（可立刻做，不依赖 Haiku 环境）

| # | 文件 | 修改 |
|---|---|---|
| A0-1 | `framework/include/imfw/trace_stamp.hpp` | 删除 `<windows.h>`、`GetLocalTime`、`GetTickCount`、`kTracePath`；改成接收 `Port&` 或直接传已格式化的时间戳字符串。格式函数 `put_two/put_three/put_uint` 留在核心 |
| A0-2 | `framework/include/imfw/port.hpp`（新增） | 定义窄接口：`now_ticks()`、`local_time()`、`log_line()`、`system_data_dir()`、`make_mutex()`。Win32 实现放 `framework/platform/win32/port_win32.cpp`，Haiku 放 `framework/platform/haiku/port_haiku.cpp` |
| A0-3 | `framework/include/imfw/key_char.hpp` | 标注为 Win32 专用并移到 `framework/platform/win32/imm32/key_char_win32.hpp`；核心 `KeyEvent::ch` 由适配器填，不再依赖 VK 表 |
| A0-4 | `framework/include/imfw/emit_text.hpp` / `src/emit_text.cpp` | 把"UTF-32 → UTF-16 码元"纯化到核心（`to_utf16_units()`），`TransMsgSlot`/`kImeCharMessage`/`kMaxEmitMessages` 移到 `framework/platform/win32/imm32/` |
| A0-5 | `framework/include/imfw/utf8.hpp` / `src/utf8.cpp` | 新增 `u32_to_utf8()`（Haiku `be:string`、TSF `SetText` 都要用） |
| A0-6 | `framework/platform/win32/{imm32,ui}/` | 完成 X3-b：`g_hInst` / `g_stats` / `g_last_geometry` / `GlyphProbe` / `WindowRegistry` 改为 per-instance 上下文；**Haiku 的前置条件** |
| A0-7 | `tools/check_m1.py` | 拆成"核心通用断言（无 OS 头、无平台常量）+ 平台专属断言（Win32 16 导出）"，不再把 `framework/platform/win32/...` 当唯一真值 |

**门禁**：`ctest` 与 `check_m1` 全绿，Win32 `.ime` 行为与改造前一致（用 M2 验收单回归）。A0 不依赖 Haiku，也不会改变 Win32 产品行为。

### A1 Haiku 空 add-on 探针

| # | 文件 | 修改 |
|---|---|---|
| A1-1 | `framework/platform/haiku/ime_addon.cpp`（新增） | `instantiate_input_method()` + `BInputServerMethod` 子类；`InitCheck()` 只读数据、不碰服务；`MethodActivated(bool)` 记录状态 |
| A1-2 | `framework/platform/haiku/key_translate_haiku.cpp` | `B_KEY_DOWN` → `KeyEvent`：从 `raw_char`/`bytes` 填 `ch`，从 `modifiers` 填 ctrl/alt，翻译 Backspace/Esc/Enter/Shift |
| A1-3 | `framework/platform/haiku/port_haiku.cpp` | `BLocker` / 时钟 / 日志实现；A1 不链接 `imfw-engine`，`port()` 由本文件提供单一定义，真机交叉编译走 clang --target + Haiku SDK 头 |
| A1-4 | `CMakeLists.txt` + `cmake/` | 新增 `haiku` 平台分支与 toolchain preset；产出 add-on 到 `input_server/methods` |

**门禁**：add-on 被 `input_server` 加载/卸载无泄漏，Deskbar 菜单可见，`Filter()` 能收到按键并写日志；**不接引擎、不产出中文**。

### A2 引擎与数据接入

| # | 文件 | 修改 |
|---|---|---|
| A2-1 | `pinyin/host/dat_source_haiku.cpp`（新增） | `BFile` 读 `.dat` + 词库，沿用 `lexicon_guard` 的 SHA-256 硬失败策略 |
| A2-2 | `pinyin/CMakeLists.txt` | `if(WIN32) … elseif(HAIKU) …` 选数据源；`ROSPINYIN_REQUIRE_SYSTEM_TABLE` 语义对两者都生效 |
| A2-3 | `framework/platform/haiku/haiku_host.cpp` | 实现 `Host`：组合串通过 `B_INPUT_METHOD_CHANGED`（`be:string` + `be:clause_start/end`）显示；中英状态用 `MethodActivated` + 本地标志 |
| A2-4 | `framework/platform/haiku/session_store_haiku.cpp` | 会话 key 用 `be:reply_to` 的 `BMessenger`，`STARTED` 时创建、`STOPPED` 时释放 |

**门禁**：Haiku 上敲拼音能在文本视图里看到组合串与切分下划线（对应 M2 验收的组合串项）。

### A3 候选、定位与上屏

| # | 文件 | 修改 |
|---|---|---|
| A3-1 | `framework/platform/haiku/ui_haiku.cpp` | `BWindow` 候选窗；锚点来自 `LOCATION_REQUEST` 的 `be:location_reply` / `be:height_reply`；无 `B_INPUT_METHOD_AWARE` 时依赖 input server 弹窗 |
| A3-2 | `framework/include/imfw/ui_backend.hpp`（新增，窄接口） | `show_composition(ctx, utf8, segments, pager)` / `hide(ctx)` / `set_toolbar(ctx, label, state)` / `anchor(ctx)`。Win32 后端包装现有 `UiShow/UiHide/UiToolbar*`，不改窗口内部 |
| A3-3 | `framework/platform/haiku/haiku_host.cpp` | 上屏：`be:confirmed` + `B_INPUT_METHOD_STOPPED` + `EnqueueMessage(B_KEY_DOWN(bytes))`；事件顺序与 `KeyResult::commit` 一致 |
| A3-4 | 键位策略 | 中文标点、全角/半角、`[快]/[全]` 走核心 `handle_key`，Haiku 适配器只负责把 `B_KEY_DOWN` 翻译进去 |

**门禁**：对齐 `M2-ACCEPTANCE.md` 的操作序列（组合、翻页、数字选字、退格、Esc、中英切换），在 Haiku 文本视图上手工执行。

### A4 构建与分发

| # | 内容 |
|---|---|
| A4-1 | Haiku toolchain preset（`CMakePresets.json`），x86_64 / arm64 目标 |
| A4-2 | add-on 安装脚本：复制 `.dat` 与词库到数据目录、add-on 到 `input_server/methods`；卸载清理 |
| A4-3 | CI：Linux 核心测试保持不变；新增 Haiku 构建 job（或至少语法编译）与 `check_docs.py` / `check_m1.py` 新平台分支 |
| A4-4 | 文档：更新 `framework/README.md` 的模块地图，`docs/README.md` 登记本文 |

---

## 6. 明确不要做的事

1. **不要冻结 `Frontend` C ABI**。X4 门控的原话是"现在只有一个实现，冻结等于猜"；Haiku 是第二个消费者，但仍是我们自己写的编译期实现。
2. **不要把 Win32 UI 全量重写成平台无关**。评审 G-B 已判过：80% 是 `git mv`，真正需要的是窄接口包装；大重写会让现有 M2 验收基线失效。
3. **不要动 `Scheme` / `Engine` 契约**。它们零 Win32 类型，已经是方案层解耦的兑现点。
4. **不要把引擎挪进独立进程（G2）**。Haiku add-on 本来就在 `input_server` 进程，进程隔离是另一个议题，别顺手夹带。
5. **不要在网络/媒体服务就绪前做异步加载**。Haiku add-on 启动极早；我们无云、无账号的设计在这里反而是优势。

---

## 7. 门禁顺序

```
A0 预处理 ──► A1 空 add-on ──► A2 组合串 ──► A3 候选/上屏 ──► A4 构建分发
   │              │              │              │              │
核心 ctest    输入事件可达    UTF-8 组合串   M2 操作序列    双平台 CI 全绿
check_m1      add-on 不泄漏   segments 对齐   真机手打      文档登记完成
Win32 回归                    切分下划线
```

任一阶段不通过，不进入下一阶段；Win32 `.ime` 的既有验收在每一阶段都要回归一次。

---

## 8. 未决问题

1. Haiku 的 `B_INPUT_METHOD_AWARE` 应用与非 aware 应用行为不同：候选窗在两种路径下是否都能正确定位，需实机验证。
2. `input_server` 单 add-on 进程中，多个应用同时激活时 `BMessenger` 作为会话 key 是否足够唯一（还要考虑同一 view 的团队/线程切换）。
3. Haiku 的 `BTextView` 对 `be:clause_start/end` 的渲染是否严格成对；我们的 `segments` 是 UTF-8 字节偏移还是码点偏移，需在 A2 明确（当前框架未规定单位）。
4. Haiku 上 `wchar_t` 宽度与字体链：核心 `utf8_to_wide` 已适配 4 字节，但候选窗字体/BWindow 绘制需要重新选型。
5. `.dat` 词库分发位置：跟随 add-on 目录还是用户数据目录，涉及多用户与卸载清理策略。

---

## 9. 证据来源

- 项目内：`framework/README.md`、`framework/CMakeLists.txt`、`framework/include/imfw/{engine,host,scheme,session_state,emit_text,key_char,trace_stamp,utf8}.hpp`、`framework/src/{host_key,emit_text,utf8}.cpp`、`framework/platform/win32/CMakeLists.txt`、`framework/platform/win32/ui/README.md`、`pinyin/CMakeLists.txt`、`pinyin/host/dat_source_win.cpp`、`tools/check_m1.py`、`tools/check_docs.py`
- 计划与评审：`docs/plan/PLAN-MODULARIZATION.md` §3 X4、`docs/plan/CROSSCUTTING-SCHEDULE.md` G1/G6、`docs/reviews/FRAMEWORK-ROUTE-A-REVIEW.md` §3.3/§4/§5、`docs/reviews/ARCH-AUDIT-VERIFICATION.md` A-P1-8
- Haiku 官方：[The Input Server](https://api.haiku.nz/kits/input/introduction.html)、[BInputServerMethod](https://api.haiku.nz/kits/input/input-server-method.html)、[Input Method Events / Be Book](http://haiku-os.org/legacy-docs/bebook/BInputServerMethod_Overview.html)、[Developing IME Aware Applications](https://www.haiku-os.org/documents/dev/developing_ime_aware_applications)

> 本文所有文件级判断都来自当前源码与公开文档。A0 可在不启动 Haiku 移植的前提下先做；A1 之后的所有步骤都需要真实 Haiku 环境验证。
