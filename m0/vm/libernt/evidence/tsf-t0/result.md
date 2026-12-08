# LiberNT TSF/TIP T0 证据（空 TIP 探针）

- 目标产物：`rospinyin-tip.dll`（`tip/` 构建，PE32+）
- 触发键：`A`（`tip/tsf_key_sink.cpp` 的 `kProbeKey`），固定上屏字符：`a`
- 固定 GUID：CLSID `a45da680-5da9-4f56-bab7-9477dcdb62a6`；Profile `c0f7af71-7740-40f7-b931-e309a3596618`
- QMP：`m0/vm/qmp.py --port 6614`，注入需显式 `--inject`（owner 2026-12-08 已授权本环境）
- 状态：6084 启动与 QMP 键鼠注入通道**已实测验证**；T0 四步已实机执行，**门禁未全过**（T0.2/T0.3 受阻于 LiberNT 平台限制，见下节）。按 `DEVELOPMENT-PLAN.md` §3.2「四项全过才接引擎」，当前不得进入 T1。

| 步骤 | 命令/操作 | 期望 | 实测结果 | 证据 |
|---|---|---|---|---|
| T0.1 DLL 被 TSF 激活 | `regsvr32 rospinyin-tip.dll`；在记事本切换输入法 | 无错误码；进程加载 `rospinyin-tip.dll` | **部分**：DLL 加载成功，COM 注册写入 `CTF\TIP`（Profile `Description=RosPinyin TIP T0`、Category 两项），但 `regsvr32` 返回 `0x8007007F`，未能激活 | `t0-09-regsvr32.png`、`t0-10-reg-after-fail.png` |
| T0.2 语言对话框列出并选中 | `InstallLayoutOrTip(L"0804:{CLSID}{GUID}", 0)`；打开输入语言对话框 | 出现 `RosPinyin TIP T0`，可勾选 | **未通过**：`input.dll` 不导出 `InstallLayoutOrTip`；`Enable=1` 后对话框仍只列 English/US，Add 对话框的 IME 列表只有键盘布局、无 TIP | `t0-13-text-services.png`、`t0-18-api-result.png`、`t0-20-tip-visible.png`、`t0-27-ime-options.png` |
| T0.3 固定字符上屏 | 记事本按 `A` | 上屏 `a`，不经过拼音引擎 | **未执行**：TIP 未进入语言列表、无法激活；空 TIP 基线仍是 `Shift+A`→`A`（`kb-05`） | `kb-05-notepad-A-baseline.png` |
| T0.4 卸载无残留 | `regsvr32 /u rospinyin-tip.dll`；回读 `CTF\TIP` 与 `CTF\SortOrder\AssemblyItem` | 目标 CLSID/GUID 无残留；Preload 未变 | **通过**：`regsvr32 /u` 同样返回 `0x8007007F`，但 `CTF\TIP` 查询为空、`SortOrder\AssemblyItem` 键不存在、`Preload` 仍为 `1 REG_SZ 00000409`（全程未写） | `t0-30-unregister.png`、`t0-35-reg-tip-final.png`、`t0-36-reg-sort-preload.png` |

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

## T0 实机取证（2026-12-08 17:42–17:57）

**下载**：guest cmd 用 `D:\WGET.EXE http://10.0.2.2:8000/rospinyin-tip.dll -O C:\Users\User\rospinyin-tip.dll` 下载，`done: 862189 bytes written`，`dir` 显示 862,189 B，与本地产物一致（`t0-08-downloaded.png`）。

**注册失败根因（非代码缺陷）**：`regsvr32 rospinyin-tip.dll` 弹窗 `DllRegisterServer in rospinyin-tip.dll failed. Return code was: 0x8007007f`（`t0-09`）。但 `reg query HKLM\SOFTWARE\Microsoft\CTF\TIP /s` 显示目标 CLSID 的 `Category\Item` 两项与 `LanguageProfile\0x00000804\{C0F7AF71-…}` 已写入，`Description=RosPinyin TIP T0`、`Enable=0x0`（`t0-10`）——说明 `profiles->Register` / `AddLanguageProfile` / `RegisterCategory` 都成功，失败在最后一步 `call_install_layout_or_tip`。

用自制的 `probe.exe`（临时编译，非产品代码）测得（`t0-18-api-result.png`）：
```
msctf.dll: LoadLibrary=0x0007FF90E8E0000
TF_CreateInputProcessorProfiles: FOUND
input.dll: LoadLibrary=0x0007FF8E440000
InstallLayoutOrTip: NOT FOUND (GetLastError=0x000007F)
```
即 **LiberNT 的 `input.dll` 不导出 `InstallLayoutOrTip`**，与计划 §3.2 的 `E_NOTIMPL` 预期一致但更早一步失败；`GetProcAddress` 返回 NULL → `HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND)`。

**替代路径尝试（可逆诊断，已清理）**：把 Profile 的 `Enable` 从 0 改为 1 并回读确认（`t0-19`），重新打开 `intl.cpl` → Languages → Details，Installed services 仍只有 `EN English (United States) → Keyboard → US`，无 TIP（`t0-20`）。点 Add… 选 `Chinese (PRC)`（0x0804）后展开 Keyboard layout/IME，列表只有 Thai/Turkish/Ukrainian/US 等传统键盘布局，无 `RosPinyin TIP T0`（`t0-25`～`t0-28`）。故不写 `Preload`/不改默认输入法的前提下，TIP 无法进入语言栏，T0.3 无法执行。所有对话框已用 Esc 关闭（`t0-29`），未改动 `Preload`。

**卸载**：`regsvr32 /u rospinyin-tip.dll` 也返回 `0x8007007f`（同一缺失 API，`t0-30`），但注册表回读显示 `CTF\TIP` 查询为空、`CTF\SortOrder\AssemblyItem` 报 `Unable to find the specified registry key`、`HKCU\Keyboard Layout\Preload` 仍为 `1 REG_SZ 00000409`（`t0-35`、`t0-36`）——COM 注册与分类项全部清除，无残留、Preload 未变。

**结论与门禁**：T0.1 部分通过、T0.2 未通过（平台限制）、T0.3 未执行、T0.4 通过。四项未全过，**不进入 T1 接引擎**；是否改用替代启用路径（如直接写 `Preload` 加 0804）需 owner 裁决，因为 T0 纪律明确「只注册 TIP、不写默认输入法」，且互斥安装器属 T2。

**注入经验**：长命令连续输入时首个字符偶发被吞（`reg`→`eg`），先用一次空 `ret` 稳定焦点、并把 `type_text` 延迟提到 90 ms 后稳定（`t0-34` 失败、`t0-35` 成功）；带下划线/连字符的下载文件名偶发失败，改用 8.3 风格短名（`probe.exe`、`chk.bat`）可靠。失败帧已在对应条目注明，不作证据。

## 授权重测：放开 Preload 约束（owner 2026-12-08 裁决）

- owner 在 T0 受阻后裁决「放开 Preload 约束重测（需授权）」，按诊断性操作执行并承诺完成后清理。
- 原值 `HKCU\Keyboard Layout\Preload` = `1 REG_SZ 00000409`；写入 `2 REG_SZ 00000804`（`t0-37`），重启 guest。
- 重启后重新 `regsvr32 rospinyin-tip.dll`（仍 `0x8007007F`，但 COM 注册写入，`t0-39`），再把 Profile `Enable` 置 1（`t0-40`），第二次重启。
- 重启后 `intl.cpl` → Languages → Details 的 Installed services **仍只有 `EN English (United States) → Keyboard → US`**，无 `RosPinyin TIP T0`、无 Chinese (PRC)（`t0-42`）。
- 记事本按 `Ctrl+Shift` 切输入法后注入 `Shift+A`，编辑区仍为 `Ab`（大写 `A` + 小写 `b`），状态栏 Line 1, column 3（`t0-43`）——TIP 未被激活，T0.3 依然未执行。
- **结论**：即使放开「T0 不写 Preload」约束，LiberNT 的语言栏/TSF 仍不枚举该 TIP，平台限制无法用这条路径绕过。T0 门禁仍为四项未全过，不进入 T1。
- **清理已完成**：删除 `Preload` 值 2，回读恢复为仅 `1 REG_SZ 00000409`（`t0-48`）；`regsvr32 /u` 卸载（仍返回 `0x8007007F`，`t0-49`）；`CTF\TIP` 回读为空、无目标 GUID（`t0-50`）。Guest 已恢复干净状态。

## 已知平台限制

- **已实测**：LiberNT `input.dll` 不导出 `InstallLayoutOrTip`（`GetLastError=0x7F`），导致 `regsvr32`/`regsvr32 /u` 都返回 `0x8007007F`；TSF 本体（`msctf.dll`）与 `TF_CreateInputProcessorProfiles` 正常。这是 T0.2/T0.3 的阻塞点，不是 TIP 代码缺陷。
- LiberNT 的 `ITfInputProcessorProfiles::RemoveLanguageProfile` 与 `SubstituteKeyboardLayout`
  返回 `E_NOTIMPL`：`DllUnregisterServer` 已记录该返回值；本轮 T0.4 实测 `CTF\TIP` 与 `SortOrder\AssemblyItem` 均无残留，暂不需要直删表路径。
- TIP 与 IMM 同为 `0x0804`，T0 只注册 TIP，不写默认输入法；互斥安装器属 T2，本轮不做。是否放开这一约束以绕过 `InstallLayoutOrTip` 缺失，待 owner 裁决。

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
- assert: AC3 6084 记事本按 A 上屏固定字符 a；输入语言对话框可见并可勾选 TIP（**未通过**：TIP 未进入语言列表，无法激活，上屏未执行）。
- assert: AC4 卸载后 CTF\TIP 与 CTF\SortOrder\AssemblyItem 中目标 CLSID/GUID 无残留，Preload 值未变（**通过**：两表无残留，Preload 仍为 00000409）。
- assert: T0 门禁四项未全过，按 §3.2 不进入 T1；owner 已裁决并实测放开 Preload 仍无效，平台限制无法绕过。下一步建议转 A 泳道 IMM32 x64 或向 LiberNT 上游反馈 `InstallLayoutOrTip` 缺失。
