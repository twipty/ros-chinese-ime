# ginject — guest 侧键鼠注入服务（测试设施）

`ginject.exe` 是一个跑在**测试机 guest 内部**的极小 TCP 服务：宿主发一行命令，
它在 guest 的交互会话里调用原生 `SendInput` / `mouse_event`，再把结果回传。
它不是产品组件，不随输入法安装包分发，也不进入任何 release 产物。

## 1. 为什么需要它

原有两条注入路径都从 guest 外部合成事件：

| 路径 | 已知问题 |
|---|---|
| QMP `sendkey` | 长命令吞首字符；前台窗口决定落点；组合键需逐条拼 |
| VNC RFB KeyEvent（`guestctl.py`） | 坐标需换算；Shift/键位表差异曾导致丢字 |

guest 内部注入走的是同一套 `SendInput → WM_KEYDOWN/WM_CHAR` 路径，键位表、
焦点、会话都取自 guest 自身；宿主只需读回文本结果，不必猜坐标或截图读字。
它**不替代** `guestctl.py`：后者管三台 6080/6081/6082 与抓帧，本工具面向
6084 LiberNT / Win11 这类可安装服务进程的测试 guest。

## 2. 构建与部署

```bash
# 构建 64 位（LiberNT / Win11）
export PATH="$HOME/.workbuddy/binaries/mingw-w64-x86_64/sysroot/usr/bin:$PATH"
export ROSPINYIN_MINGW64_TOOLCHAIN=<repo>/presets/x86_64-w64-mingw32.cmake
cmake --preset win64-cross
cmake --build --preset win64-cross --target ginject

# 构建 32 位（ReactOS 6080/6081/6082）
export ROSPINYIN_MINGW_ROOT=$HOME/.workbuddy/binaries/mingw-i686
export PATH=$ROSPINYIN_MINGW_ROOT/usr/bin:$PATH
export ROSPINYIN_MINGW_SUFFIX=-posix
export ROSPINYIN_MINGW_TOOLCHAIN=<repo>/presets/i686-w64-mingw32.cmake
cmake --preset win32-cross
cmake --build --preset win32-cross --target ginject   # build-cross/.../ginject.exe (PE32 i386)

# 部署并执行一组命令（guest 前台必须是 cmd）
tools/ginject/deploy-on-guest.sh \
    --command "FG" --command "KEY n" --command "KEY i" \
    --command "KEY h" --command "KEY a" --command "KEY o" \
    --command "KEY space" --id gi-smoke-01
```

ReactOS 用专门的入口（6080 没有 QMP，走 VNC 键盘注入）：

```bash
tools/ginject/deploy-on-reactos.sh --profile 6080 --id r32-smoke-01 \
    --command "PING" --command "CONSOLE parent" --command "KEY A"
```

**owner 的 6084 工作机不要用于 agent 实验。** 用独立克隆机：

```bash
bash m0/vm/libernt/start-clone.sh start    # 磁盘/端口与 6084 完全隔离
# clone: QMP 6615, noVNC 6085, HTTP 8001, share=m0/share-clone
tools/ginject/deploy-on-guest.sh \
    --qmp-port 6615 --http-port 8001 --share "$PWD/m0/share-clone" \
    --evidence-root "$PWD/m0/vm/libernt/evidence/ginject-clone" \
    --port 6624 --gap 1 --id clone-smoke-01 \
    --command "EXEC notepad" --command "FG" --command "KEY n" --command "KEY space"
bash m0/vm/libernt/start-clone.sh reset    # 用完回到干净快照
```

部署脚本只向 guest 注入**一条**命令（下载并运行 `gi-run.bat`），后续全部走
控制通道。guest 通过 `10.0.2.2:<port>` 回连宿主，因此**不需要修改 QEMU
hostfwd，也不需要重启 VM**。若更愿意让 guest 监听，`ginject.exe --port N`
可开监听模式，宿主用 `ginject.py send --port N` 连接（此时 QEMU 需配 hostfwd）。

## 3. 线协议

UTF-8 文本，一行一命令、一行一回复。连接建立时 guest 先发：

```
HELLO|ginject/1.0|amd64|<pid>
OK|<payload>        ERR|<message>
```

| 命令 | 作用 | 成功回复 |
|---|---|---|
| `PING` | 连通性 | `OK|pong` |
| `ECHO <text>` | 原样回显（含空格） | `OK|<text>` |
| `DELAY <ms>` | 设置按键间隔，0–5000 | `OK|delay=<ms>` |
| `KEY <name\|vk>` | 按下并抬起一键 | `OK|key` |
| `DOWN <name\|vk>` / `UP <name\|vk>` | 单独按下 / 抬起 | `OK\|down` / `OK\|up` |
| `CHORD ctrl+shift+a` | 组合键 | `OK|chord` |
| `TYPE <utf-8 text>` | 逐 UTF-16 单元注入文本 | `OK|type` |
| `TYPEKS <ascii>` / `KEYS <ascii>` | 逐字符扫描码注入（真实键盘路径） | `OK\|typeks` |
| `CONIN <utf-8 text>` | 写一行到前台控制台输入队列并回车（支持 CJK） | `OK\|conin` |
| `CONINT <utf-8 text>` | 同上但不带回车 | `OK\|conin` |
| `MOVE <x> <y>` | 鼠标绝对移动（屏幕像素） | `OK|move` |
| `CLICK [left\|right\|middle]` | 单击 | `OK|click` |
| `DBLCLICK` | 双击左键 | `OK|click` |
| `WHEEL <delta>` | 滚轮 | `OK|wheel` |
| `FG` | 前台窗口 class/title | `OK|hwnd=…\|class=…\|title=…` |
| `SCREEN` | 屏幕像素尺寸 | `OK|w=…\|h=…` |
| `READ` | 前台 EDIT 后代 `WM_GETTEXT`（剪贴板兜底），逐字节断言 | `OK\|len\|edit\|<text>` |
| `FINDWIN <class>` / `FINDCHILD <parent> <class>` / `CHILDREN <parent>` | 定位窗口/子控件，句柄回传（`g_last_hwnd` 链式复用） | `OK\|hwnd=0x…` |
| `READHWND [hwnd]` | 显式句柄 `WM_GETTEXT` 读回，不依赖焦点 | `OK\|len\|hwnd\|<text>` |
| `CLEARHWND <hwnd>` | `WM_SETTEXT` 清空指定控件 | `OK\|clearhwnd` |
| `FOCUS [hwnd]` | 激活窗口（诊断用，不作为注入验收路径） | `OK\|focus` |
| `CONSOLE [parent\|pid] [N]` | 读 cmd 控制台屏幕缓冲区（含滚动历史） | `OK\|len\|console\|<text>` |
| `FGPID` | 前台窗口所属进程 pid | `OK\|hwnd=…\|pid=…` |
| `CLEAR` | Ctrl+A + DEL 清空焦点控件 | `OK\|clear` |
| `SLEEP <ms>` | 服务侧延时 0–5000 ms | `OK\|sleep` |
| `EXEC <命令行>` | 在 guest 里启动目标程序（如 `notepad`） | `OK|exec` |
| `RESTORE` | 把焦点还给启动服务的那个窗口 | `OK|restore` |
| `QUIT` | 回复后退出服务 | `OK|bye` |

键名取 guest 的 VK 表：`enter/ret/esc/tab/space/back/del/ins/home/end/pgup/pgdn`、
方向键、`shift/ctrl/alt/win`、F1–F12，或 `0x` 前缀的原始 VK（如 `0x41`）与
单个 ASCII 字符（由 `VkKeyScanA` 解析所需修饰键；**裸数字 `1` 表示字符 `1`，
不是 VK 0x01**）。`TYPE` 用
`KEYEVENTF_UNICODE`，在部分 ReactOS 构建上未实现时会退化为键位扫描。

宿主客户端：

```bash
python3 m0/vm/ginject.py selftest
python3 m0/vm/ginject.py send --command PING --command "KEY n"     # 连 guest 监听器
python3 m0/vm/ginject.py serve --script steps.txt --out out.txt   # 等 guest 回连
```

`--script` 每行一条命令，`#` 开头为注释。部署脚本会自动追加 `RESTORE` + `QUIT`：
`RESTORE` 把焦点还给拉起服务的 cmd，避免随后的清理注入误落到被测程序里；
`--gap 1` 可在 `EXEC` 后等一秒再读 `FG`（程序启动需要时间）。服务用 GUI 子系统
构建，本身不创建控制台窗口，也不抢焦点。

### 读回与焦点（测"吞键"时必读）

要把"到底落下哪个字符"读回 host 做逐字节断言，用 `READ`（Ctrl+A/Ctrl+C +
剪贴板，回复 `OK|<len>|clip|<text>`）。**不要**用 `FINDWIN`/`FOCUS` 去摆布
记事本：把焦点从 EDIT 上挪开后，注入只会落到顶层窗口或 cmd，看起来像"吞键"
其实是焦点错了。让 `EXEC notepad` 自然聚焦 EDIT，注入后再 `READ` 才可信。
`FINDWIN`/`FINDCHILD`/`READHWND`/`CLEARHWND`/`FOCUS` 仅供诊断窗口树，不作为
注入验收路径。

### 读回文本框/输入栏（免视觉验收，2026-12-15 研究）

主模型无视觉时，验收不靠截图：`READ`/`READHWND` 走跨进程 `WM_GETTEXT`
（`SendMessageTimeout` + `SMTO_ABORTIFHUNG`），实测记事本 EDIT（含 CJK
`OK|3|hwnd|你`）逐字节读回，且**不依赖焦点**（`RESTORE` 把焦点还给 cmd
后仍可 `READHWND`）。cmd 走 `CONSOLE`（屏幕缓冲区）。覆盖 `Edit`/
`RichEdit20W/A`/`RichEdit50W` 与组合框内嵌编辑子窗口；读不到自绘控件、
UWP、cmd 窗口本身的 `WM_GETTEXT`。证据
`m0/vm/libernt/evidence/ginject-clone/readback-research/RESEARCH.md`。

**Dec 基线（4b393a4）注意**：`TYPE`/`TYPEKS`/`KEY` 进记事本 EDIT **只落
首字符**（多次单字符也不累积）；旧基线（8e478a2，key-test2）全文落地。
基线差异，非注入器缺陷——IME 提交走 WM_CHAR/IME 消息路径，不受此影响。

### 提升 guest 调试级别（直接拿日志，2026-12-15 实测）

串口日志（`m0/vm/libernt/logs/serial-clone.log`，QEMU `-serial file:`）默认只收
err/warn/fixme。**用户态调试通道可运行时提升**：在测试 cmd 里

```
set DEBUGCHANNEL=+all        # 或定向：+win,+ctf（win32k / msctf 路径）
```

再启动被测应用，trace 级日志立即涌入串口文件（实测 8 秒 14,322 行，含
win32k 消息队列与 ctf/ime 路径 2,759 行）。排查 IME/TIP 问题时用定向通道，
`+all` 会洪水般增长。注册表路径
`HKLM\SYSTEM\CurrentControlSet\Control\Session Manager\Environment\DEBUGCHANNEL`
（REG_MULTI_SZ）写入成功但会话继承未确证，以会话级 `set` 为准。**内核态
DPRINT/DPRINT1 是编译期（NDEBUG）决定**，本镜像无法运行时提升，需 ReactOS
debug 构建。注意：CONIN 通道会吃引号，带引号的命令（reg query 等）走 HTTP
下发 bat（CRLF）；日志跨启动追加。

### 往控制台输入：不要用 TYPE（2026-12-15 Dec 构建实测）

`TYPE` 在 LiberNT Dec（`20261209-4b393a4`）上是**假成功**：`SendInput` 接受了
`KEYEVENTF_UNICODE` 事件、每个字符都回 `OK`，但 conhost 一个都不消费——屏幕上只留下
一串空提示符（`KEY ret` 生效、字符全丢）。同一个 `TYPE` 打进记事本 EDIT 是好的
（`Line 1, column 7` 证明 6 字符全落地），所以别拿 GUI 的结果推断控制台。

改走两条：

1. `TYPEKS` — 逐字符 `VkKeyScanA` + `KEYEVENTF_SCANCODE`。仍有一个坑：该构建下
   Shift 组合被吞，`echo ABC:123 xyz_test` 只落 `echo   xyztest`（大写、`:`、`_` 全丢）。
2. `CONIN` — **控制台首选**。`AttachConsole(ATTACH_PARENT_PROCESS)` +
   `WriteConsoleInputW` 直接写输入队列，逐 UTF-16 单元原样落地，不受键盘栈影响，
   而且**能送 CJK**（Latin 布局本来就打不出汉字）。这也是验证 cmd 中文字形的唯一免 IME 路径：

```
CONIN echo 中文测试成功 world
CONSOLE parent
```

注意 cmd 是在 ginject 退出后才消费输入队列的，所以「投递 → 退出 → 下一轮回读」是
两段式；同一次连接里 `CONSOLE` 读不到刚投递的那一行。

`CONSOLE parent` 要能用，`gi-run.bat` 必须**内联**启动 ginject：早期用 `start` 拉起，
父进程不再是那台 cmd，`AttachConsole(ATTACH_PARENT_PROCESS)` 直接 `pid=-1 err=87`。

证据：`m0/vm/libernt/evidence/ginject-clone/font-cmd-20261215/`。

### 读屏幕文字 / cmd 缓冲区

cmd 的文字**不在窗口 `WM_GETTEXT` 里**，而在控制台屏幕缓冲区（scrollback），
必须用 `AttachConsole` + `ReadConsoleOutputW`。`CONSOLE` 命令做这件事：

```
CONSOLE              # 附加到前台窗口所属进程，读可见区
CONSOLE parent       # 附加到父进程（推荐：部署脚本用 start 拉起，父进程即那台 cmd）
CONSOLE parent 40    # 读最后 40 行滚动历史
CONSOLE <pid> [N]    # 指定进程；FGPID 可查前台 pid
```

回复 `OK|<len>|console|<text>`，`\n` 表示换行，行尾补齐空格已去掉。
**LiberNT 限制**：`AttachConsole(<显式 pid>)` 返回 `ERROR_INVALID_HANDLE(6)`，
但 `AttachConsole(ATTACH_PARENT_PROCESS)` 正常——所以优先用 `parent`。
这是平台缺口，不是注入器问题；Win11 上显式 pid 路径可用。

实测证据 `m0/vm/libernt/evidence/ginject-clone/console-parent-20261214/`：
`CONSOLE parent` 回读 760 字节、`CONSOLE parent 40` 回读 1225 字节，
完整包含历史 `wget`/`del`/下载回显与 `C:\>` 提示符，逐行与截图一致。

2026-12-14 实测（clone，证据 `m0/vm/libernt/evidence/ginject-clone/key-test2-20261214/`）：
`\`、`\` via TYPE、`Shift+a`→`A`、`KEY A`→`A`、`Shift+;`→`:`、
`Shift+\`→`|`、`TYPE a\b:c!D` 全串、Ctrl+A 后 TYPE Z，9/9 逐字节正确——
**反斜杠与 Shift 组合键不被吞**。排查中修掉一个真实 bug：裸数字 `1` 曾被
当成 VK=0x01（导致 `Shift+1` 落 `:`），现规定单字符一律走 `VkKeyScanA`，
原始 VK 必须写 `0x` 前缀（如 `KEY 0x31`）。

## 4. 安全边界

- 只接受 `127.0.0.0/8` 与 `10.0.2.0/24` 的对端（监听模式在 guest 侧校验，
  回连模式在宿主侧校验）；实验室 LAN 上的其他机器不能驱动该通道。
- 服务不注册为开机自启、不写注册表、不触碰输入法栈；每次测试由 bat 拉起，
  `QUIT` 后退出，部署脚本默认清理 guest 上的 exe/bat/log（K7）。
- `EXEC` 会在 guest 里运行宿主给出的命令行，能力等同该 guest 用户；因此
  该通道只允许 SLIRP 网络内的宿主使用，且不要在有敏感数据的机器上启用。
- 控制台明文协议无认证，仅用于隔离的 QEMU 用户网络；不要绑定真实网卡。

### ReactOS（32 位）平台差异（2026-12-15 实测 6080）

- 控制台窗口类是 `ConsoleWindowClass`（LiberNT 是 `WineConsoleClass`）；
  `CONSOLE parent` 可用，读回真实缓冲区。
- **`CHORD shift+X` 不可靠**：会丢键。用 `KEY <字符>`（`!`、`A`、`\`、`|`），
  它内部由 `VkKeyScanA` 自动处理 Shift，实测逐字正确。
- **`READ` 不要走剪贴板**：ReactOS 上 Ctrl+A/Ctrl+C 不更新剪贴板，会读到
  上一轮旧文本造成假通过。工具已改为 EDIT 优先、剪贴板兜底；READHWND 在
  给定正确句柄时仍可用。
- 6080 的 `guestctl.py` 鼠标走 HMP 相对位移，对 usb-tablet 不生效，
  所以用键盘（`Ctrl+Esc`、首字母选择）启动程序，不要依赖双击图标。
- 证据：`m0/vm/evidence/ginject-reactos/README.md`。

## 5. 已知边界

- 一次只服务一个客户端；没有并发会话。
- `FG` 能确认前台窗口，但键仍落到当前焦点控件——这与真人操作一致，
  不能用来绕过焦点管理。
- 不做截图：抓帧仍用 HMP `screendump` / noVNC；本工具只负责输入与查询。
- 目前只构建 x64（`win64-mingw` / `win64-cross`）；i686 guest 仍用 `guestctl.py`。

### LiberNT TSF TIP 驻留时的注入注意（2026-12-15 实测）

- TIP 在中文态会把 QMP `--inject type` 的字母吃成拼音组词，`deploy-on-guest.sh` 的引导命令会乱码；
  先 `python3 m0/vm/qmp.py --port <qmp> --inject key shift` 切英文（工具条首图标变 A）再运行部署脚本。
- 若同一会话在 UI 测试里切过全角/全角标点，英文态输出的 ASCII 仍可能是全角导致 cmd 不认命令：
  UI 测试与注入部署分开做，或另开新 cmd（新会话默认半角）。
- QMP 空格键名是 `spc`；`CONIN` 直写控制台输入队列，不经过 TIP，不受中/英态影响。
- 替换 `C:\Windows\System32\rospinyin-tip.dll` 时必须先 `move` 旧文件再 `copy` 新文件并退出旧 cmd；
  被映象占用的旧文件 `del` 会 Access denied，属正常。
