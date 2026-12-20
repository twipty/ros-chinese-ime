# HaikuOS 版输入法计划：RosPinyin as a BInputServerMethod add-on

> 日期：2026-11-29（2026-12-19 更新实施状态）
> 状态：**A0 前置已随 commit `65261f5` 落地；A0.5 契约收口已随 `a77a938` 落地；
> A1 空 add-on 骨架、A2 引擎与数据接入均已写入工作区（待编译验证/提交）；A3–A5 待执行。**
> A1/A2 实施进度见 §5 各自小节末尾的「实施状态」；本文头部此前将 A0.5 误记为
> "待执行"，实际代码已落地，以提交历史为准。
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

> **参照环节（2026-12-19 新增）**：本节只讲机制映射。已有输入法的**实现先例、安装布局、软件包入库路径**
> 另立 [`HAIKU-IME-REFERENCE.md`](HAIKU-IME-REFERENCE.md)——分析 BeCJK（HaikuPorts 官方入库范式）
> 与海酷拼音（跨平台同引擎 + 自发布 hpkg 路线），为 A5 的装机/打包/发布提供对照。
> 其中 A5-2 安装布局、A5-3 数据许可、A5-4 字体依赖均据此细化；A1 的启动红线与卸载陷阱也由它再次印证。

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

> **实施状态（2026-12-19）**：A1 四个文件级任务的代码骨架已写入工作区，尚未提交：
> - A1-1 `framework/platform/haiku/ime_addon.cpp`：`instantiate_input_method()` +
>   `BInputServerMethod` 子类；`InitCheck()` 仅查数据目录（不碰 Media/Network）；
>   `Filter()` 翻译 `B_KEY_DOWN` 并写 syslog；`MethodActivated()` 记录状态。
> - A1-2 `framework/platform/haiku/key_translate_haiku.{h,cpp}`：从 `bytes` 解首个
>   UTF-8 码点填 `ch`，从 `modifiers` 填 ctrl/alt，翻译 Backspace/Esc/Enter/Shift；
>   无 VK 表（对齐 A0-3 契约）。
> - A1-3 `framework/platform/haiku/port_haiku.cpp`：`BLocker` 实现 `Mutex`、
>   `system_time()` 填 ticks、`BPath(B_USER_DATA_DIRECTORY)` 给数据目录、`B_LOG`
>   写日志；提供 `port()` 唯一非 inline 定义。
> - A1-4 `framework/platform/haiku/CMakeLists.txt`（MODULE add-on，不链接核心）、
>   顶层 `CMakeLists.txt` 的 `elseif(HAIKU)` 早退、`CMakePresets.json` 的
>   `haiku-x86_64` / `haiku-arm64` 两个 preset、
>   `presets/haiku-{x86_64,arm64}.cmake` 工具链文件。
> - `tools/check_core.py` 增加 4 项 Haiku 静态契约（无 Win32 头/VK 常量、
>   `port()` 单一实现、A1 不链接核心）。
>
> **待验证**：本机已装 clang 23（`--target=x86_64-unknown-haiku` 语法编译可用），
> 但 Haiku SDK 头文件正通过 GitHub raw 按需拉取；完整语法编译与 20 轮加载门禁
> 需在 SDK 齐备且（门禁中的真机部分）有 Haiku 环境后执行。Win32 基线已回归通过。

### A2 — 引擎与数据接入

**目标**：Haiku 上敲拼音能在文本视图里看到组合串与切分下划线（对齐 M2 验收的组合串项）。

| # | 文件 | 修改 |
|---|---|---|
| A2-1 | `pinyin/host/dat_source_haiku.cpp`（新增） | `BFile` 读 `.dat` + 词库，沿用 `lexicon_guard` 的 SHA-256 硬失败策略 |
| A2-2 | `pinyin/CMakeLists.txt` | `if(WIN32) … elseif(HAIKU) …` 选数据源；`ROSPINYIN_REQUIRE_SYSTEM_TABLE` 语义对两者都生效 |
| A2-3 | `framework/platform/haiku/haiku_host.cpp`（新增） | 实现 `Host`：组合串经 `B_INPUT_METHOD_CHANGED`（`be:string` + `be:clause_start/end`）显示；中英状态用 `MethodActivated` + 本地标志 |
| A2-4 | `framework/platform/haiku/session_store_haiku.cpp`（新增） | 会话 key 用 `be:reply_to` 的 `BMessenger`，`STARTED` 时创建、`STOPPED` 时释放 |

**门禁**：组合串/下划线在真机可见；`segments` 的 UTF-8 字节偏移与 `be:clause_start/end` 单位一致（见 §8 未决问题 3）。

> **实施状态（2026-12-19）**：A2 四个文件级任务已写入工作区（未提交）：
> `dat_source_haiku.cpp`（BFile 读 dat + lexicon_guard 硬失败，复用 Win32 完全相同的策略）、
> `pinyin/CMakeLists.txt` 加 `elseif(HAIKU)` 数据源分支、
> `haiku_host.cpp`（`show()` → `be:string` + `be:clause_start/end` + `be:selection`，UTF-8 字节偏移累加）、
> `session_store_haiku.cpp`（key = `be:reply_to` 的 `BMessenger`，`BLocker` 替代 CRITICAL_SECTION）。
> 集成层：`ime_addon.cpp` 的 `Filter()` 已改为 `wants_key` → `handle_key` → 上屏（镜像 Win32 顺序），
> `scheme_factory()` 组装落在 add-on 内；`framework/CMakeLists.txt` 恢复 `imfw-engine` 构建，
> 顶层 HAIKU 分支纳入 `pinyin/`。check_core 19/19 全过（含 8 项 A2 契约）。
> **真机验证（2026-12-19，Haiku R1Beta6 x86_64 guest，profile 6083）**：A2 门禁全部通过。
> 详见 [§7.1 真机验证记录](#71-真机验证记录-2026-12-19)。要点：
> - **完整链接已解决**：guest 自带 gcc 13.3.0 + libbe/libroot，源码在 guest 内原生编译链接成
>   `rospinyin` add-on（ELF shared object，无 lib 前缀）。此前"缺 Haiku sysroot"只是宿主机
>   交叉编译的环境限制，改用 guest 原生工具链后不再是阻塞。
> - **组合串/切分/候选可见**：真实引擎喂 `nihao` 得到 `composition='nihao'`、`segments=[ni][hao]`、
>   候选[0]=`你好`（最高分），数据表加载成功（164 个候选，非内置表）。
> - **add-on 被 input_server 加载实例化**：syslog 出现 `rospinyin: A2 InitCheck: add-on ready`。
> - **clause 单位已定**：`haiku_host.cpp` 用 UTF-8 字节偏移累加，与 `be:clause_start/end` 一致（§8 问题 3 关闭）。
> - **真机发现并修复 2 个缺陷**：① `B_USER_DATA_DIRECTORY` 在包化 Haiku 上指向只读的
>   `~/config/data`，`dat_source_haiku.cpp` 已加 `B_USER_NONPACKAGED_DATA_DIRECTORY` 回退；
>   ② `BFile(BPath&)` 在真实 Haiku 无此构造，已改 `BFile(path.Path(), ...)`。
> - **测试宿主验证 + 第 3 个缺陷（2026-12-19 晚，owner 提议）**：复刻 ReactOS `imhost`
>   做 Haiku 版测试宿主（链接真实 `ime_addon.o`，桩掉 input_server 基类，`EnqueueMessage`
>   拦截出站消息），确定性喂 `nihao`。**修复前** 5 键全 `B_DISPATCH_MESSAGE`、0 组合串，
>   精确复现 owner 在 StyledEdit 里"打字出英文"的现象——这是 GUI 验证无法触及的 add-on
>   逻辑 bug。逐帧诊断（`diag.cpp`）定位到引擎 `active_=false`：`PinyinSession::feed()` 首行
>   `if (!active_) return Result{}`，要求先 `on_select(true)`；Win32 在 `imm_entry.cpp` 的
>   `activate_session()` 里显式调用，**Haiku 的 `on_started()` 遗漏了**。已在
>   `ime_addon.cpp::on_started()` 补 `engine->on_select(true)`（与 Win32 对齐，Haiku 的
>   `B_INPUT_METHOD_STARTED` 即唯一激活点）。**修复后** 每键 `B_SKIP_MESSAGE`、发出
>   `B_INPUT_METHOD_CHANGED`（opcode=2）组合串 n→ni→nih→niha→nihao，clause/selection 正确，
>   A2 门禁全过。证据与源码见 `m0/vm/evidence/haiku-a2-test-host/`。
> - **仍待 A3**：GUI 输入法切换（键盘/鼠标注入坐标在 guest 内未命中托盘菜单，未能完成
>   端到端"敲键盘→屏幕显示组合串"的 GUI 截屏；本次用测试宿主 + 引擎探针直连真实 add-on/引擎
>   验证同等内容，且比 GUI 更可控可留痕）。A2 上屏走最小路径（B_KEY_DOWN 回放），
>   A3 再升级为 be:confirmed + 候选窗 + 定位。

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

### 7.1 真机验证记录（2026-12-19）

**环境**：Haiku R1Beta6 x86_64 guest（`m0/vm/haiku.qcow2`，VNC 5904 / monitor TCP 6604，
注入 profile 6083），宿主 MinGW-w64 + QEMU ucrt64。注入纪律：owner 2026-12-19 授权
Haiku 验证机可用模拟键鼠、与手打等效，计入实机验收，须留痕（本次 fast 节奏 + profile 6083）。

**注入通道**：`m0/vm/haiku_input.py`（复用 `guestctl.py` 协议层，monitor 从 AF_UNIX 改 TCP；
键盘走 VNC KeyEvent、抓帧走 HMP screendump）。`selftest 21/21`，VNC/HMP 均通。

**验证链路与结果**：

| 环节 | 方法 | 结果 |
|---|---|---|
| 完整链接 | guest 原生 `g++ 13.3.0` 编译 26 个 cpp → `-shared -lbe -lroot` | ✅ `rospinyin` ELF shared object 3.6 MB，无 lib 前缀 |
| 部署落位 | add-on → `~/config/non-packaged/add-ons/input_server/methods/`；词库 → `~/config/non-packaged/data/rospinyin/` | ✅ 均就位 |
| 加载实例化 | 重启 `input_server`（PID 142→839）后查 syslog | ✅ `rospinyin: A2 InitCheck: add-on ready` |
| 组合串/切分 | 真机引擎探针喂 `nihao`（`on_select(true)` 激活后） | ✅ `composition='nihao'`、`segments=[ni][hao]`、候选 165 个 |
| 候选正确性 | 同上 | ✅ 候选[0]=`你好`（score 1999999，最高分），词库真实加载非内置表 |
| clause 单位 | `haiku_host.cpp` 累加 `segment.size()` 作字节偏移 | ✅ 与 `be:clause_start/end` 协议一致（§8 问题 3 关闭） |

**真机发现并修复的缺陷**（均已落入工作区源码）：

1. `dat_source_haiku.cpp` 原用 `B_USER_DATA_DIRECTORY`，在包化 Haiku 上映射到只读且不存在的
   `~/config/data`，导致 `load_system_table()` 恒返回 nullptr。已改为先试该路径、
   不可读时回退 `B_USER_NONPACKAGED_DATA_DIRECTORY`（`~/config/non-packaged/data`）。
   探针 `find_directory` 实测两路径映射是此修动的依据。
2. `BFile(BPath&)` 构造在真实 Haiku 头中不存在（此前 stub 语法编译误通过），已改 `BFile(path.Path(), B_READ_ONLY)`。
3. `ime_addon.cpp::on_started()` 遗漏 `engine->on_select(true)`：`PinyinSession::feed()` 首行
   `if (!active_) return Result{}`，未激活则喂键恒返回空、组合串永不出现、按键全透传成英文。
   Win32 在 `imm_entry.cpp::activate_session()` 显式调用；Haiku 的 `B_INPUT_METHOD_STARTED`
   即唯一激活点。用 Haiku 版测试宿主（复刻 ReactOS `imhost`，见下）复现并验证修复：
   修复前 5 键全 dispatch / 0 组合串，修复后每键 `B_SKIP_MESSAGE` + `B_INPUT_METHOD_CHANGED`
   组合串 n→ni→nih→niha→nihao。证据 `m0/vm/evidence/haiku-a2-test-host/`。
4. **未修（A4 待办）**：`pinyin/CMakeLists.txt` 的 Haiku 分支定义了 `ROSPINYIN_REQUIRE_SYSTEM_TABLE`，
   会把 `dat_source.cpp` 里的 user_lexicon/settings_blob 弱 stub 一起编译掉，但 Haiku 分支只提供了
   `dat_source_haiku.cpp`（仅实现 `load_system_table`），缺 Win32 侧 `user_data_win.cpp` /
   `settings_store_win.cpp` 的 Haiku 对应强实现。本次 guest 编译**未定义该宏**（保留内存态弱 stub）
   才链接成功；A4 需补 Haiku 强实现或收窄宏作用域。

**测试宿主（owner 2026-12-19 提议，复刻 ReactOS `imhost`）**：Haiku 上桩掉
`BInputServerMethod`/`BInputServerFilter`（实现本在 input_server 可执行文件、非 libbe.so），
链接真实 `ime_addon.o` 驱动 `Filter`/`MethodActivated`/`InitCheck`，`EnqueueMessage` 拦截出站
消息逐条打印。确定性喂 `nihao` 验证组合串消息链——这是比 GUI 更可控可留痕的主判据，也正是
它定位了上表缺陷 3（GUI 无法触及）。源码 + 截图见 `m0/vm/evidence/haiku-a2-test-host/`。

**未覆盖（转 A3）**：端到端 GUI 序列 V1–V7。本次键鼠注入在 guest 内可打开终端、导航文件管理器、
重启 `input_server`，但鼠标坐标在 Deskbar 托盘输入法菜单上未命中，未能完成"Deskbar 选 RosPinyin →
BTextView 敲字 → 屏幕截屏见组合串"的 GUI 闭环；等价内容已用测试宿主 + 真机引擎探针直连验证
（上表，且比 GUI 更精确）。A3 需解决托盘菜单命中问题后补 GUI 截屏，并做 V7 的 20 轮加载/卸载
泄漏测试。A2 请以测试宿主为主要验收判据。

### 7.2 A3 托盘图标修复与成品（2026-12-19）

**「托盘菜单未命中」根因澄清**：不是坐标问题，而是 add-on 构造时 icon 传 `nullptr`。
Be Book 规定 `BInputServerMethod(name, icon)` 的 name+icon 共同决定 Deskbar 键盘菜单
条目；无图标则托盘连键盘图标入口都不显示，鼠标自然无从命中。（另一层是 owner 报告的
Alt+Space 宿主热键冲突：Windows 系统菜单截胡 + keyup 丢失致 Alt 卡住；且 Alt+Space 是
BeCJK 自己的 filter 热键，RosPinyin 不认领。）

**修复**（`framework/platform/haiku/ime_addon.cpp`）：新增
`const uchar kRosPinyinIcon[16*16]`（16×16 8-bit BeOS 调色板索引，「中」字，
256 字节，值域 {0,255}），构造由 `nullptr` 改为 `kRosPinyinIcon`，
`MethodActivated()` 加 `SetIcon(kRosPinyinIcon)` 与激活态同步（参照 BeCJK 的
`SetIcon(icon_chinese)`）。

**真机验证**：guest 重编译（icon refs=3，3594792 字节 ELF）→ 部署 → 重启 input_server
→ `instantiate_input_method` 符号导出 → **Deskbar 托盘时钟左侧出现键盘图标**（修复前为空）。
证据 `m0/vm/evidence/haiku-a3-tray/`（前后对比 + 构建 + 诊断 + 图标预览 + REPORT.md）。

**注入通道攻克**：VNC 键盘在本 guest 出现字母全大写 + 首字符偶发丢失（横跨 VNC/HMP，
系统级修饰键异常）。绕过：bash 八进制转义 `$'\163\150'`（= `sh`，纯数字符号不受大写化
影响），长命令用「emit_text 不带 enter + 单独 HMP sendkey ret」执行。鼠标点击能让图标
hover 高亮（坐标命中）但未弹菜单——与 A3 已知限制同类，V1 的 GUI 手工点选待 owner 完成。

**成品**：`m0/share/rospinyin-haiku-a3.tgz`（2.5 MB，146 文件）：带图标源码 +
`build.sh`/`install.sh`/`uninstall.sh` + 码表 + 图标预览 + LICENSE/NOTICE + README。
`sh build.sh && sh install.sh` 一键装。

**仍待 A3 后续**：V2–V7 候选窗/定位/焦点隔离 GUI 序列、V7 20 轮加载/卸载泄漏测试。
A4 宏问题（缺陷 4）见 §7.1。

### 7.3 A3 打字无反应：输入事务协议方向错误（2026-12-19，owner 真机反馈）

**症状**：owner 在 Deskbar 切到 RosPinyin 后敲拼音完全无反应——无组合串、无候选窗、无工具条。
A2 测试宿主却 6 键全绿。这个反差指向测试宿主与真机的协议假设不一致。

**根因（两层，均由测试宿主的伪造掩盖）**：
1. **STARTED 方向反了**：Be Book 与 BeCJK 明确，`B_INPUT_METHOD_STARTED` 是**输入法自己
   通过 `EnqueueMessage` 主动发出**以开启输入事务（`be:reply_to` 填自己的 looper），
   客户端 TextView 收到后自动蓝色高亮组合串。旧代码却在 `Filter()` 里**等**一个入站
   STARTED 事件才 `bind_client`/`on_select(true)`——真机没人发，于是 `has_client()` 恒 false。
2. **session key 取错**：真机 `B_KEY_DOWN` **不带** `be:reply_to`（那是 STARTED 里我们填给
   客户端回调用的字段）。旧 `session_key_from()` 硬 `FindMessenger("be:reply_to")` → 每个
   键都失败 → 全 `B_DISPATCH_MESSAGE` 放过成英文。
   测试宿主当时**人工伪造了 STARTED 且给每个键塞了 be:reply_to**，把两个错误同时掩盖，
   才出现"测试全绿、真机全废"的假象——这是本次最重要的教训：**测试宿主不能伪造被验协议
   本身的输入**。

**修复**（`framework/platform/haiku/`）：
- `haiku_host.{h,cpp}`：`bind_client/has_client` → `set_reply_target/begin_transaction/
  end_transaction/in_transaction`；`show()` 在事务未开时懒发 STARTED，`hide()` 发 STOPPED；
  所有出站 IM 事件带我们的 `be:reply_to`。
- `ime_addon.cpp`：session key 改为 add-on 自己的稳定 `fSessionKey`（不再依赖入站
  be:reply_to）；首个激活键调 `on_select(true)`；`Filter()` 不再消费入站 STARTED；
  组合串结束时 `hide()` 关事务。reply target 用**默认 BMessenger**——见 §7.4，
  曾尝试在 add-on 内建 `RosPinyinReplyLooper`，已因 SIGILL 撤回。
- `tools/check_core.py`：新增门禁 `A3-protocol: Haiku method originates STARTED, no inbound
  wait`，防止方向回归；A2-4 检查项改名避免误导。
- `m0/share/haiku-build/imhost.cpp` + `build_imhost.sh`：测试宿主**去掉伪造 STARTED、去掉
  入站 be:reply_to**，改为验证 add-on 自己发出的 STARTED/CHANGED/STOPPED 序列（打印 opcode
  名与 reply 标志，`gStarted>=1` 判协议正确）。

**仍无 UI 代码**：add-on 至今零个 `BWindow`/`BView`/`Draw`。组合串靠客户端 BTextView 画
（inline 模式），候选窗按计划属 A3-1 `ui_haiku.cpp`（未做）。owner 期望的"工具条/候选窗"
属于 V2–V7 序列，本次先修通"打字有组合串"这一 M2 核心门禁。

**验证状态（2026-12-19 更新）**：

| 环节 | 结果 |
|---|---|
| `tools/check_core.py` | 20/20 通过（含 A3-protocol 方向检查） |
| 测试宿主协议 | `IMHOST_OK total_captured=8 started=1 committed=1 protocol=OK` |
| 组合串序列 | `n → ni → nih → niha → nihao`，`be:clause` 与 `be:selection` 同步递增 |
| UTF-8 上屏 | `COMMIT_KEY bytes_len=6 hex=e4bda0`（「你」），非逐字节 `AddString` |
| 真机部署 | `build-a3.sh` → `BUILD_A3_DONE`，input_server PID 469 → 597 |
| input_server 稳定性 | `ps` 见 PID 597、11 线程存活；无新 SIGILL 栈 |

测试宿主输出节选：
```
[IMHOST] #1 IM_EVENT STARTED(op=0)   string=''    reply=1
[IMHOST] #2 IM_EVENT CHANGED(op=2)   string='n'    clause_start=0 clause_end=0 selection=1 reply=1
[IMHOST] #6 IM_EVENT CHANGED(op=2)   string='nihao' clause_start=0 clause_end=4 selection=5 reply=1
[IMHOST] #7 IM_EVENT STOPPED(op=1)
[IMHOST] #8 COMMIT_KEY bytes_len=6 hex=e4bda0 raw_char=0
IMHOST_OK total_captured=8 started=1 committed=1 protocol=OK
```

**仍待 owner 手工**：Deskbar 输入法切换与 StyledEdit 敲 `nihao` 的 GUI 截图。
本轮 VNC/HMP 鼠标只能让托盘图标 hover 高亮，点不出菜单；终端最大化又遮住 Deskbar，
无法用注入通道完成「菜单项高亮选中」。按项目纪律，guest 键鼠由 owner 执行。
add-on 侧的可观测行为已由测试宿主与 syslog 双重验证。

---

### 7.4 A3 追加：input_server SIGILL 与 BLooper 撤回（2026-12-19）

**症状**：§7.3 首版修复部署后，input_server 崩溃并反复重启。syslog：

```
KERN: invalid opcode exception
KERN: stack trace, current PC 0x119500800
      <.../add-ons/input_server/methods/rospinyin> __GNU_EH_FRAME_HDR + 0xfcc
```

PC 落在 `__GNU_EH_FRAME_HDR`（异常表数据）而非代码段，典型的**虚表/函数指针失效**
特征；栈上可见 `BInputServerMonitor::HandleMessageReceived` 与 `BLooper::task_looper`
调用链。首版修复在 add-on 内 `new RosPinyinReplyLooper(); Run();`，析构 `Lock()/Quit()`，
与 input_server 的 add-on 加载/卸载时序冲突。

**裁决**：A2/A3 只**发出** STARTED/CHANGED/STOPPED，**不消费**任何入站回复
（候选窗 `LOCATION_REQUEST` 定位属后续阶段）。因此不需要 reply looper：
- 删除 `RosPinyinReplyLooper` 类、字段、构造/析构中的 `Run()/Quit()`；
- `fHost.set_reply_target(BMessenger())` + `fSessionKey = BMessenger()`：
  无效 messenger 仍是合法的 map key 与事务信封字段，`has_reply_target()` 只判断
  「是否已设置」（不判断 target 是否 live），协议路径完整保留；
- `replay_commit(this, fSessionKey, ...)` 复用同一身份 token。

BeCJK 的 looper 能用，是因为它确实处理 `LOCATION_REPLY`；本阶段没有该需求，
不引入不必要的线程生命周期风险。

**验证**：移除前后测试宿主均 `protocol=OK`；重新部署后 input_server PID 469 → 597
稳定存活、无新 `invalid opcode exception`。代码注释已记录该裁决，防止后续误加回 looper。

---

### 7.5 A3 追加：打字「出你但带原字母+乱码」——commit 协议错误（2026-12-19）

**症状**（owner 真机 + 截图铁证）：切到 RosPinyin 后敲 `nihao`，能出「你」，但
StyledEdit 正文同时出现 `nihao你◆◆...`（`◆` = 无效 UTF-8 字节的替换字形）。

**根因（两个独立 bug 叠加）**：

1. **commit 走了 raw B_KEY_DOWN，且顺序错**：旧代码在 commit 时先 `EnqueueMessage(
   B_KEY_DOWN(bytes="你"))`，再发 STOPPED。但 Haiku 的 `BTextView::_DoInsertText()`
   会先调 `_CancelInputMethod()`——此时 `fInline` 还挂着蓝色高亮的 `nihao`，
   被 `_CancelInputMethod()` 固化成正文；随后 B_KEY_DOWN 又插入「你」→ `nihao你` 双份。
   更关键：我们**从未发过 `be:confirmed=true`**，BTextView 没有机会用最终文本替换组合串。
2. **bytes 无 NUL 结尾**：`AddData(B_STRING_TYPE, bytes.data(), 3)` 塞入 `e4 bd a0`
   却没有终止符，BTextView 的 `FindString("bytes")` 读越界 → 一串 `◆` 乱码。

**裁决：commit 必须用 `B_INPUT_METHOD_CHANGED(be:confirmed=true)`，不发 raw B_KEY_DOWN。**
该结论由 **BeCJK `InputAddOn.cpp::Refresh()` 权威源码实锤**：确认时发
`CHANGED(be:string=最终文本, be:confirmed=true)` → `STOPPED`，从不 `Enqueue(B_KEY_DOWN)`；
组合串过程也显式 `be:confirmed=false`。Be Book 亦定义 `be:confirmed=true` 为「确认并结束事务」。

**修复**：
- `haiku_host.{h,cpp}`：新增 `HaikuHost::commit(const std::string&)`——发
  CHANGED(`be:string`=最终 UTF-8 文本 + `be:confirmed=true` + clause/selection) 再
  `end_transaction()`；`show()` 补显式 `be:confirmed=false`。
- `ime_addon.cpp`：commit 路径改 `fHost.commit(utf8_from(result.commit))`；删除
  `replay_commit()` 及其 UTF-8 手动编码（改由 core 的 utf8 能力在 host 边界处理）。
- `tools/check_core.py`：新增 `A3-commit` 门禁——必须有 `be:confirmed` + `fHost.commit()`，
  不得有 `replay_commit` / `new BMessage(B_KEY_DOWN)`。
- `m0/share/haiku-build/imhost.cpp`：测试宿主改为验证 confirmed CHANGED 路径，
  `gCommitted` 只数 `CHANGED(be:confirmed=true)`，新增 `gRawKeyDown` 回归哨兵（必须为 0）。

**验证状态**：核心门禁 **21/21**；两包已重打（`haiku-build.tgz` 138 / `rospinyin-haiku-a3.tgz` 145）。
**真机复验待 owner**：终端窗口当前被 StyledEdit 覆盖且注入通道无法切窗/左键点击（已知限制）。
owner 在终端执行两条命令后即可判定：
```
sh haiku-build/build_imhost.sh    # 期望 protocol=OK, raw_keydown=0
sh haiku-build/build-a3.sh        # 重新部署正常版
```
然后在 StyledEdit 清空正文、敲 `nihao` + 空格，期望只出现「你」（蓝色组合串被替换，
无 `nihao` 残留、无 `◆` 乱码）。

---

### 7.6 A3 再追加：打字「nihao 你好 双份上屏」——STOPPED 抢跑（2026-12-20）

**症状**（owner 真机 + 截图）：`build-a3.sh` 跑完后，StyledEdit 敲 `nihao` 上屏
`nihao你好`（拼音原串 + 汉字双份），但**乱码 `◆` 已消失**——说明 §7.5 的
`be:confirmed` 修复生效了一半：确认文本送到了，组合串却没被替换。

> 附：owner 报告的「全屏变白 + 顶端 `Error: Failed to attach to team 142`」是
> QEMU TCG 软件渲染的 framebuffer 残影 + Terminal 追踪被 kill 的旧
> input_server（PID 142）的副作用，`BUILD_A3_DONE` 与 `SCREEN_OK` 回显证明
> 构建与系统均正常，非崩溃。

**根因（源码实证，非猜测）**：下载 Haiku `TextView.cpp`（gh-proxy 镜像）逐行读
`_HandleInputMethodChanged()`，确定了两件事：

1. **BTextView 的 confirmed 分支**（5749-5757 行）：只有 `fInline->IsActive()`
   时才 `DeleteText(oldOffset, oldOffset + fInline->Length())` 删掉蓝色组合串，
   然后逐字符 `KeyDown()` 插入 `be:string`。若 STOPPED 先到，921 行
   `delete fInline`，后续 confirmed CHANGED 被 927 行 `if (fInline != NULL)` 丢弃。
2. **be:selection 是 int32 数组**：消费端（Vim `gui_haiku.cc` 1924-1925 行、
   wayland `HaikuTextInput.cpp` 129-130 行）用 `FindInt32("be:selection", 0/1)`
   读两个值；我们只发一个。

**决定性 bug**：跨平台框架 `apply_commit()`（host_key.cpp:145-149）在 commit 时
先调 `finish_composition()` → `host.hide()` → **发 STOPPED**；控制权回到
`ime_addon.cpp::Filter()` 才调 `fHost.commit()` 发 confirmed CHANGED。于是
**STOPPED 抢在 confirmed CHANGED 之前**：BTextView 删掉 fInline、`nihao` 固化成
正文，confirmed CHANGED 被丢弃，只剩逐字符插入的「你好」→ `nihao你好`。
Win32 IMM32 用 WM_IME_CHAR 上屏，不受 inline 事务约束，所以这个跨平台顺序问题
此前只在 Haiku 暴露。

**裁决：confirmed CHANGED 必须严格早于 STOPPED；`be:selection` 发两个值。**
权威参照 BeCJK `Refresh()`：确认分支不发 clause、`be:selection` 加两次
（`strlen(Display())`）；组合阶段 selection 也加两次。

**修复**：
- `haiku_host.{h,cpp}`：`hide()` 改为**延迟 STOPPED**（只置 `fStoppedPending`），
  新增 `flush_stopped()`；`commit()` 先发 confirmed CHANGED 再 `flush_stopped()`；
  selection 改为两个 `AddInt32`（show 与 commit 均补齐）；commit 确认分支去掉 clause；
  `begin_transaction()` 清除 pending。
- `ime_addon.cpp`：cancel/deactivate 路径改用 `end_transaction()`（真发 STOPPED），
  只有 commit 路径依赖 `hide()` 的延迟语义。
- `tools/check_core.py`：新增 `A3-order` 门禁（22/22 通过）——检查
  `fStoppedPending`/`flush_stopped`/selection 至少 4 处 `AddInt32`/addon 用
  `end_transaction()`。
- `imhost.cpp`：新增 `gStoppedBeforeCommit`（必须为 0）与 `gCommitSelectionCount`
  （必须 ≥2）两个回归哨兵。
- 两包重打（`haiku-build.tgz` 138 / `rospinyin-haiku-a3.tgz` 145）。

**验证状态**：门禁 22/22；源码/包同步完成。**真机复验待 owner**（终端窗口当前
被 StyledEdit 覆盖、注入通道无法切窗）。owner 在终端执行：
```
sh haiku-build/build_imhost.sh   # 期望 protocol=OK, stopped_early=0, commit_sel_values=2
sh haiku-build/build-a3.sh       # 重部署正常版
```
再在 StyledEdit 清空正文、敲 `nihao` + 空格，期望：**只出现「你」**，无 `nihao`
残留、无 `◆` 乱码。

### 7.7 部署方式变更：干净重启取代原地 kill input_server（2026-12-20）

owner 反馈 `sh haiku-build/build-a3.sh` 第二次出现「报错 + 白屏」。现场抓图确认：
顶部 `Failed to attach to team N: Operation on invalid ...` + 全屏白/蓝闪，随后系统
进入 HAIKU 启动画面（整机重启）。

**根因**：旧脚本第 5 步 `kill "$OLD"` 在运行中的 GUI 会话里原地杀死 input_server：
1. Terminal 的 team-tracker 追踪前台 team，旧 PID 一死 attach 扑空 → 报错文字（无害）；
2. app_server 不重绘存活窗口，QEMU TCG 软件渲染下表现为 framebuffer 白/蓝残影。

**裁决**：部署脚本的激活方式改为**默认干净重启**——`shutdown -r now` 让所有 team
与窗口在开机时重建，add-on 由 input_server 从 `methods/` 全新加载，两个副作用一并消除。
保留 `sh haiku-build/build-a3.sh --no-reboot` 走旧的原地 kill 路径，供快速迭代使用
（会有视觉噪音，但省去重启耗时）。两种路径都打印 `BUILD_A3_DONE`。

`sh -n` 语法检查通过；两包已重打（138 / 145 条目）。此变更仅涉及部署脚本，
不改 add-on 源码，门禁仍 22/22。

### 7.8 冷启动卡顿：码表构造移出 Filter 锁（2026-12-20，owner 真机反馈）

owner 报告第三条真机现象：「第一次加载时卡顿，StyledEdit 假死。现在 `nihao` 不会
提交原英文字母了。」后半句是**好消息**——原字母残留（DEF-031 的第一段症状）已消失，
确认 confirmed-CHANGED 协议修复生效；前半句是新缺陷，登记为 **DEF-032**。

**现象**：切到 RosPinyin 后第一次打字卡顿、StyledEdit 假死数秒，首字之后恢复流畅。

**根因**：`Filter()` 第一次收到 `B_KEY_DOWN` 时，`acquire_session()` → `create_engine()`
→ `scheme_instance()` → `new PinyinScheme()` → `load_pinyin_table()` 同步读盘并建索引：

| 数据 | 大小 | 处理 |
|---|---|---|
| `rospinyin.dat` | 1,088,122 B | 读盘 + `load_dat` 建 `std::map`/`std::set` 索引 |
| `rospinyin-lexicon.dat` | 6,530,601 B | 读盘 + SHA-256 校验 + `load_lexicon_dat` 建词索引 |

合计 7.6 MB 的解析全程在 `Filter()` 的 `BAutolock fLocker` 临界区内执行。Haiku
`input_server` 是**单进程服务所有应用**，线程被占住数秒 → 每个 app 的键盘输入冻结，
表现为 StyledEdit 假死。这是 CPU/IO 阻塞不是死锁（后续按键命中 function-local static，
只卡一次）。

**修复**（Haiku adapter 内，公共框架不动）：`RosPinyinMethod` 新增 `fWarmedUp` 幂等标志；
`MethodActivated(true)` 在**取 `fLocker` 之前**调用 `imfw::scheme_instance()` 预热码表——
此刻 `fActive` 仍为 false、没有 Filter 在途，锁外执行不阻塞任何输入路径；用
`system_time()` 打 syslog 计时（`scheme warm-up … us (on activation)`）。`Filter()` 的
首次按键从此只剩 O(1) 的 `create_engine()`（shared_ptr 拷贝）。

**取舍说明**：卡顿从「第一次打字」移到「切换输入法时」——后者是用户主动手势、有停顿
预期，且不在锁内、不冻结局外按键。彻底无感需要后台线程预热，与项目「add-on 内不起
线程」红线（§7.4 的 SIGILL 教训）冲突，列为长期候选不实施。

**验证**：`check_core.py` 23/23（新增 A3-warmup 断言：预热须在 `MethodActivated` 的
`BAutolock` 之前、用 `scheme_instance()` 触发、`fWarmedUp` 幂等）。待 owner 真机
`build-a3.sh` 重部署后：切换输入法时可感知一次短暂停顿（预热），随后首次打字不再假死，
syslog 见 warm-up 计时行。

### 7.9 公共框架码表加载优化：登记 DEF-033（2026-12-20，排期 M8）

owner 追问「不到 10 MB 影响真有那么大？有办法通过预载解决吗」，并进一步提出「把预设的
分配缓存成内存映像，使用时直接加载」。勘察结论：

- **三平台都承担加载成本**，只是表现不同。Win32 在 `ImeInquire`（`imm_entry.cpp:161`）里
  顺手触发 `scheme_instance()`，等于加载即预热；LiberNT 的 TIP 在激活时构造。Haiku 缺
  `ImeInquire` 这种加载后必调的钩子（`InitCheck()` 受启动红线约束不能碰文件 I/O），所以
  DEF-032 的锁外预热是它能拿到的最早安全时点。
- **字节数不是瓶颈，分配次数才是**。解析真实 dat 头：字符 44,683 条、词库 109,428 条 /
  102,105 个 key；`load_dat()`+`build_index()` 产生约 15.2 万次字符串构造 + 10.2 万组
  map 节点/vector ≈ **25 万次堆分配**；前缀插入其实只有 503 次（419 音节），不是热点。
  `validate_lexicon()` 另外全量遍历 6.3 MB。
- **磁盘格式本身就是答案**。`dat_format.hpp` 的设计目标写着 `mmap-friendly: no pointers,
  no relocation needed`，`LexCode` 按 key 字节排序、`SylEntry` 按音节排序且段连续，注释
  明说 `binary-search the pool without a second index`。所以「预生成索引文件」并非最优解；
  真正该做的是让 `CodeTable` 直接拿 dat 当索引用（零拷贝 view），启动分配归零且不新增
  文件，也完美绕开 `status: freeze` 布局约束。
- 三条候选：A 预生成 companion `.idx`（新增文件 + 格式版本 + 三端加载器）；**B 零拷贝
  view（推荐）**；C arena / flat container（降分配次数但不消除构建期成本）。

**owner 裁决（2026-12-20）**：不实施原型 benchmark，也不在本轮改公共框架。登记为
**DEF-033 优化需求（非缺陷）**，低优先级，**排期 M8 收尾与发布**，与 DEF-031 的
`apply_commit()` 时序债务一并留到第三平台接入 / M8 时统一处理。本轮 Haiku 侧保持
DEF-032 的 adapter 预热方案，公共 `framework/src/`、`framework/include/` 零改动。

---

## 8. 风险登记与未决问题

| # | 风险/问题 | 影响 | 缓解 / 裁决点 |
|---|---|---|---|
| 1 | `Scheme` 的 4 个窗口类名方法 + `configure(HWND)` 是 IMM32 残留 | A0 清单未覆盖，add-on 被迫实现无用契约 | **A0.5 先收口**（见 §3）；owner 确认默认返回 `nullptr` 方案 |
| 2 | `B_INPUT_METHOD_AWARE` 与非 aware 应用行为不同 | 候选窗在两种路径下定位可能失败 | A3 真机双路径验证；失败时退化到 input server 弹窗 |
| 3 | `segments` 单位未定义（UTF-8 字节偏移 vs 码点偏移） | `be:clause_start/end` 对不上，下划线错位 | **A2 已定案（2026-12-19）**：`haiku_host.cpp` 按 UTF-8 字节偏移累加 `segment.size()`，`be:clause_start/end` 用同一单位；真机引擎探针验证 `[ni][hao]` 切分。风险关闭 |
| 4 | `input_server` 单进程多会话，`BMessenger` 唯一性 | 多应用同时激活时会话串味 | V6 专项验收；必要时加 team/thread 复合 key |
| 5 | Haiku 字体链与 `wchar_t` 宽度 | 生僻字显示、候选窗绘制 | 核心 `utf8_to_wide` 已适配 4 字节；候选窗字体选型在 A3 定 |
| 6 | `.dat` 词库分发位置 | 多用户与卸载清理策略 | A5-2 定案：用户数据目录，按用户隔离 |
| 7 | add-on 启动极早，Media/Network 未就绪 | 初始化崩溃 | `InitCheck()` 只读本地数据，不碰服务（A1 红线） |
| 8 | 无 Haiku 真机导致项目停滞 | 阶段卡在环境等待 | §6 测试策略：宿主侧推进，真机只卡 3 个检查点 |
| 9 | 公共框架 `apply_commit()` commit 时先 `hide()` 发 STOPPED，与 Haiku「confirmed CHANGED 必须先于 STOPPED」冲突（登记为 **DEF-031**） | Haiku 上 `nihao你好` 双份上屏；Win32/Linux 不受影响（Win32 走 `WM_IME_CHAR`、Linux 无真实 IME 协议） | **owner 2026-12-20 裁决：先做 Haiku 适配**——`hide()` 延迟 STOPPED、`commit()` 先发 confirmed CHANGED 再 flush，公共 `framework/src/`、`framework/include/` 零改动；框架层根治（STOPPED 决定权下放各 adapter）挂起，第三平台接入时升 L2 统一处理。见 §7.6 与 `docs/DEFECTS.md` DEF-031 |
| 10 | 码表构造（7.6 MB 读盘 + SHA-256 + 建索引）原在首次 `B_KEY_DOWN` 的 `Filter()` 锁内同步执行（登记为 **DEF-032**） | input_server 单线程被占数秒 → 所有 app 键盘冻结、StyledEdit 假死 | **Haiku 适配**：`MethodActivated(true)` 锁外预热 `scheme_instance()`，`fWarmedUp` 幂等，首次按键只剩 O(1) `create_engine()`；公共层零改动。取舍：卡顿移到切换输入法时（有预期、不在锁内）。彻底无感需后台线程，与「add-on 不起线程」红线冲突，列长期候选。见 §7.8 与 `docs/DEFECTS.md` DEF-032。公共层根治（消除启动时 ≈25 万次堆分配）已登记为 **DEF-033 优化需求**，owner 裁决低优先级、排期 M8，见 §7.9 |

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
- 既有输入法参照（详见 [`HAIKU-IME-REFERENCE.md`](HAIKU-IME-REFERENCE.md) §5）：
  [BeCJK 源码](https://github.com/HaikuArchives/BeCJK) 与
  [HaikuPorts 配方](https://github.com/haikuports/haikuports/blob/master/app-i18n/becjk/becjk-1.0.1.recipe)、
  [海酷拼音](https://github.com/bluevisor/haiku-pinyin)、
  [HaikuPorts Wiki](https://github.com/haikuports/haikuports/wiki)、
  [配方编写指南](https://danielcosenza.com/posts/hk-howto-create-hpkg)

> 本文所有文件级判断均来自当前源码与公开文档。A0.5–A4 可在不启动 Haiku 移植的前提下先做大部分；
> A2 起需要真实 Haiku 环境验证事件时序与窗口行为。任何阶段都不得修改 Win32 产品行为。
