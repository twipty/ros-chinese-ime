# R3/T4 TSF 工具条与托盘图标实机验收（2026-12-15）

环境：隔离克隆机 `libernt-clone`（QMP 6615 / VNC 5906 / HTTP 8001 / `m0/share-clone`），
基线来自 `snapshots/libernt-amd64-4b393a4-font-tip.qcow2`（Dec 4 `4b393a4`，TIP 已装、0804 激活）。
测试期间内核/镜像未改动；克隆盘为一次性工作盘。

被测产物：`build-cross64/tip/rospinyin-tip.dll`，最终 sha256
`e9668d01a06c0bc6ee6174e819822f133fe91a2816b82feaca0d92d55029740f`（3,563,533 B）。
已完成功能的实机交互取证用的是同一份代码的前一构建（`6db637fc…` / 3,563,533 B），
最终版仅按 `check_m1` 断言调整 `update_toolbar_buttons()` 局部变量声明次序，随后重部署复验
`nihao`+空格→「你好」与工具条可见。

## 问题与根因

1. **工具条不出现**：TIP 只有 `ITfTextInputProcessor`/`ITfKeyEventSink`，`Activate()` 只做
   `AdviseKeyEventSink`。IMM32 的工具条由 `activate_session()`（`ImeSelect`/`ImeSetActiveContext`）
   调 `UiToolbarShow` 显示，按键路径调 `UiToolbarSetOpen` 同步；且 `update_toolbar_buttons()` /
   `on_toolbar_action()` 依赖 `acquire_session(ctx.himc)`/`Win32Host(himc)`（IMM32 会话表）。
   TIP 以 `ITfContext*` 为会话键、状态在 `imfw::tsf::Session`，两处都不适用，工具条从未创建。
2. **托盘/语言栏图标没有**：LiberNT `4b393a4` 默认镜像不启动 `ctfmon.exe`
   （`tasklist` 只有 `explorer.exe`），且 `base/ctf/msutb/msutb.cpp` 的
   `CTipbarWnd::ShowFloating` 与 `base/ctf/msctf/langbarmgr.cpp` 的 `CLangBarMgr::s_ShowFloating`/
   `s_GetShowFloatingStatus` 均为 `E_NOTIMPL`。`Shell_NotifyIconW` 经 explorer 托盘
   （`WM_COPYDATA`→`Shell_TrayWnd`）可用（专用 `traytest.exe` 实测 `nim_add ok=1 err=0`，点击回调弹
   MessageBox 成功）。

## 实现

- **共享 UI 层桥**：`imfw::UiToolbarBridge`（`state`/`action`/`reload` + `user`）存入
  `UiSessionContext::toolbar_bridge`；`update_toolbar_buttons()` 桥非空时从桥取五个开关，
  `on_toolbar_action()` 先让桥处理、未接管项（设置/软键盘）走原 UI 逻辑；IMM32 路径不变。
- **TIP 浮动工具条**（`tip/tsf_toolbar.cpp`）：以 `TextService*` 作 UI 句柄复用 `UiToolbarShow/
  Hide/UiDestroy`；`Activate` 设桥+`adopt_focus_context()`+同步+显示；`Deactivate` 隐藏并清理；
  `OnSetFocus(TRUE/FALSE)` 显示/隐藏；每条按键前更新 `m_active_ctx` 并同步。
  `adopt_focus_context()` 用 `ITfThreadMgr::GetFocus`→`ITfDocumentMgr::GetTop` 兜底首键前点击。
- **TIP 托盘图标**（`tip/tsf_tray.cpp`）：`Shell_NotifyIconW` 添加 `IDI_ROSPINYIN`（`tip_res.rc`），
  tooltip「RosPinyin 拼音输入法」，左键切换中/英，右键菜单「中/英文切换 / 设置…」，
  `TaskbarCreated` 重建。
- **链接**：`tip/CMakeLists.txt` 加 `tsf_toolbar.cpp`、`tsf_tray.cpp`、`shell32`
  （CI 导入表允许列表已含 `SHELL32.dll`）。

## 实机结果

| 项 | 结果 | 证据 |
|---|---|---|
| 新 cmd 打开即出现浮动工具条（右下角，7 个图标） | 通过 | `01`、`02` |
| 托盘溢出区出现玫瑰图标，悬停提示「RosPinyin 拼音输入法」 | 通过 | `03`、`04` |
| 点击托盘图标切换中/英，工具条首图标玫瑰↔A 同步 | 通过 | `03`→`04` |
| 工具条 Width 点击：月牙↔满月 | 通过 | `05` |
| 工具条 Glyph 点击：快/全 | 通过 | `06` |
| 设置齿轮：`act=5` → `pre-configure`/`post-configure`，模态对话框打开，点「取消」可关闭并恢复输入 | 通过（见限制 1） | `07`、`08`、`10` |
| 工具条 Keyboard 点击：软键盘弹出（标点页 12 页签完整） | 通过（见限制 2） | `09` |
| 最终产物重部署后 `nihao`+空格 → 上屏「你好」，工具条可见 | 通过 | `01` |

## 已知限制 / 待办（不在本轮范围）

1. **设置对话框子控件在 LiberNT 不绘制**：窗口标题「RosPinyin 设置」和「取消」按钮可见可点，
   所有 Static/ComboBox/Edit 与「确定」按钮区域为空白底色（`08`）。同一对话框代码在 ReactOS 上正常；
   需在后续 T4 轮用 IMM32 对照确认是 LiberNT 子控件/弹出窗口绘制差异还是 TIP 调用路径问题。
2. **软键盘标题带「(符号字体缺失 请重新安装)」**：克隆基线未装 RoseSymbol 字体（仅 Droid 字体包），
   属预期；标题与键面（Droid 回退）显示正常。
3. **托盘图标重复（3 个玫瑰图标，`11`）**：`enumw.exe` 确认每个进程只有一个
   `RosPinyinTipTrayWnd`，但 explorer 自身有 2 个 TIP 工具栏窗口、cmd 1 个；rose 图标数量多于活动进程数，
   疑为 LiberNT explorer 托盘对 `NIM_DELETE` 后同 (hWnd,uID) 重加不回收旧项（或单进程多 `TextService`
   手递时删除失败）。已改为 owner 切换时不再 remove/re-add；多进程/多线程共用单一托盘与工具条窗
   需后续 T4/T5 统一（`UiStore` 按进程单例）。
4. **桌面常驻工具条**：explorer 线程一旦激活过 TIP（如地址栏），其工具条在回到桌面后仍显示
   （`on_toolbar_action`/焦点事件限制）。需后续用可编辑上下文判定收严显示条件。
5. **托盘右键菜单未取证**：溢出面板图标右键会先关闭面板，`WM_RBUTTONUP` 未观测到菜单；待补。
6. **安装器未重建**：`m0/share-clone/pkg/INST64.EXE` 仍内嵌旧 TIP DLL 哈希/大小
   （3,550,116 B，T1 基线件）；`pkg/rospinyin-tip.dll` 已更新为最终产物（`e9668d01…`），
   安装器 `/tsf` 校验与 T2 双包交付同步待做。

## 测试通道坑（补充 `tools/ginject/README.md`）

- QMP `--inject type` 会走 TIP：中文态下字母被组词（`d:\wget…` 变成「的/货/…」），
  必须 `--inject key shift` 切英文（首图标变 A）后再注入；若当前会话在工具条测试里切过
  「全角/全角标点」，英文态下 ASCII 仍会变全角导致 cmd 不认命令——建议 UI 交互测试另开新 cmd（新会话默认半角）。
- QMP 键名空格用 `spc`（`space` 不被接受）；多余首字符可用前置空 `ret` + 前导空格吸收。
- 替换正在加载的 `rospinyin-tip.dll` 必须 `move` 旧文件后 `copy` 新文件，再关旧 cmd 进程；
  `del` 旧映象会 Access denied（正常，留在克隆盘，重置克隆即清）。
- 工具条 `dock_bottom_right` 随任务栏高度变化（重启后任务栏更高，工具条上沿从 y≈733 变 y≈722），
  点击前先截图确认图标实际纵坐标，勿写死 748。
- 窗口枚举可用小工具 `enumw.exe`（`EnumWindows` 过滤 `R*` 类名）确认 `RosPinyinToolbar`/
  `RosPinyinTipTrayWnd` 的 pid 与可见性。
