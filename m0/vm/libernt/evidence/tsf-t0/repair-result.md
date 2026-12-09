# LiberNT TIP T0 修复轮实机证据（2026-12-09）

- 轮次：`LiberNT T0 修复：COM 自注册 + HKCU Enable + SortOrder 兜底`
- 基线：`4157d21`；本轮源码改动见 `tip/tsf_register.cpp`、`tip/tsf_server.cpp`、`tip/tip_internal.hpp`、`tools/check_m1.py`
- 产物：`build-cross64/tip/rospinyin-tip.dll`，PE32+，2,827,548 B，SHA256 `1ae9c5c1c2e12afdd7bed262156a292c24913f1ee204da04f80738a7ab0f09bd`；已复制到 `m0/share/rospinyin-tip.dll`，guest 下载字节数一致
- 注入：`m0/vm/qmp.py --port 6614 --inject`（owner 已授权 6084）
- 原 `result.md` 是 T0 首轮历史证据，本文件不改写它

## 静态与构建门禁

| 项 | 结果 | 证据 |
|---|---|---|
| `python3 tools/check_m1.py` | **142/142 checks passed**（新增 4 条 T0 注册契约断言，原 138 条保持） | 宿主执行输出 |
| `python3 tools/check_docs.py .` | 7/7 passed | 宿主执行输出 |
| `python3 tools/check_core.py` | 10/10 passed | 宿主执行输出 |
| `python3 tools/check_icons.py` | 33/33 passed | 宿主执行输出 |
| `cmake --preset win64-cross && cmake --build --preset win64-cross --parallel` | 成功；`rospinyin.ime` 与 `rospinyin-tip.dll` 均 PE32+ | 宿主执行输出 |
| TIP 导入表 | `ADVAPI32.dll`、`KERNEL32.dll`、`OLE32.dll`、`MSCTF.dll` + 本地 UCRT API-set；无新增非系统 DLL | `objdump -p` |

> 本地 Arch MinGW-w64 链接 UCRT，CI MSYS2 用 `msvcrt.dll`；该差异已在首轮 `result.md` 记录，A7 白名单未放宽。

## 实机步骤与证据

| 步骤 | 操作 | 实测 | 截图 |
|---|---|---|---|
| 前置基线 | 6084 已运行，QMP 6614 / HTTP 8000 LISTEN；`Preload` 仅 `1 REG_SZ 00000409`，`HKCR\CLSID\{A45DA680…}` 不存在 | 干净 | `repair-00-before.png` |
| 下载 TIP | `D:\WGET.EXE http://10.0.2.2:8000/rospinyin-tip.dll -O C:\Users\User\rospinyin-tip.dll` | `done: 2827548 bytes written`，`dir` 显示 2,827,548 B | `repair-01b-download-done.png` |
| 首次注册（暴露问题） | `regsvr32 rospinyin-tip.dll` | 弹窗成功，但回读 CLSID 键不存在；原因是代码把路径写成 `HKCR\SOFTWARE\Classes\CLSID\…`（`HKEY_CLASSES_ROOT` 已是 `SOFTWARE\Classes` 合并视图） | `repair-02-register.png`、`repair-04-registry-clean.png` |
| 清理与修正重建 | 删除错误嵌套键，重建 TIP，重新下载 | 新 SHA256 `1ae9c5c1…` | `repair-05b-first-unregister-result.png`、`repair-06b-fixed-dll-done.png` |
| 修正后注册 | `regsvr32 rospinyin-tip.dll` | 弹窗：`DllRegisterServer in rospinyin-tip.dll succeeded.` | `repair-07-fixed-register.png` |
| AC1 COM 注册 | `reg query "HKCR\CLSID\{A45DA680-5DA9-4F56-BAB7-9477DCDB62A6}\InprocServer32" /s` | `(Default) REG_SZ C:\Users\User\rospinyin-tip.dll`；`ThreadingModel REG_SZ Apartment` | `repair-08-fixed-registry.png` |
| AC2 用户侧启用 | `reg query "HKCU\SOFTWARE\Microsoft\CTF\TIP\{A45DA680…}\LanguageProfile\0x00000804\{C0F7AF71…}" /s` | `Enable REG_DWORD 0x1` | `repair-08-fixed-registry.png` |
| AC3 SortOrder 兜底 | `reg query "HKCU\SOFTWARE\Microsoft\CTF\SortOrder\AssemblyItem\0x00000804\{34745C63…}" /s` | 新增 `00000001`：`CLSID={A45DA680…}`、`Profile={C0F7AF71…}`、`KeyboardLayout=0x0`；未写任何默认项 | `repair-08-fixed-registry.png` |
| AC4 红线 | `reg query "HKCU\Keyboard Layout\Preload"` | 仍仅 `1 REG_SZ 00000409` | `repair-08-fixed-registry.png` |
| T0.2 UI 枚举 | `intl.cpl` → Languages → Details | Installed services 仍只有 `EN English (United States) → Keyboard → US`，无 `RosPinyin TIP T0`、无 Chinese (PRC) | `repair-09-intl.png`、`repair-10-languages.png`、`repair-11-text-services.png` |
| T0.3 固定字符上屏 | 记事本按 `Shift+A` | 上屏 `A`，状态栏 Line 2, column 2（前置 `ret` 产生换行）；TIP 未被激活，`a` 未上屏 | `repair-12-notepad-open.png`、`repair-13-notepad-shift-a.png` |
| T0.4 卸载 | `regsvr32 /u rospinyin-tip.dll` + 注册表回读 | 弹窗返回 `0x8004005`（LiberNT TSF 卸载 API 失败），但目标 CLSID 键不存在、HKCU `Enable` 不存在、SortOrder 无目标条目、`Preload` 未变 | `repair-15b-final-unregister.png`、`repair-16-final-clean.png` |

## 门禁判定

| 项 | 判定 | 说明 |
|---|---|---|
| AC1 COM 自注册 | **通过** | 绝对路径 + `ThreadingModel=Apartment`，卸载后无残留 |
| AC2 HKCU Enable | **通过** | 注册写 `0x1`，卸载删除该值；HKLM 侧仍由 TSF API 管理 |
| AC3 SortOrder 兜底 | **通过（写入层面）** | 仅在 `ERROR_PROC_NOT_FOUND` 时写；未写 `Preload` 或默认 TIP 项；平台是否使用由 T0.2/T0.3 判定 |
| AC4 静态与构建门禁 | **通过** | 142/142 + 7/7 + 10/10 + 33/33 + x64 PE32+ |
| AC5 实机与诚实记录 | **通过** | 所有失败项均留截图；`result.md` 未改写 |
| T0.1 DLL 被 TSF 激活 | **部分通过** | `regsvr32` 注册成功，COM/HKCU/SortOrder 落点正确；UI 未激活 |
| T0.2 语言对话框枚举 | **未通过** | 平台限制依旧 |
| T0.3 固定字符上屏 | **未通过** | 平台限制依旧 |
| T0.4 卸载无残留 | **通过** | 目标 CLSID/GUID 无残留，`Preload` 未变；`regsvr32 /u` 返回码非成功已如实记录 |

**结论**：前一轮三项代码/可绕行问题已逐项修复并有实机回读；第 4/5 层 LiberNT 平台阻断未被绕过。按 `libernt/DEVELOPMENT-PLAN.md` §3.2「四项全过才接引擎」，**T0 门禁仍未全过，不得进入 T1**。后续只能走 LiberNT 上游修复 `InstallLayoutOrTip` / TSF TIP 枚举，或由 owner 另行裁决是否接受平台专项替代路径。

## Guest 清理状态

- 目标 TIP 已卸载；`HKCR\CLSID\{A45DA680…}` 不存在，HKCU `Enable` 不存在，SortOrder 无目标条目（仅保留空的父键与类别键）。
- `HKCU\Keyboard Layout\Preload` 仍为 `1 REG_SZ 00000409`。
- 下载的 `rospinyin-tip.dll` 与 `rpfix-*.bat` 留在 `C:\Users\User\`，不含注册表状态；如需完全清盘可执行 `start-libernt.sh reset`。
