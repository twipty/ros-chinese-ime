# LiberNT TSF/TIP T0 证据（空 TIP 探针）

- 目标产物：`rospinyin-tip.dll`（`tip/` 构建，PE32+）
- 触发键：`A`（`tip/tsf_key_sink.cpp` 的 `kProbeKey`），固定上屏字符：`a`
- 固定 GUID：CLSID `a45da680-5da9-4f56-bab7-9477dcdb62a6`；Profile `c0f7af71-7740-40f7-b931-e309a3596618`
- QMP：`m0/vm/qmp.py --port 6614`，注入需显式 `--inject`（owner 2026-12-08 已授权本环境）
- 状态：**未取证**（下表实测列未填前不得判通过）

| 步骤 | 命令/操作 | 期望 | 实测结果 | 证据 |
|---|---|---|---|---|
| T0.1 DLL 被 TSF 激活 | `regsvr32 rospinyin-tip.dll`；在记事本切换输入法 | 无错误码；进程加载 `rospinyin-tip.dll` | （待填） | （截图/日志路径） |
| T0.2 语言对话框列出并选中 | `InstallLayoutOrTip(L"0804:{CLSID}{GUID}", 0)`；打开输入语言对话框 | 出现 `RosPinyin TIP T0`，可勾选 | （待填） | （截图路径） |
| T0.3 固定字符上屏 | 记事本按 `A` | 上屏 `a`，不经过拼音引擎 | （待填） | （截图路径） |
| T0.4 卸载无残留 | `regsvr32 /u rospinyin-tip.dll`；回读 `CTF\TIP` 与 `CTF\SortOrder\AssemblyItem` | 目标 CLSID/GUID 无残留；Preload 未变 | （待填） | （reg query 输出） |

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
