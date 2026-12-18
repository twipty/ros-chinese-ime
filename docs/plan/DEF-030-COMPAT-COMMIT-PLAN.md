# DEF-030 兼容优先修复方案：标准提交通道 + 查询式锚点

> 状态：**已实施并通过 6082 实机验收（2026-12-18）**；宿主/交叉构建门禁通过，
> Firefox 页面搜索框/地址栏/顶部搜索栏组合窗与候选窗贴光标（trace `caret=3`）、
> `你好` 均一次上屏；记事本提交一次；证据见
> [`m0/vm/evidence/def030-6082/README.md`](../../m0/vm/evidence/def030-6082/README.md)。
> cmd/conime 在本轮未能激活控制台 IME，未计入通过。依据与逐框架物证见
> [`docs/reviews/WIN32-GUI-IME-COMPATIBILITY-SURVEY.md`](../reviews/WIN32-GUI-IME-COMPATIBILITY-SURVEY.md)。

## 1. 目标与范围

**目标**：在 ReactOS 0.4.16 / IMM32 平台（`.ime` 产品线）上，让主流 GUI 框架**都能上屏**，
并让组合窗/候选窗**贴住光标**；以「覆盖最多应用」为第一优先级，不为孤例做特判。

**只动 Win32 平台层与共用 UTF-16 纯函数**，不碰引擎/核心策略/UI 渲染，不改 ReactOS 平台组件，
不涉及 LiberNT 的 TSF/TIP 线（DEF-030 对其零波及，见调研 §4）。

**明确忽略的孤儿应用**（不作为验收门槛）：
- 既不处理 `WM_IME_COMPOSITION` 也不把未知消息交给 `DefWindowProc` 的自绘窗口；
- 只认 `WM_IME_CHAR` 且自行吞掉组合串消息的旧专用控件；
- 仅 TSF-only / 16 位 / 不提供任何光标信息的宿主（定位只能退回鼠标）。

## 2. 现状与依据（一句话版）

我们当前：①提交通道只在 `ImeToAsciiEx` 返回逐码元 `WM_IME_CHAR` TRANSMESSAGE
（`framework/src/emit_text.cpp:39`）；②锚点只用 `GetFocus()+GetCaretPos()`（`ui/ime_ui.cpp:281-298`）。

调研（上一轮，上游源码物证）已证明：
- **只有**走 `DefWindowProc` 把 `WM_IME_CHAR` 转 `WM_CHAR` 的应用能上屏（原生 EDIT/写字板/cmd、MFC、
  WinForms、Dear ImGui、wxWidgets）；Firefox / Chromium / GTK3 / SDL / Java AWT / Tcl/Tk / Qt 主路径
  **只认 `WM_IME_COMPOSITION + GCS_RESULTSTR`**；
- **只有 Firefox** 因自绘无 Win32 caret 且实现了 `IMR_QUERYCHARPOSITION`，才会定位落到 client 原点。

ReactOS imm32 能力核验（0.4.16 与 master 逐字一致）：
- `ImmPostMessages()` 把 `ImeToAsciiEx` 写回的各项 `{message, wParam, lParam}` **原样**
  `PostMessageW` 给窗口（`win32ss/user/imm32/keymsg.c:952-1010`）；
- `ImmGetCompositionStringW(GCS_RESULTSTR)` 读输入上下文 `pIC->hCompStr` 里的
  `COMPOSITIONSTRING.ResultStr`（`compstr.c:538`，`dwResultStrLen` 以 **WCHAR** 计）；
- 输入上下文创建时 `hCompStr` 只分配 `sizeof(COMPOSITIONSTRING)`（100 字节，
  `imm.c:761`），但 `ImmReSizeIMCC`（= `LocalReAlloc`，`utils.c:633`）、`ImmLockIMC` /
  `ImmLockIMCC` 均在 imm32 导出表（`imm32.spec`，0.4.16 同）；
- 我们是 `IME_PROP_UNICODE` 的 Unicode IME → 客户端 IMC 恒为 WIDE（`imm.c:810`
  `pClientImc->dwFlags |= CLIENTIMC_WIDE`）→ 组合串按 UTF-16 存，ReactOS 自动为
  `ImmGetCompositionStringA` 的 ANSI 客户端转码（`compstr.c:310`）；
- `DefWindowProcA/W` 显式处理 `WM_IME_COMPOSITION (GCS_RESULTSTR)`：取 `ImmGetCompositionString`
  逐字符 `SendMessage(WM_IME_CHAR)`，再由 `DefWindowProcW` 的 `WM_IME_CHAR` 分支
  `PostMessageW(WM_CHAR)`（`defwnd.c:935/1151`，0.4.16 同为 35835 字节同实现）；
- comctl32 `edit.c` 自己也处理 `WM_IME_COMPOSITION/WM_IME_CHAR`（`:4457/4507/4986/5245`）。

## 3. 方案总览：两条独立的腿

| 腿 | 做什么 | 解决的根因 |
| --- | --- | --- |
| **A. 标准提交** | `ImeToAsciiEx` 不再逐字符发 `WM_IME_CHAR`；把 UTF-16 提交串写入 IMC 组合串缓冲区，只返回 1 条 `WM_IME_COMPOSITION`（`lParam=GCS_RESULTSTR`） | 根因②（不上屏） |
| **B. 查询式锚点** | 取锚点时先发 `WM_IME_REQUEST / IMR_QUERYCHARPOSITION` 问应用要字符屏幕矩形，未应答再退回 `GetCaretPos()` → 光标位置 | 根因①（组合窗/候选窗不在光标处） |

两条腿互不依赖，可分别验收；本方案一次实施。

## 4. 腿 A：提交走 IMM32 标准协议

### 4.1 数据流（`ImeToAsciiEx` 内，`handle_key()` 产生 `result.commit` 后）

```
utf16 = imfw::to_utf16_units(text)            // 既有纯函数，复用
ok    = write_result_string(hIMC, utf16)      // 新增平台助手，写 IMC
if ok:
    slots[0] = { WM_IME_COMPOSITION, 0, GCS_RESULTSTR }   // 返回 1
else:
    fallback = 旧路径：逐个 UTF-16 单元 WM_IME_CHAR         // 返回 N（与今天一致）
```

`write_result_string(hIMC, units)` 步骤：
1. `LPINPUTCONTEXT pIC = ImmLockIMC(hIMC)`；失败 → 返回 false（走旧路径）。
2. `need = sizeof(COMPOSITIONSTRING) + units.size()*2`（对齐到 4；校验溢出，上限
   `kMaxResultUnits`）。
3. 若 `ImmGetIMCCSize(pIC->hCompStr) < need`：`pIC->hCompStr = ImmReSizeIMCC(pIC->hCompStr, need)`，
   失败或空 → 解锁 IMC，返回 false（旧路径兜底）。
4. `LPCOMPOSITIONSTRING pCS = ImmLockIMCC(pIC->hCompStr)`；置
   - `pCS->dwSize = 当前 IMCC 大小`（用 `ImmGetIMCCSize`）
   - `pCS->dwResultStrLen = units.size()`（WCHAR 计数，`CS_SizeW` 乘 2）
   - `pCS->dwResultStrOffset = sizeof(COMPOSITIONSTRING)`
   - 把 `units` 的 `units.size()*2` 字节拷到 `(BYTE*)pCS + dwResultStrOffset`
   - 其余 `dwCompStrLen` 等保持 0（我们不做应用侧内联预编辑，组合串由自己的窗口绘制）
5. 依次 `ImmUnlockIMCC` / `ImmUnlockIMC`，返回 true。

要点：
- 写入发生在 `ImeToAsciiEx` 返回前；imm32 随后才 `PostMessage`，应用处理
  `WM_IME_COMPOSITION` 时调 `ImmGetCompositionStringW(hIMC, GCS_RESULTSTR, ...)` 必然读到。
- 客户端 IMC 恒为 WIDE（§2），故只写 UTF-16，无需分 ANSI/Unicode。
- 只返回 1 条消息，容量 `uMsgCount>=1` 即够；旧的 `kMaxEmitMessages=32` 限制不再限制提交长度
  （改为 `kMaxResultUnits` 上限保护，超过则走旧路径）。
- 只发最终提交，**不发** `WM_IME_STARTCOMPOSITION` / `WM_IME_COMPOSITION(GCS_COMPSTR)`；
  Firefox 的 `HandleComposition` 在 `mIsComposing==false` 时会自行 `HandleStartComposition`
  再提交（上游 `IMMHandler.cpp:1316+`），其余框架均直接消费 `GCS_RESULTSTR`，不会出现
  「应用侧再画一遍预编辑」的双重显示。

### 4.2 为什么不是其它提法

| 候选 | 结论 |
| --- | --- |
| 保留 `WM_IME_CHAR` + 同时发 `WM_IME_COMPOSITION` | **不行**：`DefWindowProcW` 会把组合串再转一次 `WM_IME_CHAR`，Qt/GTK/ImGui/DefWindowProc 系双上屏 |
| 所有应用直接 `SendMessage(WM_CHAR)` | 不采纳：不是 IME 契约，Firefox/Chromium 的 IME 处理器对 `WM_CHAR` 语义不同；且会与 `DefWindowProc` 的 `WM_IME_CHAR→WM_CHAR` 重复 |
| 直接改 ReactOS imm32 补组合串桥 | 不采纳：改平台组件、周期长，且本方案在现有 imm32 上已可落地 |

### 4.3 对每类应用的效果（实施后预期）

| 应用类 | 处理方式 | 结果 |
| --- | --- | --- |
| Firefox 52 | `IMMHandler::HandleComposition(IS_COMMITTING_LPARAM)` 读 `GCS_RESULTSTR` | 上屏（原失败） |
| Chromium / Chrome / Edge | `InputMethodWinImm32::OnImeComposition` → `GetResult` | 上屏（原失败） |
| GTK 3 / Tcl/Tk / SDL / Java AWT | 各自 `WM_IME_COMPOSITION(GCS_RESULTSTR)` 分支 | 上屏（原失败） |
| Qt 5 | `composition()` 的 `GCS_RESULTSTR` 分支 | 上屏（原「部分可用」） |
| 原生 EDIT / 记事本 / 写字板 / cmd / MFC / WinForms / wxWidgets | 交给 `DefWindowProcW` → 其 `WM_IME_COMPOSITION` 分支转 `WM_IME_CHAR` → `WM_CHAR`（WinForms 另有 `WmImeChar`） | 上屏（与今天一致，**不重复**） |
| Dear ImGui | 自己的 `WM_IME_COMPOSITION` 分支调 `DefWindowProcW` 后读 `WM_IME_CHAR` | 上屏（不重复） |
| 孤儿应用（§1） | 两者都不理 | 不接受，登记为已知限制 |

### 4.4 代码落点（实施时）

- `framework/include/imfw/emit_text.hpp`：新增 `kImeCompositionMessage=0x010F`、`kGcsResultStr=0x0800`、
  `kMaxResultUnits`；新增纯函数 `emit_composition_commit(TransMsgSlot* slots, uint32_t capacity)`
  （写 1 条槽位）；**保留** `emit_text()`（WM_IME_CHAR 逐单元）仅作 IMC 写失败时的回退。
- `framework/src/emit_text.cpp`：实现上述；`to_utf16_units` 不变。
- `framework/platform/win32/imm32/key_translate.h/.cpp`：
  `emit_commit(InputContext hIMC, TransMsgList*, const std::u32string&)`：
  先 `to_utf16_units` + `write_result_string(hIMC, units)` → `emit_composition_commit`；
  失败则退回 `emit_text()`。`write_result_string` 申报/实现放同目录新文件（如 `result_string.cpp`）。
- `framework/platform/win32/imm32/imm32_ddk.h`（新增，仅平台层内部）：镜像
  `COMPOSITIONSTRING` 字段布局、`INPUTCONTEXT` 到 `hCompStr` 的字段（用标准类型让编译器算偏移，
  `_WIN32` 下 `static_assert(offsetof(INPUTCONTEXT,hCompStr)==0x118)` 对齐 ReactOS DDK
  `sdk/include/ddk/immdev.h` 的 C_ASSERT）；声明 `ImmLockIMC/ImmUnlockIMC/ImmLockIMCC/ImmUnlockIMCC/
  ImmReSizeIMCC/ImmGetIMCCSize` 原型（MinGW 无 `<ddk/immdev.h>`）。
- `framework/platform/win32/imm32/imm_entry.cpp`：`ImeToAsciiEx` 的两处提交调用
  （软键盘符号、`result.commit`）改传 `hIMC`；注释更新。
- `tests/emit_text_test.cpp`：保留 `to_utf16_units`/回退 `emit_text` 旧断言，新增
  `emit_composition_commit` 的形状/空文本/容量断言。
- `tools/check_m1.py`：把 「M2 commits text through WM_IME_CHAR TRANSMESSAGEs」 改为标准通道断言
  （`WM_IME_COMPOSITION` + `GCS_RESULTSTR` + `ImmLockIMCC`/`ImmReSizeIMCC`/`ImmUnlockIMCC` 成对），
  并保留回退路径断言。

## 5. 腿 B：查询式锚点

### 5.1 取锚点顺序（`framework/platform/win32/ui/ime_ui.cpp::caret_anchor`）

```
1. focus = GetFocus()；为空则 GetGUIThreadInfo(0) 的 hwndFocus（emit_soft_key 已有先例）
2. 若 focus 非空：
     IMECHARPOSITION icp{};
     icp.dwSize   = sizeof(IMECHARPOSITION);
     icp.dwCharPos = 0;         // 我们从未发 GCS_COMPSTR；Firefox 要求 dwCharPos <= 0
     DWORD_PTR ret = 0;
     if (SendMessageTimeoutW(focus, WM_IME_REQUEST, IMR_QUERYCHARPOSITION(0x0006),
                             (LPARAM)&icp, SMTO_ABORTIFHUNG | SMTO_BLOCK, 50, &ret)
         && ret != 0)
        -> 用 icp.pt（屏幕坐标），anchor_from_caret = 3
3. 否则 GetCaretPos()+ClientToScreen(focus)（现状） -> anchor_from_caret = 1
4. 否则 GetCursorPos()（现状兜底） -> anchor_from_caret = 0
```

- 只在 `ctx->anchored == false`（每次组合开始）解析一次，现有「组合中不随候选/翻页漂移」语义不变。
- `IMECHARPOSITION` 结构（ReactOS `sdk/include/psdk/imm.h:129-135`）：`DWORD dwSize; DWORD dwCharPos;
  POINT pt; UINT cLineHeight; RECT rcDocument;`。MinGW `<imm.h>` 若无该结构/常量，在
  `ui/ime_ui.cpp` 旁的平台头里自定义（`IMR_QUERYCHARPOSITION = 0x0006`），不改核心头。
- Firefox 的契约核对（上游 `IMMHandler.cpp:1657 HandleQueryCharPosition`）：
  `dwSize >= sizeof(IMECHARPOSITION)`（必须设 `dwSize`）、`GetFocus()==hwnd`（同线程 UI 处理
  满足）、`dwCharPos <= len`（未组合时 `len=0`，故设 0）；返回 TRUE 并填 `pt`（字符矩形左上角，
  屏幕坐标）、`cLineHeight`、`rcDocument`；未命中返回 FALSE。
- 超时 50ms + `SMTO_ABORTIFHUNG`：应用卡死时不拖住按键；未应答/返回 0 立即落回 `GetCaretPos`。
- 兼容性变化：Firefox 定位由「client 原点」变「真实插入点」；Chromium/Qt/Tk 本来 `GetCaretPos`
  有值、不受影响；GTK/SDL 等不应答的应用与今天一致（退回 caret/光标），**无回归**。
- `anchor_from_caret` 新增取值 `3`（查询命中）；`ime_ui.h:115` 注释同步。trace 字段 `caret=` 数值放宽。

### 5.2 代码落点

- `framework/platform/win32/ui/ime_ui.cpp`：`caret_anchor()` 增加第 2 步；`emit_soft_key` 的焦点解析
  可复用同一助手 `focused_window()`。
- `framework/platform/win32/imm32/ime_ui.h`：更新 `UiGeometry.anchor_from_caret` 注释。
- `tools/check_m1.py`：新增 DEF-030 断言：存在 `IMR_QUERYCHARPOSITION`、`sizeof(IMECHARPOSITION)`、
  `SendMessageTimeoutW`、`GetCaretPos` 顺序在查询之后。

## 6. 风险与兜底

| 风险 | 缓解 |
| --- | --- |
| IMC 写组合串失败（锁/扩容失败） | `write_result_string` 全路径失败即返回旧 `WM_IME_CHAR` 路径，最坏等于今天 |
| 长度越界/溢出 | `need` 计算做溢出检查并设 `kMaxResultUnits` 上限，超限走旧路径 |
| 双上屏 | 提交只走一条通道；`ImeToAsciiEx` 不再逐字发 `WM_IME_CHAR`；`check_m1` 断言主路径无 `kImeCharMessage` |
| 少数应用同时自处理 `WM_IME_COMPOSITION` 且又吃 `WM_IME_CHAR` | 仅孤儿边缘场景（按 §1 忽略），若真机出现再议 |
| 应用不处理 `WM_IME_REQUEST`/超时 | 50ms 超时后走 `GetCaretPos`，与现状一致 |
| x64 编译（win64-cross 也编 ime） | 结构镜像用标准字段类型计算偏移，仅在 `_WIN32` 加 `0x118` static_assert；不定死常量 |
| 软键盘点击路径 | 本次不动 `emit_soft_key` 的 `SendMessageW(WM_CHAR)`（6082 已验）；`ImeToAsciiEx` 内软键符号提交随腿 A 一起走标准通道 |

## 7. 实施顺序与门禁

1. 腿 A + 腿 B 代码（上列文件）、更新 `tests/emit_text_test.cpp`、`tools/check_m1.py` 断言。
2. 宿主：`ctest`（含 emit_text）→ `python3 tools/check_m1.py` → `python3 tools/check_core.py` →
   `python3 tools/check_docs.py .` → 两产品交叉构建（pipa/rubus，i686；x64 编过即可）→
   `objdump -p` 确认仍无 Win7+ 家族符号。
3. 同步 `docs/DEFECTS.md` DEF-030（根因/修复措施/验证/状态），更新记忆日志。
4. 6082 实机验收（owner）：重装 HTTP 8000 新包，按 §4.3 逐类抽测：
   - 必测：记事本、cmd、Firefox 地址栏/搜索栏/页内、软键盘「其他」下拉既有回归；
   - 抽测：Qt / Tcl-Tk / GTK / WinForms 任一可得应用；每个确认「不双字」；
   - 位置：Firefox 组合窗与候选窗在光标下（`UiLastGeometry.anchor_from_caret==3`）。
5. 通过后按发布流程出下一版（版本号待定，默认 0.2.3 或并入下批）。

## 8. 待 owner 确认

1. 采用本方案（腿 A 标准提交 + 腿 B 查询式锚点）作为 DEF-030 修复口径？
2. 是否接受「孤儿应用不保」的边界（§1）？
3. 验收应用清单里，除必测四项外还想加哪些（Qt/GTK/Tk/WinForms/…)？
