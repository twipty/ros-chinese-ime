# LiberNT 移植开发计划（IMM32 + TSF/TIP 双轨）

> 状态：**2026-12-07 制定，2026-12-08 按项目进度重评并加入 LiberNT TSF/TIP 轨**。
> owner 指令：「开始针对 liberNT 开发，列出需修改的点，制定开发计划」「项目进度已更新，请重新评估；liberNT 侧增加 TSF/TIP 的部分」。
> 本文不改写既有评估文档，只把它们收敛成有行号、有门禁、有证据的可执行清单。
> **2026-12-15 架构口径（owner）**：arm64 与 riscv 暂不做实机测试；发行时仅提供标注为实验性（experimental）的构建，不纳入支持矩阵、不阻塞 amd64/x64 发行门。
> ⚠️ **2026-12-14：标题里的「双轨」已收敛为单线，当前口径见 [ROUTE.md](ROUTE.md)**——`LiberNT = TSF/TIP`、`ReactOS = IMM32`，A 泳道的 IMM32 x64 从本计划剥离（若做只为 ReactOS 未来 64 位，与本计划解耦）。本文原有段落按 K8 保留原文，不再作为门禁依据。
> ⚠️ **2026-12-14 P0 收口：T0.2 判据已由 owner 正式改写为等价判据**（0804 为活动语言后 TIP 自动激活并实际激活上屏）；本文 §3.2 表中的「输入语言对话框能列出并选中」是历史判据，已降级为平台缺口，不再作为门禁。当前判据与决策记录见 [ROUTE.md](ROUTE.md) §2 R0 表 / §6-2 / §11。
> 范围：**IMM32 仍是一份代码通吃 ReactOS + LiberNT 的主线**；**TSF/TIP 是仅给 LiberNT 新增的第二产物**（`rospinyin-tip.dll`），与 IMM32 共用引擎/数据/策略。ReactOS 侧不启用 TIP。
> G6：原「明确非目标」**按本次 owner 指令收紧为「LiberNT 专项，触发已发生」**，但 `../docs/plan/CROSSCUTTING-SCHEDULE.md` 的 G6 行仍是旧口径，需 D9 同步后才算正式改状态。
> 配套评估：[PORTABILITY-ASSESSMENT.md](PORTABILITY-ASSESSMENT.md)、[IME-CLAIM-VERIFICATION.md](IME-CLAIM-VERIFICATION.md)、[DUAL-STACK-FEASIBILITY.md](DUAL-STACK-FEASIBILITY.md)、[WINDOWS-LIBERNT-UNIFICATION.md](WINDOWS-LIBERNT-UNIFICATION.md)。

---

## 0. 2026-12-08 重新评估

### 0.1 项目进度变化（已核实）

| 项 | 昨天（12-07 制定时） | 今天（重评后） | 对计划的影响 |
|---|---|---|---|
| HEAD | `67058fa` | **`7fc0594`**，远端 9 个提交（12-06）、61 文件 +3052/-304 | 本文所有行号已按新 HEAD 复核 |
| 版本 | `pipa-v0.1.2` | **`pipa-v0.2.1` / `rubus-v0.2.1`**（`ime/version.h:17-29`） | 冻结资产版本口径更新；不另写第二份字面量 |
| 门禁 | `check_m1.py` 130/130 | **137/137**；`check_docs.py` 7/7 | 新增检查必须一并过，不能只过旧门禁 |
| 代码面 | M6 软键盘/工具条在途 | M6 U6 改造、pipa M6 UI 栈同步到 rubus/CJK fallback、settings-store 与 CI 修复、DEF-010 反引号 VK 修正均已入库 | IMM 宿主层与 UI 层已变，TSF 复用盘点按新代码重做（见 T 组） |
| R23 验收 | dev-loop S2「未测试」 | `m0/vm/evidence/M6-REWORK-GUEST-VERIFY-STEPS.md:3-7` 记载 **12-06 双机实机验收完成**（186 张截图）；owner 2026-12-08 确认在另一台电脑验收通过，R23 功能收口，12-04「未测试」状态已被取代 | **PRE-1 已关闭**：2026-12-08 按 owner 指令把 dev-loop 第13轮整轮归档至 `.devloop/归档/第14轮/`，确认门重置，不再阻塞新 L2 轮次 |
| 注入工具 | `guestctl.py`（未提交） | `m0/vm/qmp.py` + `QMP-EQUIVALENCE-PROTOCOL.md` 已入库；QMP 实测修正了 Shift/符号与 `grave_accent` 坑 | D3 从「给 guestctl 加 6084」变为「guestctl 与 qmp 二选一/并行」；等效性 A/B 不再是门禁（owner 12-08 确认模拟键鼠与手打等效），6084 仍需单独授权后才定通道 |
| 注入授权 | 12-07 三台放开 | `QMP-EQUIVALENCE-PROTOCOL.md` 头部与 §5 已标注 12-06「仅 6080」为历史口径，被 12-07 三台放开与 12-08 等效裁定取代；三台注入与手打等效 | **PRE-4 必须明确**：6084 LiberNT 是否可注入、用哪条通道（未授权只做只读抓帧） |
| LiberNT 上游 | 静态评估基于 11-29 快照 | issue #758 复查：仍 **open / Backlog**，`updated_at=2026-11-26`，仅 2 条评论，无新 TSF 中文输入进展 | 上游未提供现成简中 TIP；TSF/TIP 仍须自研，评估结论不变 |

### 0.2 开工前提（全部需要 owner 拍板）

| # | 前提 | 为什么阻塞 | 现状 |
|---|---|---|---|
| ~~PRE-1~~ | ~~dev-loop 状态漂移：R23 已双机验收但状态.json 仍 S2/未测试~~ | **已解除**：2026-12-08 owner 确认 R23 验收通过并选定整轮归档收口 | 第13轮已归档到 `.devloop/归档/第14轮/`，阶段重置 S0、确认门清空；PRE-1 关闭 |
| PRE-2 | 本机无 `x86_64-w64-mingw32-g++`，`presets/` 不存在；CI 只有 MINGW32（`windows-build`、`xingma-build`） | 64 位 IMM 与 TIP 产物都要走 x64 工具链 | 走 CI MINGW64 job，或 owner 本机装交叉工具链 |
| PRE-3 | 官方 LiberNT 只有 amd64/arm64/riscv 预装盘，i386 仅源码构建 | 阶段 0 只能 amd64 + WoW64/CLI；i386 验收是阶段 3 依赖 | TSF/TIP 先只做 amd64；i386 TIP 是否要另立轮次待定 |
| PRE-4 | 6084 LiberNT 的注入授权与通道选择（三台的文档冲突已按 12-08 等效裁定关闭） | 阶段 0 的 CLI 探针与 T0 的 TIP 激活都需要键鼠 | 未确认前只做 HMP 只读抓帧，不敲键 |
| PRE-5 | 12-08 同步时 `git stash push` 留下 `stash@{0}`，含 7 个已跟踪文档的本地改动（注入纪律相关：docs/README、HANDOVER、COMPATIBILITY-TEST-PLAN、PRELOAD-PROBE、probe-n.sh、vm-doubleclick.py、vnc_key.py） | D5/D6/D7 的文档基线取决于这些改动是否恢复；直接 `stash pop` 会与远端 9 提交冲突 | 需 owner 决定：逐文件挑拣恢复 / 以远端为准只补必要段落 |
| PRE-6 | TSF/TIP 范围未定：最小可输入 TIP，还是对齐 M2 全功能？双包互斥策略？ | 决定 T1/T2 工作量与安装器分支形态 | 本计划按「最小可输入 TIP → 对齐 M2」分 T0/T1 两门禁，不预设一步到位 |

### 0.3 不变量

1. **M0 红线**：安装器自身不写 `HKCU\Keyboard Layout\Preload`、不设默认输入法；`../tools/check_m1.py:479-495` 的三键 allowlist 是硬门。TSF 注册链路同样不得偷偷设默认 TIP。
2. **白名单是证据的投影**：`../tools/install-rospinyin/platform_guard.hpp:22` 在实机证据归档前保持只认 `ReactOS`；CLI `/step1..4` 是验证通道。
3. **冻结资产成套同步**：`payload_base64.hpp`（IME/CLI/DAT/LEX 四 blob）↔ `payload_blob.hpp` ↔ `installer_logic_test.cpp:323-356` ↔ `tools/make_release.py` ↔ CI release job；`ime/version.h` 是唯一版本真值（现 `pipa-v0.2.1`）。
4. **版本上限**：`../tools/check_release_version.py:188-202` 仍只从 `reactos*` ISO 名解析上限（0.4.17）；LiberNT 的 `26100.1` 不匹配该正则，**门禁通过不等于新平台受控**。
5. **一份引擎，两个前端**：IMM32 与 TSF 共用 `imfw-engine` / `rospinyin-engine` / 拼音 Scheme / `.dat`；禁止把平台分支写进引擎、数据格式或键策略。
6. **证据不互相替代**：ReactOS 6081/6082、LiberNT IMM32、LiberNT TSF 各自独立验收；Mozc/Rime 的成功只证明平台 TSF 栈可用。

---

## 1. 事实校准（行号已按 `7fc0594` 复核）

| # | 旧文档说法 | 当前事实 | 影响 |
|---|---|---|---|
| E1 | `WINDOWS-LIBERNT-UNIFICATION.md:129` 指向 `imm_entry.cpp:226` 的 `offsetof` 断言 | 断言在 `../framework/platform/win32/imm32/key_translate.cpp:101-109` | 改错文件则 x64 仍硬失败 |
| E2 | `imm_entry.cpp` 有 `TransMsgSlot↔TransMsg` 断言 | 在 `key_translate.cpp:97-99`；`check_m1.py:1099` 禁止 `offsetof(` 回到入口文件；精确字符串断言已移到 `check_m1.py:346,353` | 门禁与编译同步看三处 |
| E3 | trace 构建缺 `<imm.h>` / MSVC 弱符号重复定义 | 两项均已失效（现均显式包含 `<imm.h>`；`ROSPINYIN_REQUIRE_SYSTEM_TABLE` 编译掉弱桩） | 不做 |
| E4 | 「32 位 HKL 序列化」是主要阻塞 | libernt 自身同样 `HandleToUlong + L"%08X"` | 不改 HKL |
| E5 | `IME-CLAIM-VERIFICATION.md:111`「不做键鼠注入」 | 该限制只针对 6084 LiberNT（未授权）；6080/6081/6082 自 12-08 起模拟键鼠与手打等效，QMP 协议历史冲突已在头部与 §5 标注 | 以 PRE-4 为准；D7 已按此口径处理 |
| E6 | `COMPATIBILITY-TEST-PLAN.md:57` 的 `/status` 判据 `995,029` B | 内嵌 IME 解压后 1,198,840 B（`payload_base64.hpp:351203`） | 判据需重核 |
| E7 | 多处引用 `main-nt10` 分支 | 出片分支是 `master` | 取证以 `master` 为准 |
| E8 | G6「明确非目标，不在本计划内启动」 | owner 本次指令使 LiberNT TSF/TIP 进入计划；`CROSSCUTTING-SCHEDULE.md:61` 尚未改 | D9 同步 G6 行，避免计划与门控打架 |
| E9 | ~~「R23 未测试、S2 待确认」~~ | 12-06 双机验收 + owner 12-08 确认已取代旧状态 | 已校准：第13轮整轮归档收口，状态漂移消除；PRE-1 关闭 |

---

## 2. 需修改的点（按层，行号以新 HEAD 为准）

优先级：**P0** = 不开就编译不过/跑不通；**P1** = 功能正确性与证据链必需；**P2** = 健壮性/文档。
分级：**L1** = 未超原功能影响模块，登记 `../docs/DEFECTS.md`，不进 dev-loop；**L2** = 跨域/公共层/冻结资产，走完整 dev-loop S0–S7。

### 2.1 构建与静态门禁（A 组）

> **2026-12-14 状态注（K8）**：下表 A1/A2 的「现状 / 改动」写的是制定时（12-07）的待办状态，现已实施——`key_translate.cpp` 双分支断言 + `check_m1` 宽度感知门禁（A1/A2）12-08 落地，12-14 本机 x64 全量构建 exit=0、`check_m1` 180/180 复核通过；A3–A8（x64 preset / toolchain / CI job / 白名单分档）同批落地。但 A 泳道（IMM32 x64）已从当前计划剥离，当前唯一口径见 [ROUTE.md](ROUTE.md)。表格原文按 K8 保留，不再作为门禁依据。

| # | 文件:行 | 现状 | 改动 | 优先级 / 分级 |
|---|---|---|---|---|
| A1 | `framework/platform/win32/imm32/key_translate.cpp:101-109` | `defined(_WIN32) \|\| defined(__i686__) \|\| defined(__i386__)` 在 x64 也成立，`(8==4)` 硬失败 | 收窄为 `defined(_WIN32) && !defined(_WIN64)` 或按 `sizeof(void*)==4`，补 LP64 断言 | **P0 / L2** |
| A2 | `tools/check_m1.py:346,353` | 精确字符串断言 A1 旧文本 | 与 A1 同步，参数化两套断言；`check_m1.py:1099` 的「入口文件禁 `offsetof(`」保留 | **P0 / L2** |
| A3 | `CMakePresets.json:28-41,74-85,102-131` | 仅 i686 的 `win32-mingw`/`win32-cross` | 新增 `win64-mingw`/`win64-cross` 并注册 buildPresets | **P0 / L2** |
| A4 | `presets/x86_64-w64-mingw32.cmake`（新建） | `presets/` 不存在，cross 依赖外部环境变量 | 提供可入库 x64 toolchain；顺带记录 i686 干净克隆不可复现 | **P0 / L2** |
| A5 | `.github/workflows/ci.yml:96-143,211-279` | `windows-build` 与 `xingma-build` 均为 MINGW32 | 新增**独立** MINGW64 job；两个 i686 job 不动 | **P0 / L2** |
| A6 | `.github/workflows/ci.yml:27-49` | Linux 语法检查不定义 `_WIN32`，A1 守卫被跳过 | 加 `-D_WIN32 -D_WIN64` 语法检查；先验证 `tools/syntax_stub/` 的 Win64 可用性 | **P0 / L2** |
| A7 | `.github/workflows/ci.yml:144-182` | 全部产物统一禁 Vista+/UCRT | 按目标分档：i686/ReactOS 严格；x64/LiberNT 允许但仍断言无意外 DLL | **P0 / L2** |
| A8 | `tools/check_m1.py:1396-1401` | 只要求三个 preset | 加入 x64 preset 与 CI 引用断言 | P1 / L2 |
| A9 | `cmake/StaticRuntime.cmake:26-41`、`CMakeLists.txt:41-48` | ReactOS 静态 CRT 特化，无架构变量 | x64 MinGW 先沿用静态链；可选 `ROSPINYIN_TARGET_ARCH` | P1 / L2 |
| A10 | `README.md:87-90` | 构建说明只写 i686 | 补 x64 与 TIP 构建命令 | P2 / L1 |

### 2.2 安装器与注册链路（B 组）

| # | 文件:行 | 现状 | 改动 | 优先级 / 分级 |
|---|---|---|---|---|
| B1 | `tools/install-rospinyin/install.cpp:87-98` | `GetSystemDirectoryW` 在 WOW64 下指向 SysWOW64 | 安装器随 `.ime` 升 64 位；保留 32 位则改 `GetNativeSystemDirectoryW` | **P0 / L2** |
| B2 | `tools/install-rospinyin/install.cpp:290-336` | 注册表调用默认视图 | 显式 `KEY_WOW64_64KEY` 或集中能力探测 | **P0 / L2** |
| B3 | `tools/install-rospinyin/install.cpp:349-366` | `/step2` 调 `ImmInstallIMEW` 后不读回副作用 | `/status` 增加**只读** HKL/Preload 落点诊断，不碰 `check_m1.py:479-495` allowlist | P1 / L2 |
| B4 | `tools/install-rospinyin/install.cpp:802` | 注释「we never wrote one」 | 改「我们不写，平台可能写」；按阶段 0 结论决定兜底 | P1 / L2 |
| B5 | `tools/install-rospinyin/install.cpp:63-68` | `Layout Display Name` 固定 `system32` | 实测 LiberNT 的 `SystemRoot` 与资源 ID -1024 | P1 / L2 |
| B6 | `tools/install-rospinyin/platform_guard.hpp:22` | 白名单只有 `ReactOS` | 证据齐备后才加 libernt 串（先读 guest 精确值） | P1 / L2（证据门禁） |
| B7 | `tools/install-rospinyin/gui.cpp:316-335` | 不校验 payload PE 位数 | 与 B6 同批加只读 PE/版本资源校验，防 32/64 错装 | P1 / L2 |
| B8 | `tests/installer_logic_test.cpp:56-73` | 断言 libernt 被拒 | 随 B6 同步 | P1 / L2 |
| B9 | `payload_base64.hpp:351202-351221`、`tests/installer_logic_test.cpp:323-356` | 四 blob 尺寸/CRC/SHA 固定 | 仅当 GUI 包要带 64 位 IMM 或 TIP 时成套重打包 | **P0 / L2（冻结资产）** |
| B10 | `tools/check_m1.py:479-495` | 注册表三键 allowlist、禁默认输入法 API | 任何新增写操作（含 TIP 注册）必须显式过闸，不能偷改 allowlist | **P0 / L2（门禁）** |
| B11 | `tools/install-rospinyin/install.cpp:282-288` | `hkl_to_uint` + `%08X` | 不改；补注释说明是 IMM32 契约 | P2 / L1 |
| **B12** | `tools/install-rospinyin/install.cpp`（新增 `/tsf` 分支）、`gui.cpp`、`tests/installer_logic_test.cpp` | 仅 IMM 注册链路 | 新增 TIP 注册：`HKCR\CLSID\{...}\InprocServer32`、`RegisterProfile`、类别注册、`InstallLayoutOrTip(L"0804:{CLSID}{GUID}")`；卸载走 `UnregisterProfile` + `ILOT_UNINSTALL`；**与 IMM 强制互斥**，不写 Preload 默认值 | **P0 / L2（T2）** |

### 2.3 平台抽象与句柄宽度（C 组）

| # | 文件:行 | 现状 | 改动 | 优先级 / 分级 |
|---|---|---|---|---|
| C1 | `framework/platform/win32/imm32/imm32_abi.h:28-43` | `ImeInfo`/`TransMsg` 宽度安全但无字段断言 | 补与真头及 16 导出签名的 `static_assert` | P1 / L2 |
| C2 | `imm32_abi.h:13`、`framework/include/imfw/dat_format.hpp:10,157-167` | 注释仍写 32-bit target | 改为宽度中性；尺寸断言保留 | P2 / L1 |
| C3 | `trace_line.h:37,67`、`trace_line.cpp:46-48`、`imm_entry.cpp:208-228`、`dllmain.cpp:80-81` | trace 用 `unsigned long` 截 HIMC/HINST | 统一 `uintptr_t` | P2 / L1 |
| C4 | `framework/platform/win32/ui/ui_window.cpp:25-31,111-135` | ReactOS 字体链 | 按 Win11 字体集重排，保留兜底 | P2 / L1 |
| C5 | `pinyin/host/dat_source_win.cpp:138`、`user_data_win.cpp:28`、`settings_store_win.cpp:32`、`framework/platform/win32/port_win32.cpp:67` | 四处 `GetSystemDirectoryW` | 与 B1 同一决策：32 位进程在 x64 上跑时统一 native 视图 | P1 / L2 |
| C6 | `framework/include/imfw/emit_text.hpp:40-44`、`framework/src/utf8.cpp:16`、`ime/rospinyin.def:10-26`、`ime/rospinyin_res.rc:45-70` | 宽度中性、无修饰名导出、版本资源吻合 | 不改；x64 回归验证 | P1 / L2 |
| C7 | `imm32_abi.h:56-62` | GCC pragma 在 MSVC 下被忽略 | 仅 MSVC 路线时加 `__GNUC__` 守卫 | P2 / L1 |
| **C8** | `framework/include/imfw/scheme.hpp:53-69` | `ui_server_class()` 是 IMM32 专属契约（15 字符限制） | TIP 侧忽略或拆成公共 Scheme + IMM 扩展；优先「忽略」，避免动公共接口 | P1 / L2（T1） |
| **C9** | `framework/platform/win32/ui/ime_ui.cpp:53,80-109,355-438`、`framework/platform/win32/imm32/session_store.cpp:30,47,68` | UI 与会话都以 `rpimm::InputContext`(HIMC) 为 map key | 改为不透明句柄（如 `uintptr_t`），TSF 侧用 `ITfContext*` 转换；IMM 侧回归 | **P0 / L2（T1）** |
| **C10** | `framework/include/imfw/host.hpp:89+`、`framework/platform/win32/imm32/win32_host.cpp` | `Host` 已是纯抽象（含整句/全半角/字形开关），IMM 用 `ImmGetOpenStatus` 实现 | TSF 侧新增 `TsfHost`：`is_open/set_open` 走 `ITfCompartment`，`show/hide` 复用现有窗口；引擎零改动 | **P0 / L2（T1）** |

### 2.4 测试环境与文档（D 组）

| # | 文件:行 | 现状 | 改动 | 优先级 / 分级 |
|---|---|---|---|---|
| D1 | `m0/vm/libernt/start-libernt.sh`、`README.md` | 仅启停/抓帧 | 增加 `evidence/phase0..3/` 与 `evidence/tsf-t0..2/` 目录、只读探测入口 | **P0 / L2** |
| D2 | `m0/vm/common.sh:8,11,30`、`run-test-guest.sh:28-45` | 全 i686 + ReactOS ISO | 增加 libernt amd64 profile；i386 源码构建单列 | P1 / L2 |
| D3 | `m0/vm/guestctl.py:51-55`、`m0/vm/qmp.py:1-29` | guestctl 未入仓库且仅 6080/6081/6082；qmp.py 已入库、需 `--inject` 显式授权，QMP 端口 6611 | 决定 6084 用哪条通道：guestctl 加 profile，或 start-libernt.sh 增加 QMP 端口后复用 qmp.py；**先解 PRE-4** | P1 / L2 |
| D4 | `tools/check_release_version.py:188-202,247-253` | `GUEST_ISO_RE` 只认 `reactos*` 三段 | 改 profile 驱动上限，避免新 guest 被静默忽略 | P1 / L2 |
| D5 | `docs/plan/COMPATIBILITY-TEST-PLAN.md:15,57,74-83` | 无 libernt 轴；字节判据仍 `995,029` | 增加 libernt IMM + TSF 两行；按当前产物重核判据 | P1 / L2 |
| D6 | `docs/handover/HANDOVER.md:179,376,1377-1414` | 白名单与注入纪律段落 | 补 libernt 证据条目；注入口径按 PRE-4 结论统一 | P2 / L1 |
| D7 | `libernt/IME-CLAIM-VERIFICATION.md:104-111` | §4.4 第 6 步「不做键鼠注入」（6084 专属） | 已加注：该限制只针对未授权的 6084；三台 guest 按 12-08 等效口径用 `guestctl.py` 模拟键鼠 | 已同步 |
| D8 | `docs/README.md:139` | 只索引 `PORTABILITY-ASSESSMENT.md` | 加入本文（同步时该行被 stash，需按 PRE-5 恢复） | P2 / L1 |
| **D9** | `docs/plan/CROSSCUTTING-SCHEDULE.md:61`、`docs/plan/ROADMAP.md`、`docs/handover/HANDOVER.md` | G6 = 明确非目标 | 改「LiberNT 专项已触发，ReactOS 仍不启用」，写明 TIP 与 IMM 互斥 | P1 / L2 |
| **D10** | `m0/vm/QMP-EQUIVALENCE-PROTOCOL.md` 头部 / §5 | 12-06「仅 6080」与 A/B 未完成的旧口径 | 已按 12-07/12-08 标注为历史，A/B 不再是门禁；LiberNT 若注入仍需 PRE-4 单独授权 | 已同步 |

### 2.5 TSF/TIP 新增文件与代码点（T 组，仅 LiberNT）

| # | 文件（新建/改） | 内容 | 门禁 | 优先级 / 分级 |
|---|---|---|---|---|
| T1 | `tip/`（新建目录）：`tsf_server.cpp`、`tsf_text_service.cpp`、`tsf_key_sink.cpp`、`tsf_edit_session.cpp`、`tsf_compartment.cpp`、`tsf_register.cpp`、`rospinyin-tip.def`、`tip_res.rc`、`guids.hpp` | COM 外壳（`DllGetClassObject`/`DllCanUnloadNow`/class factory）、`ITfTextInputProcessor(Ex)`、`ITfThreadMgrEventSink`、`ITfKeyEventSink`、`ITfEditSession` + `ITfContextComposition`/`ITfInsertAtSelection`、`ITfCompositionSink` | T0/T1 出口 | **P0 / L2** |
| T2 | `tip/CMakeLists.txt`、`ime/CMakeLists.txt:60-95`、`CMakePresets.json`、`ci.yml` | `rospinyin-tip.dll` 目标（PE32+）、独立 `.def`、GUID 常量；CI 增加 `ole32`/`msctf` 导入表断言，与 i686 断言分档 | CI 全绿 | **P0 / L2** |
| T3 | `framework/platform/win32/tsf/`（新建）：`tsf_host.cpp`、`tsf_session_store.cpp`、`tsf_key_map.cpp` | `TsfHost` 实现 C10；会话 key 用 `ITfContext*`；VK/修饰键翻译到 `imfw::KeyEvent`（Shift 临时英文、Ctrl+Shift+G、`[快]/[全]`、整句开关） | T1 输入序列对齐 | **P0 / L2** |
| T4 | `framework/platform/win32/ui/`（改 C9 不透明句柄）+ 复用现有组合/候选/工具条窗 | TIP 候选 UI：T1 可先用 `GetCaretPos`，随后验 `ITfContextView::GetTextExt`；DWM 合成下定位实测 | T1 实测 | P1 / L2 |
| T5 | `tools/syntax_stub/msctf.h`（或内置 `tip/ctffunc.h`） | MinGW CI 固定版本先做「接口可用性探针」；缺口再自带头（Weasel 先例），登记许可证 | T0 前置 | P1 / L2 |
| T6 | `tests/tsf_host_test.cpp`（已建，2026-12-15）+ `tools/install-rospinyin/install_mutex.hpp`（互斥决策表纯逻辑化） | 双 `Host` 统一测试落地：互斥决策表双向四态主机钉死（ctest 34/34）+ check_m1 T6-B1..B3；TIP 会话隔离/卸载无残留由 T2 实机证据覆盖（COM 对象无法在 Linux 主机实例化） | T1/T2 | **完成（2026-12-15）** |
| T7 | `docs/plan/CROSSCUTTING-SCHEDULE.md:61`、`docs/README.md`、`docs/plan/COMPATIBILITY-TEST-PLAN.md` | G6 状态（已改为「专项已触发并推进」）、TIP 文档索引（`libernt/ROUTE.md` 已入 `docs/README.md`）、LiberNT 平台限制三注（`E_NOTIMPL`/Locale 约束/arm64·riscv 实验性）已写入 COMPATIBILITY-TEST-PLAN §2.3 | T2 | **完成（2026-12-15）** |
| T8 | `m0/vm/libernt/evidence/tsf-t0..2/` | T0 空 TIP / T1 前端 / T2 双包证据目录，独立于 IMM 证据 | 各阶段出口 | P1 / L2 |

---

## 3. 分阶段计划（双泳道）

```
                 PRE-1..PRE-6（owner 决策 + 工具链）
                            │
A 泳道 IMM32 ── A0 探针 ── A1 64 位构建 ── A2 安装器 ── A3 双机验收/放行
                            │（共享 x64 工具链/CI 与引擎）
B 泳道 TIP   ─────────────── T0 空 TIP 探针 ── T1 前端接入 ── T2 双包交付
```

### 3.1 A 泳道 — IMM32（沿用上一版阶段 0–3，仅更新坐标）

- **A0 低成本探针**：起 VM、HMP 抓帧、只读查 ProductName/Preload（PRE-4 后才敲键）；现有 32 位 CLI `/step1..4` 注册，记录 HKL 落点与重启自洽。出口 `evidence/phase0/result.md` 回答四问（ABI 可加载 / Preload 实际表现 / csrss 时序 / ProductName 串值）。
- **A1 64 位构建**：A1→A2→A3/A4→A5/A7→A8，C1/C3；出口 PE32+ `rospinyin.ime`、16 导出仍在、资源字段未变、裸 `LoadLibrary`/`FreeLibrary` 无害。
- **A2 安装器改造**：B1/B2/B3/B4/B5/C5；GUI 白名单（B6）与 payload（B9）保持不动；出口 CLI 闭环、重启自洽、卸载无残留。
- **A3 双机验收与放行**：D1–D5、B6/B7/B8/B9、D6–D8；amd64 + i386 各跑 M2 序列与 ≥50 次切换压测；证据齐备后才改白名单并发版。

### 3.2 B 泳道 — LiberNT TSF/TIP（新增）

**T-prep（随 A1 并行）**：确认 CI MINGW64 的 `msctf.h` 覆盖核心接口（T5）；确定 CLSID / LanguageProfile GUID；起 LiberNT amd64 VM 并确认 `input.dll` 能列出已注册文本服务（对应上游 #430）。

**T0 — 空 TIP 探针（不接引擎、不中文）**

| 步骤 | 操作 | 出口 |
|---|---|---|
| T0.1 | 构建最小 `rospinyin-tip.dll`：COM 注册 + `ITfTextInputProcessor::Activate/Deactivate` + `ITfKeyEventSink` 收到按键 | DLL 被 TSF 激活 |
| T0.2 | 用 `InstallLayoutOrTip(L"0804:{CLSID}{GUID}", 0)` 启用，输入语言对话框能列出并选中 | 对话框可见可勾选 |
| T0.3 | 记事本 EDIT 上屏一个固定字符（如 `A`），验证 `ITfInsertAtSelection` 链路 | 真实上屏 |
| T0.4 | 卸载：`UnregisterProfile` + `ILOT_UNINSTALL`，复查 `CTF\TIP` 与 `CTF\SortOrder\AssemblyItem` 无残留 | 无残留 |

> **更正（2026-12-14，K8 不改写上表）**：T0.2 原出口「对话框可见可勾选」是 12-08 的历史判据；owner 已正式改写为「用户把 0804 设为活动语言后 TIP 自动激活并实际激活上屏」。LiberNT 面板只读 `Preload`、不枚举 TIP，属平台缺口，不再作为门禁。详见 [ROUTE.md](ROUTE.md) §6-2 / §11。

**门禁**：四项全过才接引擎。注意 LiberNT `RemoveLanguageProfile=E_NOTIMPL`、`SubstituteKeyboardLayout=E_NOTIMPL` 可能只影响 API 卸载/布局替换；若 T0.4 失败，先用 `UnregisterProfile` 的直接删表路径，并记录为平台限制。

**T1 — 前端接入（对齐 M2 输入体验）**

- 接 `imfw-engine` + 拼音 Scheme + `.dat`；实现 C8/C9/C10 与 T3/T4；`Host` 双实现统一测试（T6）。
- 验收序列（在 LiberNT amd64 记事本）：`nihao`→空格→「你好」、`zhongguo` 翻页选字、退格改字、Esc 取消、中英切换、Ctrl+Shift+G `[快]/[全]`、整句开关、软键盘/工具条可见性。
- 候选定位先在 DWM 桌面实测 `ITfContextView::GetTextExt`；退化到 `GetCaretPos` 需记录为已知限制并测可用性。
- **门禁**：与 `M2-ACCEPTANCE.md` 对齐的操作序列通过；引擎/数据零平台分支（由 `check_m1.py`、`check_core.py` 守护）。

**T2 — 双包交付**

- B12 安装器 `/tsf` 分支；**互斥策略**：装 TIP 时不写 IMM Preload 默认值、激活 TIP 时 deactivate IMM keyboard category；卸载任一方不影响另一方。
- T2 CI 目标、T7 文档（G6 状态改为「LiberNT 专项已触发」）、T8 证据归档；B9 payload 仅在 GUI 要带 TIP 时重打包。
- **门禁**：IMM 与 TIP 双包互不干扰；同一 `0x0804` 下无选择歧义；G6 文档与门控一致；发布说明分别标注「ReactOS 用 .ime / LiberNT 可用 TIP」。

**T3（待定）**：i386 TIP。LiberNT amd64 为首要目标，i386 TIP 是否投入由 PRE-3/PRE-6 决定；不默认承诺。

### 3.3 交汇约束

> ⚠️ **2026-12-14 更正**：本节「T0 失败停 B 泳道、A 泳道继续」的前提已被实测推翻（T0 实质通过，且 A 泳道在 Cicero 常开下对 LiberNT 不成立）。按 [ROUTE.md](ROUTE.md) §2，LiberNT 只有 T 泳道；A 泳道移出本计划。

- A1 的 x64 工具链/CI 是 B 泳道的前置；两条泳道共用引擎与数据，**任何引擎改动必须在两前端各跑一遍测试**。
- IMM 的 A3 白名单放行与 TIP 的 T2 放行**分别取证**，不允许一次打包放行。
- 若 T0 证明 LiberNT TSF 链路不通（COM 注册/激活/上屏任一失败），B 泳道停在 T0，A 泳道继续按 IMM32 推进——这是保留双轨的意义。

---

## 4. dev-loop 分级与冻结资产

- **L2（S0–S7）**：A1–A9、B1–B10/B12、C1/C5/C8–C10、D1–D5/D9/D10、T1–T8。共同特征：公共层、构建/CI 契约、跨模块、新前端、冻结资产。
- **L1（登记 `../docs/DEFECTS.md` 或直接改）**：A10、B11、C2/C3/C4/C7、D6–D8、E1–E9 的文字校正；留最小验证证据。
- **冻结资产成套变更**：`payload_base64.hpp` ↔ `payload_blob.hpp` ↔ `installer_logic_test.cpp:323-356` ↔ `tools/make_release.py` ↔ CI release job；TIP 若入 GUI payload，要走同一套。
- **在途轮次**：PRE-1 已于 2026-12-08 关闭（第13轮归档、阶段重置 S0、确认门清空）；当前无在途轮次，新 L2 轮次待 owner 拍板后开启。

---

## 5. 风险与待决事项

| 风险 | 现状 | 缓解 |
|---|---|---|
| x64 工具链与 msctf.h 覆盖 | 本机无交叉编译器；CI 只有 MINGW32 | 先 T5 接口探针；缺头则自带 `ctffunc.h` 并登记许可证 |
| TSF 是新前端而非开关 | T3–T5（按键/组合/上屏）与现有 1,396 行 IMM 宿主同量级 | 按 T0→T1→T2 分门禁；T0 失败即停 B 泳道 |
| LiberNT TSF 平台缺口 | `RemoveLanguageProfile` / `SubstituteKeyboardLayout` 为 `E_NOTIMPL` | 卸载走 `UnregisterProfile` 直删表；布局替换记为限制 |
| 同语言双实体冲突 | IMM 布局与 TIP 同为 `0x0804`，IMM 激活会 deactivate TIP category | 安装期互斥 + 不写默认；T2 实测双包互不干扰 |
| DWM 候选定位 | `ITfContextView::GetTextExt` 在 LiberNT 未由我们验证 | 先实测，退化 `GetCaretPos` 需记录并测可用性 |
| 6084 注入授权 | 三台等效口径已按 12-08 关闭；6084 未授权 | PRE-4 定通道与范围；未定前只读抓帧 |
| 本地改动 stash | `stash@{0}` 7 文件，与远端 9 提交有冲突风险 | PRE-5 逐文件挑拣，不整包 pop |
| 版本门禁语义失效 | `GUEST_ISO_RE` 只认 `reactos*` | D4 改 profile 驱动；在此之前不把门禁通过解释为新平台受控 |

**owner 待决（按优先级）**：

1. PRE-4：6084 LiberNT 是否可注入、用 guestctl 还是 qmp.py？（三台的等效口径已于 12-08 关闭，本项只剩 6084 授权与通道）
2. PRE-5：`stash@{0}` 的 7 个文档改动如何恢复（逐文件挑拣 / 以远端为准）？
3. PRE-6：TIP 范围——最小可输入 TIP 起步，还是直接对齐 M2 全功能？双包互斥策略是否认可？
4. PRE-2/PRE-3：x64 产物走 CI 还是本机工具链？i386 TIP 是否纳入（默认不纳入）？
5. A3/G6：IMM 白名单与 TIP 放行分两次取证是否认可？G6 改为「LiberNT 专项」是否授权？

> PRE-1 已于 2026-12-08 关闭：owner 确认 R23 在另一台电脑验收通过并选定整轮归档，dev-loop 第13轮产物已归档、确认门重置。

---

## 6. 本轮已做与下一步

**本轮已做**：按 `7fc0594` 重评进度（HEAD/版本/门禁/R23 证据/注入工具/上游 issue），复核全部行号；把计划由单轨改为 IMM32 + LiberNT TSF/TIP 双轨，新增 T 组（T1–T8）、C8–C10、B12、D9/D10 与 T0–T2 门禁；未改源码、构建、安装器或冻结资产。2026-12-08 追加：owner 确认 R23 在另一台电脑验收通过，R23 功能收口；dev-loop 第13轮整轮归档（PRE-1 关闭），并清理 HANDOVER/PLAN/ROADMAP/CROSSCUTTING/DEFECTS 与验收步骤文档中未更新的状态标记；stash 仍未恢复。同日再追加：owner 确认模拟键鼠与手打等效，A/B 门禁取消；QMP 协议头部/§5、guestctl 指南、兼容测试计划 §2.2、rubus 计划、发布说明、验收步骤与本文 §5 已按新口径同步，6084 授权仍待 PRE-4。
**下一步**：owner 按 §5 剩余五项拍板后即可开新轮次（PRE-1 已关闭，无需再等）；A 泳道从 A0 探针起，B 泳道随 A1 的 x64 工具链做 T-prep/T0。

**2026-12-09 T0 修复轮补充**：首轮 T0 失败分析定位的三项代码/可绕行问题已逐项修复并在 6084 回读取证：`DllRegisterServer` 现在写 `HKCR\CLSID\{A45DA680…}\InprocServer32`（DLL 绝对路径 + `ThreadingModel=Apartment`）、写 HKCU 侧 `Enable=1`，并在 `InstallLayoutOrTip` 缺失（`ERROR_PROC_NOT_FOUND`）时只写 per-user `SortOrder\AssemblyItem` 条目；卸载对称清理。证据见 `m0/vm/libernt/evidence/tsf-t0/repair-result.md`。但 LiberNT 的 `intl.cpl` 仍不枚举 TIP、记事本 `Shift+A` 仍上屏 `A`，故 T0.2/T0.3 未通过，**T0 门禁仍未全过，不进入 T1**；下一步需要 LiberNT 上游补齐 `InstallLayoutOrTip` / TSF TIP 枚举，或由 owner 另行裁决是否接受平台专项替代路径。

**2026-12-09 Win11 交叉复验补充**：同一修复版 x64 TIP 在 VirtualBox Win11（`26200.9974`）上完成 T0.1–T0.4：`regsvr32 /s` 返回 `0`；设置页与输入法浮层均枚举出 `RosPinyin TIP T0`；owner 人工确认小写 `a` 上屏；卸载后目标 CLSID/GUID 无残留（`regsvr32 /u` 退出码 `5` 与两个空父键的一次性清理已如实记录）。这说明注册/卸载代码在标准 Windows TSF 栈上可用，LiberNT 6084 的 T0.2/T0.3 失败更偏平台限制；**不改变 LiberNT T0 门禁未全过、不得进 T1 的结论**。证据见 `m0/vm/win11/evidence/tsf-tip-win11/result.md`。

**2026-12-09 按 Win11 方案重试 LiberNT**：在 6084 复刻 Win11 全流程（重新注册 → Preload `0804` + 语言栏显示 → 重启 → 输入法浮层/快捷键激活 → 卸载回读），`regsvr32 /s` 返回 `0`、HKLM TSF Profile/Category 完整，但 `intl.cpl` 与任务栏仍不枚举 TIP，记事本 `Shift+A` 仍上屏 `A`；卸载后目标键无残留、Preload 已恢复 `00000409`。Win11 方案不能绕过 LiberNT 平台阻断，T0.2/T0.3 仍未通过，**不得进 T1**。证据见 `m0/vm/libernt/evidence/tsf-t0/win11-retry/result.md`。

**2026-12-09 源码级根因分析**：owner 手测仍失败后拉取 LiberNT 上游源码（`8e478a2`，guest 同构建），定位四层阻断：① guest 的 `intl.cpl`/`input.cpl` 全文无 TSF 引用，只枚举 `Keyboard Layout\Preload`，「在面板里找 TIP」判据本身失效；② `InstallLayoutOrTip` 在 `msctf.spec`/`input.dll`/`input.cpl` 全缺失，`HKCU\Control Panel\International\User Profile` 键实测不存在；③ `ITfInputProcessorProfileMgr::ActivateProfile` 为 `E_NOTIMPL`，唯一入口 `ActivateLanguageProfile` 硬约束 `langid == m_currentLanguage`（= `GetUserDefaultLCID()`，guest 实测 `0409`），而 TIP 注册在 `0804`；④ TIP 不进 `AtsList` → `m_foregroundKeyEventSink` 为空 → `DispatchKey` 未消费 → 按键落 IMM32 上屏 `A`。我们的注册代码路径与 LiberNT `msctf.dll` 枚举实现一致、无缺陷。**T0.2/T0.3 失败是平台实现缺口**；T0 门禁仍全未过，**不得进 T1**。四个可行方向（自写激活调用方 / 上游补 API / 转 A 泳道 IMM32 x64 / 换较新 LiberNT 构建）待 owner 裁决。证据见 `m0/vm/libernt/evidence/tsf-t0/source-analysis.md`。

**2026-12-09 方向④：换用较新构建重测（owner 裁决）**：GitHub release `044/045/046` 只有源码包、无 amd64 预装盘，最后一个带预装盘的仍是 `043`；改从 CI run `48298563858`（master `4b393a4`，2026-12-09）取 `LiberNT-img-clang-amd64-4b393a48998`（526 MB，SHA256 `16fc7180…`），经 gh-proxy 匿名代理 artifact API 分 16 段下载并校验，替换 6084 基底盘（旧盘备份为 `*-8e478a2.qcow2`）。新构建源码里 `ActivateProfile` 已实现、新增 `layout_or_tip.c`，但实际产物中 `input.cpl` 不存在、`ctfmon.exe` 默认未运行（手动启动后仍无效）、HKCU `Enable` 未落盘、`langid == m_currentLanguage(0409)` 约束仍在。T0.1 注册通过；T0.2 面板不枚举（只有 `intl.cpl` 三页，无文本服务页）；T0.3 记事本 `Shift+A` 仍上屏 `A`，`Ctrl+Shift` 后亦无效；T0.4 未执行。**换较新构建仍不能绕过平台阻断，T0.2/T0.3 未通过、不得进 T1**。证据见 `m0/vm/libernt/evidence/tsf-t0/ci-build-retry/result.md`。剩余方向（自写激活调用方 / 上游反馈 / 转 A 泳道 IMM32 x64 / 维持现状）仍待 owner 裁决。

**2026-12-10 IID 前提 bug（T0 失败的真正根因，已修复）**：方向② 复现 Mozc 的 `activate_default_textservice` 路径时定位到——`tip/guids.hpp` 把 `IID_IClassFactory` 误写成 `{0x00000101,…}`，标准值是 `{0x00000001,…}`（mingw `unknwn.h` 第 316 行）。系统与 `cicCreateInprocInstance` 一律用标准值请求 class factory，`DllGetClassObject` 因此永远返回 `E_NOINTERFACE`，TIP 的 COM 对象从未被创建，`TIP::Activate` 从未回调，key sink 从未 Advise——**此前所有"平台不支持/激活链断裂"的归因都建立在这个前提之上，因此全部需要重新审视**。修复后 6084 实测：`DGCO(CLSID,{00000001})=S_OK`、`DGCO(CLSID,{00000101})=E_NOINTERFACE`、`CreateInstance(IID_ITfTextInputProcessor)=S_OK`；Mozc 路径下 `ActivateEx(0)` 后 TIP 入 AtsList 且 `TestKeyDown('A') eaten=1`。同一探针在 Win11 上对旧 DLL 得到同样的 `E_NOINTERFACE`，故 2026-12-09 的 Win11 T0.3「字母 a 上屏」**不能归因于本 TIP**（详见 `m0/vm/win11/evidence/tsf-tip-win11/result.md` 顶部更正段）。本轮同时修掉 T0.4 的三处卸载缺陷（CLSID 父键未删、SortOrder 枚举恒读索引 0、回退仅在 127 时触发），6084 卸载后目标项残留为 0。T0.2/T0.3 仍未通过：`regsvr32` 后 `intl.cpl` 与任务栏不枚举 TIP，记事本注入 `Shift+A` 仍上屏大写 `A`（COM 已通，缺的是平台侧为应用线程触发激活），**T0 门禁仍未全过，不得进 T1**。证据：`m0/vm/libernt/evidence/tsf-t0/iid-fix/`。

**2026-12-11 commit 链崩溃定位与 Win11 x64 T0.3 通过（6084 未复验）**：IID 修复后 COM 前提已解除，但 Win11 上按键被吃而不落盘。用逐调用写日志的探针 DLL 取到决定性一处：`OnKeyDown vk=0x41 → RequestEditSession(TF_ES_SYNC|READWRITE) → DoEditSession → QI ITfInsertAtSelection hr=0` 之后无任何行，同 pid 应用日志是 `EventID 1000`、`Faulting module textinputframework.dll`、`0xc0000005`——不是卡死，是崩溃。两处根因：① `InsertTextAtSelection` 的 `dwFlags` 传了自造常量 `TF_IAF_APPEND`；该字段的域是 `TF_IAS_*`，`0x1` 实为 `TF_IAS_NOQUERY`（不要 range）却又传了非空 `&range`，违反文档契约；② `FixedCharEditSession::QueryInterface` 只认 `IUnknown`，宿主按 `IID_ITfEditSession` 询问会拿到 `E_NOINTERFACE`。修复：flags 改 `0`、QI 认 `IID_ITfEditSession`（`AA80E803-2021-11D2-93E0-0060B067B86E`）、删除自造常量并加 `T0-R10/R10b/R11` 三条门禁（148 → 151）。Win11 x64 复验：把竞争 profile（系统自带 Microsoft Pinyin，本机无搜狗）`Enable` 置 0 后，`ActivateLanguageProfile` = `S_OK`，新记事本 0 字符按 `a` → 上屏小写 `a`、状态栏「1 个字符」，`Notepad.exe 4320` 加载修复版 DLL，无新崩溃 → **T0.3 在 Win11 x64 平台通过**。6084（LiberNT 0.4.x i686）本轮**未复验**，其 T0.2/T0.3 结论不变；「与第三方 IME 共存时如何切到本 TIP」owner 裁决单开一轮。证据：`m0/vm/win11/evidence/tsf-tip-win11/ac6-win11/`、`m0/vm/libernt/evidence/tsf-t0/iid-fix/`。
**2026-12-11 架构事实（本轮最重要的认知）**：LiberNT 上**没有 TSF 客户端**。`dll/win32/msftedit/msftedit_main.c` 只有 94 行、是 `riched20` 的转发壳；`riched20` 是纯 IMM32（`ImmGetContext` + `WM_IME_*`，`editor.c` 里 `ITfThreadMgr`/`ITextStoreACP` 零命中）；整个平台唯一的 TSF 入口是 `base/ctf/msctfime/` 这座 IMM32↔TSF 桥。因此：
- 「在记事本里验证 TIP」实际验的是 `msctfime` 桥能不能把 `WM_IME_*` 翻译成 TSF 调用，而不是 TIP 本身；
- `ImmLoadLayout` 在 Cicero 模式下读的是 `HKLM\Software\Microsoft\Windows NT\CurrentVersion\IMM` 的 `IME File`，**不是** `Keyboard Layouts\<HKL>`；`Imm32LoadCtfIme` 硬编码 `0x04090409`（`& 0xF0000000 = 0`，不等于 `IME_MASK`），所以必定走 Cicero 分支。12-09 把实验写进了 `Keyboard Layouts\00000409` 并据此宣布「配置路线已证伪」，该结论**作废**（按 K8 保留原记录，此处追加更正）；
- `CtfImmIsCiceroEnabled()` 直接返回会话级 `gpsi->dwSRVIFlags & SRVINFO_CTFIME_ENABLED`；`Imm32IsCUASEnabledInRegistry()` 读 `HKLM\Software\Microsoft\CTF\SystemShared\CUAS`。两者任一为 0，平台在到达桥之前就置 `CI_TSFDISABLED`。

**2026-12-11 T0 诊断宿主 `tools/tip-harness/`**：为了让上述链路从「黑盒」变成可断开定位的八步，新增一个独立宿主（真实 `EDIT` 控件 + `SendInput` + 双视角观测）。四条观测线各占日志一种 TAG：`IMM32`（`WM_IME_*` 序列、`ImmGetContext`、`GCS_*`、`ImmLoadLayout`、`CUAS`/Cicero）、`TSF`（`TF_CreateThreadMgr` hr、profile 枚举含 RosPinyin CLSID）、`MODULE`（`msctfime.ime`/`msctf.dll`/`rospinyin-tip.dll` 是否在本进程）、`KEY`/`TEXT`（按键到达与控件文本长度）。宿主只读注册表、只经 `SendInput` 打键、不实现任何 `ITextStoreACP`（K13 由 `check_m1.py` 的 H1–H8 守）；开关 `ROSPINYIN_BUILD_TIP_HARNESS` 默认 `OFF`，只有两个 win64 preset 打开；源码入库、`exe` 与日志不入库。

用法（本机 → 6084 全自动，`start-libernt.sh start` 之后）：

```bash
tools/tip-harness/run-on-guest.sh --dump-env --id env-01      # AC1/AC2 环境面
tools/tip-harness/run-on-guest.sh --keys a --id ac6-a         # AC6 上屏
python3 tools/verify_t0_iid.py                                # 读回证据后一条命令断言
```

证据落在 `m0/vm/libernt/evidence/tsf-t0/harness/<id>/`（宿主日志 + JSON），`verify_t0_iid.py` 的 AC1/AC2/AC6 各有一条「宿主分支」读它；没跑过宿主时这三条记**未验**，不算通过。

**2026-12-11 S8 实机验收：6084 上 TIP 真正激活并上屏（AC1–AC8 全过）**：宿主第一次跑到 `--keys`（此前只跑过 `--dump-env`），一轮里暴露出 6 处「纸面正确、一跑就断」的工具缺陷：`run-on-guest.sh` 的 wget 少了 `-O`（文件落进当前目录，`C:\RPTH.BAT` 不存在）、6084 工具盘没有 `ftpput` 且 system32 `ftp.exe` 不认 `-s:`（改用 stdin + `ftp -n < 脚本`）、`ftp_receive.py` 的 PASV 回 `127.0.0.1`（SLIRP hostfwd 让控制连接看起来是本机，guest 连自己）、注入串里的大写字母偶发丢 Shift 把 `RPTH.BAT` 打成 `RPTH.BaT` 触发 404（注入串全改小写）、`[ … ] && …` 在 `set -e` 下会中断脚本、以及**宿主从不切线程 HKL**。最后一项是核心缺口：LiberNT 的 `activate_default_textservice` 按**线程 HKL 的语言**去 `find_user_input_method`，宿主一直跑在 0409，TIP 注册在 0804，所以无论按多少键都到不了第 8 步。新增 `--layout 0804`（`LoadKeyboardLayout` + `ActivateKeyboardLayout`，并在建窗后**再切一次**——建窗会把线程布局打回 0409，实测 `0x08040804 → 0x04090409`）后，同一份 DLL 在同一台 6084 上 `profile active=1`、`MODULE|rospinyin-tip.dll|loaded=1`、`a` 与 `Shift+a` 各触发一次 `WM_IME_STARTCOMPOSITION → COMPOSITION(RESULTSTR) → ENDCOMPOSITION`，而 `x`/`b` 走纯 `WM_CHAR` 透传——归属明确。实测：`--keys a` 0→1 `a`；`--keys "a,Shift+a,x,b"` 0→4 `aaxb`；记事本 `a`→`a`、`Shift+a`→`a`、对照 `Shift+b`→`B`、`x`/`b` 正常，文档 `aaBxb`。**结论改写**：6084 的 T0 失败不是「平台不支持第三方 TIP」，而是调用方缺少 0804 布局这一步；12-09/12-10 的「平台缺口」表述对本链路不再成立（IID 错值仍是真根因之一）。AC7 口径差异：6084 记事本状态栏只有 `Line/column` 没有字符数，故用 column 当计数（起点 0，非 S0 原文的 86）；AC5 口径差异：`TIP|Activate`/`AdviseKeyEventSink` 只能由产品 DLL 自己写，release 版不含日志，改用 `profile active=1` + `MODULE loaded=1` + `vk=0xE5/WM_IME_COMPOSITION` 同源替代，与 `verify_t0_iid.py::_harness_chain` 的既有判定一致。门禁：`check_m1` 164 → **167**（新增 H14 布局切换顺序、H15 注入串小写/`-O`/`ftp -n <`、H16 masquerade 地址），与 main 上 M6 的断言合并后为 **169**；`verify_t0_iid` **50/50 全部成立**（含 8 条 AC；实机跑的时候是 48/48，提交前为 AC6 补了单键/四键两条断言）。证据：`m0/vm/libernt/evidence/tsf-t0/harness/s8-*/` 与 `s8-shots/`，交接文档 `.devloop/S8-实机验收.md`。

> ⚠️ 本节有两处表述已被 2026-12-14 源码复核更正：①「Cicero 走 `activate_default_textservice`」——guest `8e478a2` 中**无此函数**（那是 master `4b393a4` 才加的）；②「`m_currentLanguage` 跟的是线程键盘布局」——初值是 `GetUserDefaultLCID()`，guest 的 `ChangeCurrentLanguage` 还是 `E_NOTIMPL`。正文按 K8 保留原文，更正见本节末「2026-12-14 源码复核」。

**2026-12-12 平台结论更新：T0 实质通过，TSF/TIP 在 LiberNT 可行（§3.2「T0 未全过、不得进 T1」作废，按 K8 保留原文）**

- **T0 四项的现状**：T0.1 注册 ✔（`HKLM\SOFTWARE\Microsoft\CTF\TIP\{A45DA680…}` 的 `Category` + `LanguageProfile` 冷重启后仍在）；T0.3 上屏 ✔（真实应用与宿主都实测）；T0.4 卸载 ✔（12-09 已过）。**T0.2 按原判据仍不通过**：`control input.dll` 的 Settings 页只认扁平 `Preload`、不枚举 TIP（上游 PR #2085 未合入）；但**等价路径已实测成立**——把 0804 设为用户默认布局后，我们的 TIP 作为该语言的默认 profile 自动激活，真实应用无需宿主即可上屏。据此 T0.2 的判据应从「面板列出 TIP」改为「用户能把 0804 设为活动语言」。
- **三条旧结论作废**：① 12-09 源码分析称「`ActivateLanguageProfile` 硬约束 `langid == m_currentLanguage(=GetUserDefaultLCID=0409)`」——`m_currentLanguage` 跟的是**线程键盘布局**，线程 HKL=0804 时 `find_user_input_method(0804)` 正常入列（`harness/s8-keys-a-0804c`）；② 「`ITfInputProcessorProfileMgr::ActivateProfile=E_NOTIMPL` 阻断激活」——Cicero 走 `activate_default_textservice`，根本不经过 ProfileMgr；③ 「`ctfmon.exe` 未运行导致无输入法」——桥 `msctfime.ime` 在应用进程内，legacy 应用的 TSF 由它承载，不需要 ctfmon。真正的第一根因仍是 12-10 的 `IID_IClassFactory` 错值（`tip/guids.hpp:35`，已由 `53fbd33` 修正入库）。
- **真实应用证据（12-12）**：`HKCU\Keyboard Layout\Preload` 改为 `1=00000804 / 2=00000409` 并冷重启 → 新进程 `IMM32|GetKeyboardLayout|hkl=0x08040804`；**不传 `--layout`** 的 `--keys a` 得到 `profile langid=0x0804 … active=1`、`rospinyin-tip.dll loaded=1`、`result_strs|1`、`text=a`；记事本 `Shift+A`→`a`、`x`→`x`、`Shift+B`→`B`、`b`→`b`（`axBb`，`Shift+B` 大写是 Shift 确实到达的对照）。证据 `m0/vm/libernt/evidence/tsf-t0/harness/s8-preload-0804-default/result.md`。
- **AC7 更正**：12-11 记的「记事本通过」是 QMP 丢 Shift 造成的假阳性（0409 下重测为 `AABB`）。AC7 成立的前置条件必须写明「0804 是活动布局」；`Ctrl+Shift` 切换在注入下不可靠，平台是否实现该热键仍未验。
- **对双泳道的含义（重要）**：LiberNT 在 Cicero 常开（`CUAS=1`、`Imm32LoadCtfIme` 硬编码 `0x04090409`）时，`ImmLoadLayout` 只认全局 `CurrentVersion\IMM\IME File`（= `msctfime.ime`），**按布局装 `.ime` 的路子在 LiberNT 上不成立**。所以 LiberNT 上 TIP 不是「可选前端」而是**唯一路线**；A 泳道 IMM32 x64 只对 ReactOS 成立，除非关掉 `CUAS`（等于关掉 TSF 栈）。12-08 计划把两者当平行双轨的表述需按此收敛。
- **余下缺口（两条，都不影响「能不能用」）**：① UI 枚举——用户无法在系统对话框里看到 TIP，只看到「中文(简体) - 美国键盘」这个语言；② **M0 红线冲突**——不变量 1 禁止安装器写 `Preload`/设默认输入法，而「用户把 0804 设为默认」正是当前唯一可用入口，需 owner 裁决：由用户手动加语言 / 安装器只加语言不设默认 / 首启向导显式提示。
- **T1 的前置**：TIP 前端接入（引擎 + Scheme + `.dat` + 候选/翻页/光标定位）与现有 IMM 宿主（1,396 行）同量级；`GetTextExt` 在 LiberNT 的表现仍需实测，退化到 `GetCaretPos` 要记为已知限制。

**2026-12-14 源码复核（对 12-12 结论逐条验证，含两处更正 + 一条未闭合）**：按镜像对应 commit `8e478a2` 逐文件取原文复核（本地 `~/.workbuddy/tmp/libernt-src` 是 master `4b393a4`，目录与实现都不同，只作对照）。**成立**：① Cicero 开启时 `ImmLoadLayout` 只认全局 `Software\Microsoft\Windows NT\CurrentVersion\IMM\IME File`，按布局装 `.ime` 拿不到自己的 DLL（`imm32/imm.c:83-93`），`Imm32LoadCtfIme` 硬编码 `0x04090409` 且该值不是 IME HKL（`IME_MASK=0xE0000000`）；② `ITfInputProcessorProfileMgr::ActivateProfile` 在 guest 是 `E_NOTIMPL`（`msctf/inputprocessor.cpp:756`，12-09 原文正确）；③ 桥 `msctfime.ime` 由 `LoadLibraryW` 加载在应用进程内，`ctfmon` 不在也能用；④ `input.dll` 的 Settings 页只读 `HKCU\Keyboard Layout\Preload`、`currently keyboard only`，不枚举 TIP。**更正两条**：① 12-12 写「Cicero 走 `activate_default_textservice`」——guest 的 `base/ctf/msctf` 全目录零命中该符号与 `find_user_input_method`，属误引 master；guest 的 `ActivateEx`（`threadmgr.cpp:781-814`）只调 `activate_textservices`（遍历 `AtsList`）。② 「`m_currentLanguage` 跟线程键盘布局」不成立——初值 `GetUserDefaultLCID()`（`inputprocessor.cpp:295`），guest 的 `ChangeCurrentLanguage` 是 `FIXME + E_NOTIMPL`。**新增两条机制**：（a）Cicero 下按布局的 DLL 除传统 `Ime*` 外还被追加要求 `CtfImeInquireExW/SelectEx/EscapeEx/GetGuidAtom/IsGuidMapEnable` 五个导出，缺一即 `FreeLibrary`（`imm32/ime.c:232-249`），且 `Imm32InquireIme` 此时只调 `CtfImeInquireExW`——我们的 `ime/rospinyin.def` 16 个传统导出里没有这 5 个，这解释了当年装 `.ime` 为何连加载都不过；（b）存在可关 Cicero 的 `IMM\DontLoadCTFIME=1`（`ntuser/metric.c:32-38`，boot 时读一次），关掉后按布局取值恢复——即「按布局装 `.ime`」不是被平台禁止，而是被 Cicero 优先级压住，优先级本身有开关。**未闭合（不得据此写产品文档）**：`AtsList` 的唯一写入口是 `add_active_textservice`，全 guest 源码只有 `ActivateLanguageProfile`（`inputprocessor.cpp:557`）调用它，而没有任何代码调用 `ActivateLanguageProfile`；但实测日志 `profile active=1` 确凿（`fActive` 来自 `get_active_textservice`，`inputprocessor.cpp:1176`），未注册对照为 `active=0`。⇒ 现象成立、写入路径静态不可定位，S9 需在宿主里于 `TF_CreateThreadMgr` / `ImmGetContext` 前后各打一次 active 来定位。**净结论不变但加限定**：TSF/TIP 在 LiberNT 可用（实测），在「不动全局 `IMM\IME File`」前提下是唯一路线；备选两条为「替换 Cicero 桥（改全局键，导出 8+5 个 `CtfIme*`）」与「`DontLoadCTFIME=1` 关 Cicero 走传统 `.ime`」，均未实施。详见 `m0/vm/libernt/evidence/tsf-t0/source-confirm-20261214.md`。
