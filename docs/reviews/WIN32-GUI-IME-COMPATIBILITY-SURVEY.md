# Win32 GUI 框架的 IME 提交与定位机制调研

> 起因：DEF-030（6082 上 Firefox 52.9 ESR 有组合窗/候选窗但不在光标处、选字不上屏）。
> 目的：判定这是 Firefox 个例，还是我们 IMM32 IME 的提交/定位策略与主流 Win32 GUI 框架普遍不兼容。
> 方法：抓各框架**上游源码**定性（不靠印象、不靠二手资料），逐框架回答两个问题：
> ①提交——应用是靠 `WM_IME_CHAR` 上屏，还是只认 `WM_IME_COMPOSITION/GCS_RESULTSTR`？
> ②定位——应用是否给我们一个可用的系统 caret（`GetCaretPos`），还是要求我们发 `WM_IME_REQUEST/IMR_QUERYCHARPOSITION` 来问它要字符坐标？
> 本文件是只读调研结论，不含修复实施。修复方案裁决见 `docs/DEFECTS.md` DEF-030。

## 1. 我们的 IME 现状（对照组）

| 维度 | 我们的实现 | 位置 |
| --- | --- | --- |
| 提交 | `ImeToAsciiEx` 通过 `emit_commit()` 返回若干 `WM_IME_CHAR` TRANSMESSAGE；**不发** `WM_IME_COMPOSITION/GCS_RESULTSTR`（ReactOS imm32 无 `ImmSetCompositionString`） | `framework/include/imfw/emit_text.hpp` |
| 定位 | `caret_anchor()` 只用 `GetFocus()` + `GetCaretPos()` + `ClientToScreen()`；**不发** `IMR_QUERYCHARPOSITION` 请求 | `framework/platform/win32/ui/ime_ui.cpp` |

因此：只有「既靠 `WM_IME_CHAR` 上屏、又建了真 Win32 caret」的应用才完全正常。这两个条件任一不满足就出问题。

## 2. 逐框架结论

判读口径：`上屏`列中「是」=我们的 `WM_IME_CHAR` 能被它转成文本；「否」=它主动忽略/吞掉 `WM_IME_CHAR`，只认 `GCS_RESULTSTR`。`定位`列中「有 caret」=我们的 `GetCaretPos` 能拿到坐标；「查询」=它要我们发 `IMR_QUERYCHARPOSITION`。

| 框架 / 应用类 | 提交：靠 `WM_IME_CHAR` 上屏？ | 定位：给我们的 caret？ | 我们的两条件下场 |
| --- | --- | --- | --- |
| 原生 Win32 EDIT / RichEdit（记事本、cmd 输入行） | **是**：`DefWindowProc` 把 `WM_IME_CHAR` 转 `WM_CHAR` | 有 caret（控件自建） | 正常（6082 基线已验） |
| MFC `CEdit` / Win32 自绘但转 `DefWindowProc` | 是：同原生控件，走默认窗口过程 | 有 caret（控件自建，或应用 `CreateCaret`） | 正常 |
| Firefox 52.9 ESR（Gecko `IMMHandler`） | **否**：`OnIMEChar` 直接 `mConsumed=true` 吞掉，提交只在 `GCS_RESULTSTR` | 无 Win32 caret；实现 `IMR_QUERYCHARPOSITION`，要我们问 | **两条都不满足**，DEF-030 现象 |
| Chromium / Chrome / Edge（`InputMethodWinImm32`） | **否**：注释明写「不让 IMM 发 `WM_IME_CHAR`」，提交只走 `GetResult()`→`InsertText()` | 自建 1×1 系统 caret（`CreateCaret`）供 IME 定位 | 上屏失效，定位有值 |
| GTK 3（GIMP / Pidgin 等，`gdkevents-win32.c`） | **否**：注释明写 `WM_IME_CHAR` 在非 Unicode 下出错，改用 `WM_IME_COMPOSITION/GCS_RESULTSTR` | 未实现 `IMR_QUERYCHARPOSITION`（抓到的 win32 事件层无此处理） | 上屏失效，定位待实测 |
| Qt 5（`QWindowsInputContext`） | **部分**：主提交走 `GCS_RESULTSTR`；但 `QWindowsKeyMapper` 也把 `WM_IME_CHAR` 转成 `QKeyEvent` 送焦点控件 | `SetCaretPos()` + `ImmSetCompositionWindow/ImmSetCandidateWindow`，有 caret | 上屏可能侥幸可用（待 Qt 应用实测），定位有值 |
| WinForms（.NET `Control.Ime.cs`） | **是**：`WmImeChar` → `ProcessKeyEventArgs`，否则 `DefWndProc` | 有 caret（TextBox 宿主建） | 正常（待实测确认） |
| SDL 2/3（`SDL_windowskeyboard.c`） | **否**：只认 `GCS_RESULTSTR`/`GCS_COMPSTR`，自己维护 composition 再发 `SDL_TEXTINPUT` | 应用自行 `SDL_SetTextInputRect` 定位，非标准 caret | 上屏失效（SDL 应用内部合成） |
| Java AWT/Swing（`awt_InputTextInfor.cpp`） | **否**：`GCS_INDEX[9]` 含 `GCS_RESULTSTR` 等，从 `ImmGetCompositionString` 取文本 | 有专门的 `awt_InputTextInfor` 处理 IME 文本与位置 | 上屏失效（待实测确认） |
| Dear ImGui（`imgui_impl_win32.cpp`） | **是**：`WM_IME_COMPOSITION` 交给 `DefWindowProcW` 生成正确的 `WM_IME_CHAR`，再从 `WM_IME_CHAR` 取字符 | 应用自行处理，非标准 caret | 上屏正常（靠默认窗口过程） |
| wxWidgets（`src/msw/evtloop.cpp`） | `WM_IME_CHAR` 列在「需处理消息」集合，交默认处理链 | 未发现 `IMR_QUERYCHARPOSITION`/`ImmSetCompositionWindow`（检索无命中） | 上屏大概率可用，定位待实测 |
| Tcl/Tk（`tcltk/tk` `win/tkWinX.c`） | **否**：`HandleIMEComposition` 只认 `GCS_RESULTSTR`，用 `ImmGetCompositionStringW` 取文本；未处理 `GCS_RESULTSTR` 时回退 `DefWindowProcW` | 自建系统 caret（`Tk_SetCaretPos` 里 `CreateCaret`+`SetCaretPos`），有值 | 上屏失效，定位有值 |
| 命令行窗口（ReactOS conhost / cmd 输入行，原生 Win32） | **是**：`DefWindowProcW` 的 `WM_IME_CHAR` case 显式 `PostMessageW(WM_CHAR, wParam, lParam)` | 有 caret（控制台/EDIT 控件自建） | 正常（两条件都满足） |

## 3. 关键源码物证（verbatim）

### 3.1 Chromium 105 `ui/base/ime/win/input_method_win_imm32.cc:217`
```cpp
// We have to prevent WTL from calling ::DefWindowProc() because we do not
// want for the IMM (Input Method Manager) to send WM_IME_CHAR messages.
*handled = TRUE;
...
if (imm32_manager_.GetResult(window_handle, lparam, &composition.text)) {
  GetTextInputClient()->InsertText(composition.text, ...);
}
```
提交只走 `GCS_RESULTSTR`（`GetResult`），`WM_IME_CHAR` 被显式挡掉。

### 3.2 Chromium 105 `ui/base/ime/win/imm32_manager.cc:118-135`
```cpp
// ...they do not move their candidate window ... and use the position
// of the current system caret instead, i.e. it uses ::GetCaretPos()...
// Therefore, we create a temporary system caret for Chinese IMEs...
if (PRIMARYLANGID(input_language_id_) == LANG_CHINESE || ... LANG_JAPANESE) {
  if (!system_caret_) {
    if (::CreateCaret(window_handle, NULL, 1, 1)) system_caret_ = true;
  }
}
```
Chromium 专门造 1×1 假 caret 迁就 IME 的 `GetCaretPos`——这解释了为什么 Chromium 系定位大概率没问题，只有 Firefox（不造 caret、而是实现 `IMR_QUERYCHARPOSITION`）栽在定位上。

### 3.3 GTK 3.24 `gdk/win32/gdkevents-win32.c:2555-2590`
```c
case WM_IME_COMPOSITION:
  /* On Win2k WM_IME_CHAR doesn't work correctly for non-Unicode
   * applications. Thus, handle WM_IME_COMPOSITION with GCS_RESULTSTR instead,
   * fetch the Unicode chars from the IME with ImmGetCompositionStringW().
   * ... WM_IME_CHAR just gives question marks ... */
  if (!(msg->lParam & GCS_RESULTSTR)) break;
  ...
  ccount = ImmGetCompositionStringW(himc, GCS_RESULTSTR, wbuf, sizeof(wbuf));
```
明确不用 `WM_IME_CHAR`，只认 `GCS_RESULTSTR`。

### 3.4 Qt 5.15 `src/plugins/platforms/windows/qwindowsinputcontext.cpp:572`
```cpp
if (lParam & GCS_RESULTSTR) {
  event->setCommitString(getCompositionString(himc, GCS_RESULTSTR));
}
```
主提交路径是 `GCS_RESULTSTR`；但同仓库 `qwindowskeymapper.cpp:986` 也把 `WM_IME_CHAR` 当字符键送焦点控件，故 Qt 上屏是「部分兼容」，需实测。
另外 Qt 在 `qwindowsinputcontext.cpp:361/388` 主动 `SetCaretPos` + `ImmSetCompositionWindow/ImmSetCandidateWindow`，所以定位有值。
Qt 的 `handleIME_Request`（:642）只处理 `IMR_RECONVERTSTRING`/`IMR_CONFIRMRECONVERTSTRING`，**不处理 `IMR_QUERYCHARPOSITION`**。

### 3.5 WinForms `src/.../Control.Ime.cs:552`
```csharp
private void WmImeChar(ref Message m) {
  if (ProcessKeyEventArgs(ref m)) return;
  DefWndProc(ref m);
}
```
`WM_IME_CHAR` 被当按键/默认窗口过程处理，上屏正常。

### 3.6 Dear ImGui `backends/imgui_impl_win32.cpp:801`
```cpp
case WM_IME_COMPOSITION:
  LRESULT result = ::DefWindowProcW(hwnd, msg, wParam, lParam);
  return (lParam & GCS_RESULTSTR) ? 1 : result;
case WM_IME_CHAR:
  ... io.AddInputCharacterUTF16(wch);
```
靠 `DefWindowProcW` 生成正确的 `WM_IME_CHAR` 再从它取字符——属于「默认窗口过程」路线。

### 3.7 Firefox 52.9 ESR `widget/windows/IMMHandler.cpp`（DEF-030 已抓）
`OnIMEChar` 对 `WM_IME_CHAR` 置 `mConsumed=true` 且不插入文本；提交守卫 `IS_COMMITTING_LPARAM(lParam) = (lParam & GCS_RESULTSTR)`；`HandleQueryCharPosition` 支持 `IMR_QUERYCHARPOSITION(0x0006)` 并填 `IMECHARPOSITION.pt`。

### 3.8 Tcl/Tk `win/tkWinX.c:1623` `HandleIMEComposition`
```c
if ((lParam & GCS_RESULTSTR) == 0) {
    /* Composition is not finished yet. */
    return 0;
}
n = ImmGetCompositionStringW(hIMC, GCS_RESULTSTR, NULL, 0);
...
n = ImmGetCompositionStringW(hIMC, GCS_RESULTSTR, buff, (unsigned) n) / 2;
```
注释明写：DefWindowProcW 在非英文 Windows 2000 上把非 Latin-1 字符转成 `?`，故自己从 `GCS_RESULTSTR` 取 Unicode。无 `WM_IME_CHAR` 提交路径。定位侧 `Tk_SetCaretPos`（:1862）自己 `CreateCaret`+`SetCaretPos`，我们的 `GetCaretPos` 有值。

### 3.9 ReactOS `win32ss/user/user32/windows/defwnd.c:927` `DefWindowProcW`
```c
case WM_IME_CHAR:
{
    PostMessageW(hWnd, WM_CHAR, wParam, lParam);
    Result = 0;
    break;
}
```
（ANSI 分支 :929 还按 `HIBYTE/LOBYTE` 拆成两条 `WM_CHAR`。）
这是命令行窗口、原生 EDIT 控件上屏正常的直接原因：我们发的 `WM_IME_CHAR` 被默认窗口过程转成 `WM_CHAR`。

## 4. 对 LiberNT TSF/TIP 方案的波及判定（关键）

**结论：DEF-030 完全不波及 LiberNT 的 TIP 线。** 理由是两条栈的提交与定位机制根本不同，TIP 不经过 `WM_IME_CHAR`：

| 维度 | ReactOS IMM32 `.ime`（DEF-030 所在） | LiberNT TSF/TIP |
| --- | --- | --- |
| 提交 | `ImeToAsciiEx` 返回 `WM_IME_CHAR` TRANSMESSAGE | `tip/tsf_edit_session.cpp:52` `ITfInsertAtSelection::InsertTextAtSelection`——TSF 原生插入，无 `WM_IME_CHAR`/`GCS_RESULTSTR` |
| 定位 | `caret_anchor()` 用 `GetFocus()+GetCaretPos()`，不发 `IMR_QUERYCHARPOSITION` | `tip/tsf_key_sink.cpp:97` `ITfContextView::GetTextExt` 拿插入点矩形；拿不到才回退 caret |
| 源码检索 | `emit_commit` / `WM_IME_CHAR` 遍布 IMM32 层 | `tip/` 与 `framework/platform/win32/tsf/` 内 `WM_IME_CHAR`/`GCS_RESULTSTR`/`ImeToAsciiEx` **零命中** |

TIP 的提交路径（`tip/tsf_key_sink.cpp:203-210`）：`result.commit` → `FixedCharEditSession` → `InsertTextAtSelection`。定位路径（`AnchorEditSession`）：`ITfContextView::GetTextExt` 拿真实插入点，拿不到才回退到 Win32 caret（注释 `when GetTextExt is unavailable the Host falls back to the caret`）。
- 不上屏问题（DEF-030 根因②）在 TIP 不存在：TSF 由 `InsertTextAtSelection` 直接把文本插进文档，Firefox/Chromium 等 TSF 宿主天然接受，不依赖应用处理 `WM_IME_CHAR`。
- 定位问题（DEF-030 根因①）在 TIP 已有更好的解（TSF 原生 `GetTextExt`），且回退才用 caret——即使回退，TSF 应用通常也提供 document manager，不同于 Firefox 的 IMM32 自绘输入区。
- 平台边界：`libernt/DUAL-STACK-FEASIBILITY.md` 明确两栈不是一回事；当前口径见 `libernt/ROUTE.md`（LiberNT 走 TSF/TIP 单线，ReactOS 仍不启用 TSF）。**DEF-030 是 ReactOS IMM32 线的问题，对 LiberNT TIP 线零波及，不需要改 TIP 代码。**

## 5. 汇总判定

1. **上屏问题不是 Firefox 个例，是通病。** 除原生 Win32 控件 / MFC / WinForms / Dear ImGui / Tcl-Tk 之外的「走默认窗口过程、把 `WM_IME_CHAR` 转 `WM_CHAR`」路径外，Firefox / Chromium 系 / GTK / SDL / Java AWT/Swing 都只在 `WM_IME_COMPOSITION/GCS_RESULTSTR` 提交，我们的纯 `WM_IME_CHAR` 提交在这些框架里一律不上屏。Qt 5 因为 keymapper 也会转 `WM_IME_CHAR`，是灰色地带，需实测。**Tcl/Tk 属于不上屏那类**（只认 `GCS_RESULTSTR`）。**命令行窗口属于正常那类**（ReactOS `DefWindowProcW` 把 `WM_IME_CHAR` 转 `WM_CHAR`）。
2. **定位问题才是 Firefox 特性。** Chromium/Qt/Tk 自建系统 caret 或 `ImmSetCompositionWindow`，我们的 `GetCaretPos` 有值；只有 Firefox 不建 caret、而是要求 IME 主动发 `IMR_QUERYCHARPOSITION`，而我们没发，所以组合窗/候选窗落到 client 原点。GTK/wxWidgets 的定位机制未在上述源码中确认，列为待实测。
3. **对修复方案的影响**：DEF-030 早先登记的「仅 MozillaWindowClass 定向兼容」范围不足——按本调研，同样缺上屏的还有 Chromium 系、GTK、SDL、AWT、Tcl/Tk。若目标是「所有应用都能上屏」，应改为通用提交补发 `WM_CHAR`；若只修 owner 6082 实测到的 Firefox，则定向方案仍可接受，但需把「其余框架同样不上屏」作为已知限制登记。裁决归 owner。
4. **对 LiberNT TSF/TIP 零波及**（见 §4）：TIP 走 `InsertTextAtSelection` + `ITfContextView::GetTextExt`，不经 `WM_IME_CHAR`/`IMR_QUERYCHARPOSITION`；DEF-030 是 ReactOS IMM32 线的问题，不需要改 TIP 代码。

## 6. 本轮抓取的源码清单（可复核）

临时目录 `~/.workbuddy/tmp/ime-ref/`（非仓库资产，仅供复核）：

| 文件 | 来源 |
| --- | --- |
| `qt-qwindowsinputcontext.cpp` / `qt-qwindowscontext.cpp` / `qt-qwindowskeymapper.cpp` / `qt-qwindowswindow.cpp` | `qt/qtbase` 5.15 |
| `gtk3-gdkevents-win32.c` / `gtk3-gdkwindow-win32.c` / `gtk3-immulticontext.c` | `GNOME/gtk` gtk-3-24 |
| `chromium-imm32-input-method.cc` / `chromium-imm32-manager.cc` | `chromium/chromium` 105.0.5195.127 |
| `wf-Control.Ime.cs` | `dotnet/winforms` main |
| `sdl-wkeyboard.c` / `sdl-windowsevents.c` | `libsdl-org/SDL` main |
| `imgui-win32.cpp` | `ocornut/imgui` master |
| `awt_Frame.cpp` / `awt_InputTextInfor.cpp` | `openjdk/jdk` master |
| `wx-evtloop.cpp` / `wx-window.cpp` | `wxWidgets/wxWidgets` master |
| `tk-tkWinX.c` | `tcltk/tk` master |
| `ros-defwnd.c` | `reactos/reactos` master（`win32ss/user/user32/windows/defwnd.c`） |

Firefox 52.9 ESR 的 `IMMHandler.cpp` 见 DEF-030 既有取证记录。LiberNT TIP 提交/定位路径取自本仓库 `tip/tsf_edit_session.cpp`、`tip/tsf_key_sink.cpp`、`framework/platform/win32/tsf/`。
