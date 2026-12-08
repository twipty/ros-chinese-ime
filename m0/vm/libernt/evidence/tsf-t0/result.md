# LiberNT TSF/TIP T0 证据（空 TIP 探针）

- 目标产物：`rospinyin-tip.dll`（`tip/` 构建，PE32+）
- 触发键：`A`（`tip/tsf_key_sink.cpp` 的 `kProbeKey`），固定上屏字符：`a`
- 固定 GUID：CLSID `a45da680-5da9-4f56-bab7-9477dcdb62a6`；Profile `c0f7af71-7740-40f7-b931-e309a3596618`
- QMP：`m0/vm/qmp.py --port 6614`，注入需显式 `--inject`（owner 2026-12-08 已授权本环境）
- 状态：6084 启动与 QMP 键鼠注入通道**已实测验证**（见下节）；T0.1–T0.4 **未取证**（下表实测列未填前不得判通过）

| 步骤 | 命令/操作 | 期望 | 实测结果 | 证据 |
|---|---|---|---|---|
| T0.1 DLL 被 TSF 激活 | `regsvr32 rospinyin-tip.dll`；在记事本切换输入法 | 无错误码；进程加载 `rospinyin-tip.dll` | （待填） | （截图/日志路径） |
| T0.2 语言对话框列出并选中 | `InstallLayoutOrTip(L"0804:{CLSID}{GUID}", 0)`；打开输入语言对话框 | 出现 `RosPinyin TIP T0`，可勾选 | （待填） | （截图路径） |
| T0.3 固定字符上屏 | 记事本按 `A` | 上屏 `a`，不经过拼音引擎 | （待填） | （截图路径） |
| T0.4 卸载无残留 | `regsvr32 /u rospinyin-tip.dll`；回读 `CTF\TIP` 与 `CTF\SortOrder\AssemblyItem` | 目标 CLSID/GUID 无残留；Preload 未变 | （待填） | （reg query 输出） |

## 6084 启动与 QMP 键鼠注入验证（2026-12-08 实测）

**启动**：`bash m0/vm/libernt/start-libernt.sh start` → QEMU running (pid 203570)，VNC 5905 / noVNC 6084 / QMP 6614 / HTTP 8000 / FTP 2121 全部 LISTEN。Guest 已进入桌面（1024×768，LiberNT 0.4.17-amd64-dev，build 8e478a2）。`qmp.py --port 6614 mice` 显示当前指针设备为 QEMU HID Tablet（absolute=true）。

| 验证项 | 操作 | 期望 | 实测 | 证据 |
|---|---|---|---|---|
| 抓帧通道 | `qmp.py --port 6614 shot` | PNG 可落盘 | PNG 723,539 B，桌面正常 | `t0-0-boot.png` |
| 鼠标注入（移动） | `--inject move 38 480 1024 768` | 指针到 Command Prompt 图标 | 指针落在图标上 | `mouse-01-move.png` |
| 鼠标注入（双击） | `--inject click` ×2（间隔 120ms） | 打开 Command Prompt | 打开 `C:\Users\User>` 窗口 | `mouse-02-open-cmd.png` |
| 键盘注入（字母/数字/连字符/回车） | `--inject type "echo QMP-INJECT-OK-6084"` + `--inject key ret` | cmd 完整回显并输出 | 回显与输出均为 `QMP-INJECT-OK-6084`，无丢字/重复/乱码 | `kb-02-cmd-echo.png` |
| 注册表基线 | `--inject type "reg query HKLM\SOFTWARE\Microsoft\CTF\TIP"` + ret | 无目标 CLSID | 查询无输出，CTF\TIP 下无 `a45da680-…` | `kb-03-reg-ctf-tip-baseline.png` |
| 记事本对照（未装 TIP） | `--inject key shift a` + `--inject type "a"` | `Aa`，列 3 | 编辑区 `Aa`，状态栏 Line 1, column 3；Shift+A 产生 `A`、小写 `a` 产生 `a` | `kb-04-notepad-open.png`、`kb-05-notepad-A-baseline.png` |

**结论**：6084 的 QMP 6614 注入通道对鼠标（绝对定位、双击）与键盘（普通字符、Shift 组合、回车）均真实生效，结果计入验收证据；`kb-01-cmd-echo.png` 是开机自启 cmd 自行关闭时的无效尝试，不作证据。

**与 T0 验收的关系**：以上只证明注入通道和 guest 输入基线可用，**不等于 AC3/AC4 通过**。当前 `rospinyin-tip.dll` 未构建（本机无 x64 交叉编译器，CI MINGW64 产物未回传），未执行 regsvr32/InstallLayoutOrTip，故 T0.1–T0.4 仍为未取证。`kb-05` 是未装 TIP 时的对照：装 TIP 后按 `Shift+A` 应上屏 `a` 而非 `A`，届时以同样注入步骤复测。

## x64 交叉编译环境搭建（2026-12-08）

- 本机是 Arch Linux、无 apt、sudo 不可用；`libernt/setup-cross-toolchain.sh` 从清华 Arch 镜像下载 5 个 MinGW-w64 包（gcc 16.2.0 / binutils 2.47 / crt 14.0.0 / headers 14.0.0 / winpthreads 14.0.0），解压到 `~/.workbuddy/binaries/mingw-w64-x86_64/sysroot`（1.7 GB），无需 root、脚本幂等。
- Arch 的 x64 CRT 包缺少 `libmsctf.a`（i686 包里有）：脚本从 i686 导入库提取 82 个导出符号，用 `x86_64-w64-mingw32-dlltool` 重建 x64 版；TIP 实际只引用 `TF_CreateInputProcessorProfiles`。
- 交叉编译器开箱可用（hello.exe 为 PE32+）；`cmake --preset win64-cross` + `cmake --build --preset win64-cross --parallel` 67/67 目标成功，无需改仓库 toolchain 文件。
- 产物：`build-cross64/ime/rospinyin.ime` 3.2 MB、`build-cross64/tip/rospinyin-tip.dll` 842 KB，`file` 均报 PE32+ x86-64。已复制到 `m0/share/rospinyin-x64.ime` 与 `m0/share/rospinyin-tip.dll`（guest 经 HTTP 8000 下载），未覆盖 i386 的 `rospinyin.ime`。
- 导入表差异：本地 Arch 工具链默认链接 UCRT，多出 `api-ms-win-crt-*.dll`（Windows 10+ 系统 API-set）；CI 的 MSYS2 MINGW64 用 `msvcrt.dll`。CI A7 白名单保持原样，本地检查须把 UCRT API-set 视为允许项；两者都是合法 Windows x64 产物。是否能在 LiberNT 加载由实机 T0 回答。

## 已知平台限制

- LiberNT 的 `ITfInputProcessorProfiles::RemoveLanguageProfile` 与 `SubstituteKeyboardLayout`
  返回 `E_NOTIMPL`：`DllUnregisterServer` 已记录该返回值，若 T0.4 有残留，按
  `libernt/DEVELOPMENT-PLAN.md` §3.2 走 `UnregisterProfile` 直删表路径并记录为平台限制。
- TIP 与 IMM 同为 `0x0804`，T0 只注册 TIP，不写默认输入法；互斥安装器属 T2，本轮不做。

## 取证命令模板

```bash
cd /home/twipty/WorkBuddy/2026-11-12-20-02-47/ros-pinyin/m0/vm/libernt
./start-libernt.sh status          # 确认 QMP 6614 LISTEN
python3 ../qmp.py --port 6614 shot evidence/tsf-t0/t0-1.png
python3 ../qmp.py --port 6614 --inject click <x> <y> <w> <h> left
```

## 断言清单（dev-loop 证据锚点）

- assert: AC1 `-fsyntax-only` exit=0；`check_m1.py` 138/138 checks passed（本地实测）。
- assert: AC2 CMakePresets.json 含 win64-mingw / win64-cross；ci.yml 含独立 MINGW64 job 且 i686 严格导入断言原样保留。
- assert: AC3 6084 记事本按 A 上屏固定字符 a；输入语言对话框可见并可勾选 TIP（未取证）。
- assert: AC4 卸载后 CTF\TIP 与 CTF\SortOrder\AssemblyItem 中目标 CLSID/GUID 无残留，Preload 值未变（未取证）。
