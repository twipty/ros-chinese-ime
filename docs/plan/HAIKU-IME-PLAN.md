# HaikuOS 版输入法计划：RosPinyin as a BInputServerMethod add-on

> 日期：2026-11-29
> 状态：**规划完成，A0 前置已随 commit `65261f5` 落地**；A0.5–A5 待执行。
> 定位：本文是**产品级端到端计划**（从框架契约到 add-on 装机验收）；
> [`PLATFORM-ABSTRACTION-PLAN.md`](PLATFORM-ABSTRACTION-PLAN.md) 是**框架级改造清单**，
> 两者的 A0–A4 编号一一对应，本文新增 A0.5 与 A5，不覆盖、不改写前者。
> 依据：`framework/include/imfw/{port,host,engine,scheme,session_state,emit_text}.hpp` 的当前契约、
> `pinyin/CMakeLists.txt`、`CMakePresets.json`、`docs/plan/ROADMAP.md` §X4、
> [`PLATFORM-ABSTRACTION-PLAN.md`](PLATFORM-ABSTRACTION-PLAN.md) §3 Haiku 机制对照，
> 以及 Haiku Book / Be Book 的 Input Server 官方文档。
> 纪律：不冻结 `Frontend` C ABI、不做 G2 进程隔离、不改 Win32 产品行为；X4 门控原本"只立门不排期"，
> 本文是门被触发（Haiku = 第二个非 Win32 前端消费者）之后的排期，不是对门控状态的修改。

---

## 0. 一句话目标与结论速览

**目标**：让 RosPinyin 以 `BInputServerMethod` add-on 形态运行在 Haiku `input_server` 进程中，
用户能在 Deskbar 输入法菜单里选中它，敲拼音能看到组合串/切分下划线/候选窗，选字后文本进入任意 `BTextView`。

1. **引擎、Scheme 逻辑、词库格式一概不用改**。`Engine` / `Session` / `CandidatePager` 已是零平台类型，
   `Result.segments` 与 Haiku 的 `be:clause_start/end` 天然对口——这是整条路最难的一段，已经走完了。
2. **真正要写的只有三样**：`framework/platform/haiku/` 前端（add-on 生命周期 + 事件翻译 + 组合/上屏）、
   `pinyin/host/dat_source_haiku.cpp`（`BFile` 读表）、 Haiku 构建与安装（preset + add-on 落位）。
3. **A0 留了一块礁石**：`Scheme` 接口仍有 4 个 `const wchar_t*` 窗口类名方法，其中
   `pinyin/src/scheme.cpp:167` 有 IMM32 专有的 15 字符 `static_assert`。这是 A0 清单 P1–P8 未覆盖的
   Win32 残留，必须在 A0.5 收口后才能写 Haiku add-on——否则 add-on 被迫实现一个永远用不到的 IMM32 契约。
4. **CI 不能依赖 Haiku 真机**。中间阶段全部用宿主侧纯 C++ 测试 + 契约静态检查推进；真机只在 A3/A4 的
   三个检查点上介入，避免"等环境"把项目卡死。
5. **交付物是 add-on，不是 IME DLL**。产物落到 `input_server/methods/`，数据落到
   `B_USER_DATA_DIRECTORY` 对应的 RosPinyin 目录；没有 `.ime`、没有 `ImmInstallIME`、没有 HKL。

---

## 1. 目标形态与非目标

### 1.1 交付物（A5 结束时）

```
~/config/add-ons/input_server/methods/rospinyin      # BInputServerMethod add-on（可执行/共享库）
~/config/data/rospinyin/rospinyin.dat                 # 码表（v2 格式）
~/config/data/rospinyin/rospinyin-lexicon.dat         # 词组表（M4，SHA-256 校验）
~/config/data/rospinyin/README.txt / LICENSE          # 数据权利说明
```

用户路径：Deskbar → 输入法菜单 → 选中「RosPinyin 拼音」→ 任意文本视图敲 `zhongguo` →
组合串带切分下划线 → 空格选「中国」→ 文本进入应用 → 菜单切回英文即停用。

### 1.2 非目标（写死，不得夹带）

| 不做 | 原因 |
|---|---|
| 冻结 `Frontend` C ABI | X4 门控原话："现在只有一个实现，冻结等于猜"；Haiku 是我们自己写的编译期实现 |
| 把 Win32 UI 全量重写成平台无关 | 评审 G-B 已判过：80% 是 `git mv`；大重写会让 M2 验收基线失效 |
| 引擎/词库/码表格式改动 | `Engine`/`Scheme`/`dat_format.hpp` 零平台类型，已是可移植形式 |
| G2 引擎进程隔离 | Haiku add-on 本就在 `input_server` 进程，进程隔离是另一个议题 |
| TSF / IMM32 双栈同 DLL | 见 [`DUAL-STACK-FEASIBILITY.md`](../../libernt/DUAL-STACK-FEASIBILITY.md)，与 Haiku 无关 |
| Win32 `.ime` 行为变化 | 每一阶段都要回归 Win32 基线（check_m1 + ctest + M2 验收单） |

---

## 2. A0 已交付的桥墩（本文的起点）

commit `65261f5` 已落地，以下事实是计划的前提，不要重复做：

| 构件 | 位置 | Haiku 侧要做什么 |
|---|---|---|
| `Port` / `Mutex` / `TraceClock` | `framework/include/imfw/port.hpp` | 实现 `port()`：`system_time()` 填 ticks、`BLocker` 实现 `Mutex`、日志写 `B_LOG` 或用户日志 |
| `trace_stamp.hpp` | 接收 `TraceClock` | 直接调用，无 `<windows.h>` |
| `to_utf16_units()` | `framework/src/emit_text.cpp` | Haiku 上屏用 `be:string`（UTF-8），**优先走 `u32_to_utf8()`**；`to_utf16_units()` 留给需要 UTF-16 的宿主 |
| `u32_to_utf8()` | `framework/src/utf8.cpp` | `be:string` 直接消费 |
| 键码表下沉 | `framework/platform/win32/imm32/key_char_win32.hpp` | Haiku 从 `bytes`/`raw_char` 填 `KeyEvent::ch`，**不需要 VK 表** |
| UI 上下文 | `UiRuntime` / `UiFeedback` | add-on 单进程多会话，天然按 `BMessenger` 隔离 |

**A0 回测基线**（后续每阶段都要保持）：`check_core 8/8`、`check_m1 119/120`、
`check_docs 6/7`、host `ctest 23/24`；三个失败均为既存假阳性（SPDX 反斜杠 ×2、M4 证据文件缺失）。

---

## 3. A0.5 前置：收口 Scheme 的 IMM32 残留契约

**为什么必须先做**：`imfw::Scheme` 目前有 4 个窗口类名方法，签名是 `const wchar_t*`：

```cpp
virtual const wchar_t* ui_server_class() const = 0;      // ≤15 字符（IMM32 IMEINFOEX 硬约束）
virtual const wchar_t* composition_class() const = 0;
virtual const wchar_t* candidate_class() const = 0;
virtual const wchar_t* toolbar_class() const = 0;
virtual bool configure(void* parent) const;              // parent 实为 HWND
```

`pinyin/src/scheme.cpp:167` 的 `static_assert(... <= 15, ...)` 与 `xingma/src/shape_scheme.cpp`
的实现都证明这是 IMM32 装配语义，不是输入法逻辑。Haiku add-on 没有窗口类名，也不需要 `HWND`。

| # | 文件 | 修改 |
|---|---|---|
| A0.5-1 | `framework/include/imfw/scheme.hpp` | 四个窗口类名方法改为默认返回 `nullptr` 的非纯虚；`configure(void*)` 保持默认 `false`。**不删除**——Win32 装配仍要靠它们注册窗口类 |
| A0.5-2 | `framework/platform/win32/imm32/imm_entry.cpp` | ImeInquire 侧加非空断言：Win32 装配下这四个类名必须存在，缺失即编译/启动失败 |
| A0.5-3 | `tests/host_key_test.cpp` 等 | 确认假 Scheme 不再被强制实现窗口类名 |
| A0.5-4 | `tools/check_core.py` | 新增 2 项契约：核心 Scheme 无必填窗口类名、Win32 装配侧有非空断言 |
| A0.5-5 | Win32 回归 | `check_m1` / `ctest` / M2 验收单全部保持基线；`rospinyin.ime` 行为字节级一致 |

**门禁**：`check_core 10/10`、`check_m1 119/120`、`ctest 23/24` 不变；Win32 `.ime` 构建产物行为不变。

---

## 4. Haiku 机制 ↔ 本项目概念映射

依据 Haiku Book / Be Book 的 Input Server 文档：

| 本项目概念 | Win32 / IMM32 | Haiku |
|---|---|---|
| 宿主形态 | 每进程加载 `.ime` DLL | `input_server` 单进程加载 add-on，服务所有应用 |
| 入口 | `ImeInquire` / 16 导出 | C 函数 `instantiate_input_method()` → `BInputServerMethod` 子类 |
| 生命周期 | `DllMain` 零工作 | `InitCheck()` 轻量、`MethodActivated(bool)` 响应选中 |
| 会话 key | `HIMC` | `be:reply_to` 的 `BMessenger` / target view |
| 按键 | `ImeProcessKey` → `ImeToAsciiEx` | `BInputServerFilter::Filter(BMessage*, BList*)` 的 `B_KEY_DOWN`（`bytes`/`raw_char`/`modifiers`） |
| 键→字符 | `key_char_win32.hpp` 的 VK 表 | `bytes` 已是 UTF-8，直接填 `KeyEvent::ch`，不用 VK 表 |
| 组合串 | 自绘窗口 + `WM_IME_*` | `B_INPUT_METHOD_CHANGED`：`be:string` + `be:clause_start/end` |
| `Result.segments` | 组合窗下划线 | **直接映射** `be:clause_start/end` |
| 候选窗 | 自绘，`GetCaretPos` 定位 | `BWindow` 候选窗，`LOCATION_REQUEST` 的 `be:location_reply` 定位 |
| 上屏 | `WM_IME_CHAR` TRANSMESSAGE | `be:confirmed` + `B_INPUT_METHOD_STOPPED` + `EnqueueMessage(B_KEY_DOWN(bytes))` |
| 中英状态 | `ImmGetOpenStatus` + 工具条 | `MethodActivated(bool)` + 自绘状态标识 |
| 锁 | `CRITICAL_SECTION` | `BLocker` / `BAutolock` |
| 数据目录 | `GetSystemDirectoryW` | `BPath(B_USER_DATA_DIRECTORY...)` |
| 时钟 | `GetLocalTime` / `GetTickCount` | `system_time()` |
| 启动红线 | `DllMain` 零工作 | `InitCheck()` 不碰 Media/Network；add-on 启动极早 |

**结论**：Haiku 的组合协议比 IMM32 更贴近框架现有 UTF-8 契约（`Composition` 与 `segments` 都是 UTF-8），
别扭的反而是 Win32 那套 `WM_IME_CHAR`。这也是为什么 A0 先做纯化而不是先写 add-on。

---

## 5. 阶段分解 A1–A5

> A1–A4 与 [`PLATFORM-ABSTRACTION-PLAN.md`](PLATFORM-ABSTRACTION-PLAN.md) §5 一一对应；
> A5 是本文新增的产品化阶段（配置/打包/发布）。每阶段末都有门禁，不通过不进下一阶段。

### A1 — Haiku 空 add-on 探针

**目标**：add-on 被 `input_server` 加载/卸载无泄漏，Deskbar 菜单可见，`Filter()` 能收到按键并写日志；**不接引擎、不产出中文**。

| # | 文件 | 修改 |
|---|---|---|
| A1-1 | `framework/platform/haiku/ime_addon.cpp`（新增） | `instantiate_input_method()` + `BInputServerMethod` 子类；`InitCheck()` 只读数据、不碰服务；`MethodActivated(bool)` 记录状态 |
| A1-2 | `framework/platform/haiku/key_translate_haiku.cpp`（新增） | `B_KEY_DOWN` → `KeyEvent`：从 `bytes`/`raw_char` 填 `ch`，从 `modifiers` 填 ctrl/alt，翻译 Backspace/Esc/Enter/Shift |
| A1-3 | `framework/platform/haiku/port_haiku.cpp`（新增） | `BLocker` / `system_time()` / 日志实现，满足 `port()` 的单一定义 |
| A1-4 | `CMakeLists.txt` + `CMakePresets.json` + `framework/platform/haiku/CMakeLists.txt`（新增） | 新增 `haiku-x86_64` / `haiku-arm64` preset，顶层加 `elseif(HAIKU)` 挂载平台目录，产出 add-on 到 `input_server/methods` |

> **落位裁决（2026-12-01 owner）**：Haiku 平台源码统一落在 `framework/platform/haiku/`，与现有
> `framework/platform/win32/` 对称；原计划中的顶层 `platform/haiku/` 路径全部作废。
> **链接裁决（2026-12-01 owner）**：A1 是空探针，**不链接 `imfw-engine` 核心**——只把
> `ime_addon.cpp` + `key_translate_haiku.cpp` + `port_haiku.cpp` 编成 add-on。`port.hpp` /
> `host.hpp` / `trace_stamp.hpp` 均为 OS-free 纯 header，`port()` 是唯一非 inline 符号，
> 由 `port_haiku.cpp` 提供。这样 `clang --target=x86_64-unknown-haiku` + Haiku SDK 头即可编译，
> 绕开 `clang --target=haiku` + host libstdc++ 无法编译平台中立核心的问题。
> 真正的引擎链接推迟到 A2，届时一并解决 Haiku 交叉工具链（官方 GCC 或分离编译）路线。

**门禁**：加载/卸载 20 轮无内存增长；`Filter()` 日志能看到 `B_KEY_DOWN`；Win32 基线不变。

### A2 — 引擎与数据接入

**目标**：Haiku 上敲拼音能在文本视图里看到组合串与切分下划线（对齐 M2 验收的组合串项）。

| # | 文件 | 修改 |
|---|---|---|
| A2-1 | `pinyin/host/dat_source_haiku.cpp`（新增） | `BFile` 读 `.dat` + 词库，沿用 `lexicon_guard` 的 SHA-256 硬失败策略 |
| A2-2 | `pinyin/CMakeLists.txt` | `if(WIN32) … elseif(HAIKU) …` 选数据源；`ROSPINYIN_REQUIRE_SYSTEM_TABLE` 语义对两者都生效 |
| A2-3 | `framework/platform/haiku/haiku_host.cpp`（新增） | 实现 `Host`：组合串经 `B_INPUT_METHOD_CHANGED`（`be:string` + `be:clause_start/end`）显示；中英状态用 `MethodActivated` + 本地标志 |
| A2-4 | `framework/platform/haiku/session_store_haiku.cpp`（新增） | 会话 key 用 `be:reply_to` 的 `BMessenger`，`STARTED` 时创建、`STOPPED` 时释放 |

**门禁**：组合串/下划线在真机可见；`segments` 的 UTF-8 字节偏移与 `be:clause_start/end` 单位一致（见 §8 未决问题 3）。

### A3 — 候选、定位与上屏

**目标**：对齐 `M2-ACCEPTANCE.md` 的操作序列（组合、翻页、数字选字、退格、Esc、中英切换），在 Haiku 文本视图上手工执行。

| # | 文件 | 修改 |
|---|---|---|
| A3-1 | `framework/platform/haiku/ui_haiku.cpp`（新增） | `BWindow` 候选窗；锚点来自 `LOCATION_REQUEST` 的 `be:location_reply`/`be:height_reply`；无 `B_INPUT_METHOD_AWARE` 时依赖 input server 弹窗 |
| A3-2 | `framework/include/imfw/ui_backend.hpp`（新增，窄接口） | `show_composition(ctx, utf8, segments, pager)` / `hide(ctx)` / `set_toolbar(ctx, label, state)` / `anchor(ctx)`；Win32 后端包装现有 `Ui*`，不改窗口内部 |
| A3-3 | `framework/platform/haiku/haiku_host.cpp` | 上屏：`be:confirmed` + `B_INPUT_METHOD_STOPPED` + `EnqueueMessage(B_KEY_DOWN(bytes))`；事件顺序与 `KeyResult::commit` 一致 |
| A3-4 | 键位策略 | 中文标点、全角/半角、`[快]/[全]` 走核心 `handle_key`，Haiku 适配器只把 `B_KEY_DOWN` 翻译进去 |

**门禁**：M2 操作序列在 `BTextView` 上全部通过；`B_INPUT_METHOD_AWARE` 与非 aware 应用都能正确定位。

### A4 — 构建矩阵与回归

**目标**：双平台构建、静态闸门、CI 全绿。

| # | 内容 |
|---|---|
| A4-1 | `CMakePresets.json` 补 `haiku-x86_64` / `haiku-arm64`，`check_m1.py` / `check_docs.py` 增加 Haiku 平台分支 |
| A4-2 | `tools/check_core.py` 增加 Haiku 侧契约：`framework/platform/haiku/` 无 Win32 头、无 VK 常量、`port()` 单一实现 |
| A4-3 | CI：Linux 核心测试不变；新增 Haiku 构建 job（或至少语法编译 + add-on 落位检查） |
| A4-4 | 每阶段 Win32 回归：`check_core` / `check_m1` / `ctest` / `check_docs` 四套基线不变 |

**门禁**：双平台 preset 均构建成功；CI 全绿（三个既存假阳性除外）。

### A5 — 配置、打包与发布（本文新增）

**目标**：从"能编译的 add-on"变成"用户装得上的输入法"。

| # | 内容 |
|---|---|
| A5-1 | 设置入口：`configure()` 在 Haiku 上改为打开自绘 `BWindow` 首选项（词库路径、中英状态默认值、[快]/[全]），不复用 IMM32 `HWND` 语义 |
| A5-2 | 安装脚本：add-on 复制到 `input_server/methods/`，`.dat` 与词库复制到 `~/config/data/rospinyin/`，卸载清理 |
| A5-3 | 数据权利：随包附 `LICENSE`/`NOTICE`，明确码表来源与许可（沿用拼音侧的 MIT 与数据声明） |
| A5-4 | 验收单：新增 `docs/releases/haiku-0.1.0.md`，记录 guest/真机版本、tier 等级（对齐 `COMPATIBILITY-TEST-PLAN.md` 的平台轴） |
| A5-5 | 文档：`framework/README.md` 模块地图补 Haiku 平台行；`docs/README.md` 登记本文与验收单 |

**门禁**：全新 Haiku 环境按脚本安装 → Deskbar 可见 → 输入正常 → 卸载后无残留。

---

## 6. 测试策略：真机稀缺下的推进方式

| 层次 | 环境 | 覆盖范围 | 何时跑 |
|---|---|---|---|
| 核心契约 | Linux 宿主 | `check_core`（含 A0.5 的 2 项新增）、`check_m1`、`check_docs` | 每个 commit |
| 单元测试 | Linux 宿主 ctest | 引擎/键策略/utf8/pager（16 测试 + 新增 Haiku 契约） | 每个 commit |
| 语法/装配 | Haiku 交叉或语法编译 | add-on 入口、`port()` 实现、CMake 落位 | A1 起 |
| 真机功能 | Haiku VM 或真机 | §7 验收序列 | A2、A3、A5 三个检查点 |

**原则**：能在宿主侧证明的，绝不等真机；真机只用来验证宿主侧证明不了的东西（事件时序、窗口定位、字体渲染）。

---

## 7. 验收标准（对齐 M2 操作序列）

| # | 操作 | 期望 |
|---|---|---|
| V1 | Deskbar 菜单选中 RosPinyin | add-on 加载，`InitCheck()` 成功，菜单项高亮 |
| V2 | 敲 `zhongguo` | 组合串显示「zhongguo」，切分下划线在 `zhong`/`guo` 之间 |
| V3 | 空格 / 数字选字 | 候选窗翻页、选「中国」，文本进入 `BTextView` |
| V4 | 退格 / Esc | 逐码回退；Esc 取消组合不污文本 |
| V5 | Shift 切中英 | 中文标点/全角随状态切换；英文态直通 |
| V6 | 多应用焦点切换 | A/B 两个文本视图的组合串互不串味（单 add-on 进程隔离） |
| V7 | 卸载 / 重载 | 卸载无残留；`input_server` 重载 add-on 20 轮无泄漏 |
| V8 | 缺词库 | SHA-256 不匹配时硬失败并给出可读日志，不静默退化成单字 |

---

## 8. 风险登记与未决问题

| # | 风险/问题 | 影响 | 缓解 / 裁决点 |
|---|---|---|---|
| 1 | `Scheme` 的 4 个窗口类名方法 + `configure(HWND)` 是 IMM32 残留 | A0 清单未覆盖，add-on 被迫实现无用契约 | **A0.5 先收口**（见 §3）；owner 确认默认返回 `nullptr` 方案 |
| 2 | `B_INPUT_METHOD_AWARE` 与非 aware 应用行为不同 | 候选窗在两种路径下定位可能失败 | A3 真机双路径验证；失败时退化到 input server 弹窗 |
| 3 | `segments` 单位未定义（UTF-8 字节偏移 vs 码点偏移） | `be:clause_start/end` 对不上，下划线错位 | A2 明确单位并写进 `engine.hpp` 契约注释 + 单元测试 |
| 4 | `input_server` 单进程多会话，`BMessenger` 唯一性 | 多应用同时激活时会话串味 | V6 专项验收；必要时加 team/thread 复合 key |
| 5 | Haiku 字体链与 `wchar_t` 宽度 | 生僻字显示、候选窗绘制 | 核心 `utf8_to_wide` 已适配 4 字节；候选窗字体选型在 A3 定 |
| 6 | `.dat` 词库分发位置 | 多用户与卸载清理策略 | A5-2 定案：用户数据目录，按用户隔离 |
| 7 | add-on 启动极早，Media/Network 未就绪 | 初始化崩溃 | `InitCheck()` 只读本地数据，不碰服务（A1 红线） |
| 8 | 无 Haiku 真机导致项目停滞 | 阶段卡在环境等待 | §6 测试策略：宿主侧推进，真机只卡 3 个检查点 |

---

## 9. 依赖与工时口径

```
A0（已完成，commit 65261f5）
   │
   ▼
A0.5 契约收口 ──► A1 空 add-on ──► A2 组合串 ──► A3 候选/上屏 ──► A4 构建矩阵 ──► A5 打包发布
   │                 │               │               │               │               │
核心 ctest       输入事件可达    UTF-8 组合串     M2 操作序列    双平台 CI 全绿    真机装机验收
check_core 10    add-on 不泄漏   segments 对齐   真机手打        文档登记完成
Win32 回归                        切分下划线
```

- **关键路径**：A0.5 → A1-3（`port()` 实现）→ A2-3（`Host` 实现）→ A3-1（候选窗）。
- **可并行**：A1-2 键翻译与 A1-3 `port()` 可并行；A2-1 数据源与 A2-3 `Host` 可并行；
  A4 CI 与 A5 安装包可与 A3 并行准备。
- **工时口径**：本文不写日期（避免与 `CROSSCUTTING-SCHEDULE.md` 的排期口径冲突），
  按"阶段 × 门禁"估人日；owner 裁决启动后填入该表。
- **停止条件**：任一阶段门禁不通过，不进入下一阶段；Win32 既有验收每阶段回归一次。

---

## 10. 证据来源

- 项目内：`framework/include/imfw/{port,host,engine,scheme,session_state,emit_text}.hpp`、
  `framework/src/{emit_text,utf8}.cpp`、`pinyin/{CMakeLists.txt,src/scheme.cpp,host/dat_source_win.cpp}`、
  `xingma/src/shape_scheme.cpp`、`CMakePresets.json`、`tools/check_core.py`、
  `docs/plan/ROADMAP.md` §X4、`docs/plan/COMPATIBILITY-TEST-PLAN.md`
- 计划与评审：`PLATFORM-ABSTRACTION-PLAN.md` §3/§5、`PLAN-MODULARIZATION.md` §3 X4、
  `FRAMEWORK-ROUTE-A-REVIEW.md` §3.3/§4/§5、`ARCH-AUDIT-VERIFICATION.md` A-P1-8
- Haiku 官方：[The Input Server](https://api.haiku.nz/kits/input/introduction.html)、
  [BInputServerMethod](https://api.haiku.nz/kits/input/input-server-method.html)、
  [Input Method Events / Be Book](http://haiku-os.org/legacy-docs/bebook/BInputServerMethod_Overview.html)、
  [Developing IME Aware Applications](https://www.haiku-os.org/documents/dev/developing_ime_aware_applications)

> 本文所有文件级判断均来自当前源码与公开文档。A0.5–A4 可在不启动 Haiku 移植的前提下先做大部分；
> A2 起需要真实 Haiku 环境验证事件时序与窗口行为。任何阶段都不得修改 Win32 产品行为。
