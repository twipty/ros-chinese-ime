# P10 文津字体包集成 — 6081 nightly 实机验收报告

日期：2026-12-13 21:20–21:40（GMT+8）
机器：6081 = `reactos-nightly.qcow2`，ReactOS 0.4.17-dev（build 20261128）
驱动：`m0/vm/p18_step.py`（QMP `127.0.0.1:6620`，800×600）；本轮由 owner 授权
助手直接注入键鼠（此前各轮为 owner 手工，故未复用 `k0_step.py`）。
帧：`steps/`（72 帧，入库仅关键帧）。

## 0. 判据与结果一览

| # | 判据 | 期望 | 实测 | 帧 | 结论 |
|---|---|---|---|---|---|
| 1 | 装前基线 | `wenjin font : MISSING`、`reg: 0/3 (missing P0, P2, P3)` | 完全一致；另 `droid font : MISSING / missing` 作为「不误删」对照 | `16-status-before.png` | ✅ |
| 2 | `/fontinstall <目录>` 全有 | 三条 `copied`（字节数精确）+ `installed … 3/3` | P0 21,796,408 / P2 29,163,328 / P3 6,050,252；`installed WenJin font pack 3/3` | `18-fontinstall.png` `19-fontinstall-tail.png` | ✅ |
| 3 | 装后即报（未重启） | `present 3/3` + `reg: 3/3` | 一致，无提示行 | `21-status-after.png` | ✅ |
| 4 | 重启后仍成立 | 同上（注册值过重启） | 一致 | `26-status-reboot.png` | ✅ |
| 5 | 文件落点 | `%SystemRoot%\Fonts` 三件、字节精确 | `dir` 3 Files，57,009,988 bytes | `28-dir-fonts.png` | ✅ |
| 6 | GDI 族名可枚举 | 三个族名出现在字体列表 | 列表末尾出现三条 `WenJin Mincho Plane …`；选中后 `Font:` 读全名、`Script` 自动切 `CHINESE_GB2312` | `40-font-wenjin.png` `42-select-p0.png` | ✅ |
| 7 | 字形渲染（按平面） | P0 出 BMP/ExtA，P2 出 Plane2 | P0：`你好世界` `㐀㐁` 为真实字形，Plane2/3 仍方框；P2：`𠀀𠀁` 为真实字形，Plane3 仍方框 | `43-p0-render.png` `47-p2-render.png` | ✅ |
| 8 | `/u` 对称清理 | 三行 `removed`；非我装的不动 | `WenJin P0/P2/P3 removed`；`RoseSymbol` 与 `Droid font` 均 `left untouched`；`dir` → `File not found`，`reg: 0/3` | `50-uninstall.png` `53-status-after-un.png` | ✅ |
| 9 | 卸载后重启，族名消失 | 列表无 WenJin | 列表末尾为 `Wingdings`，无任何 WenJin；同一文件回到全方框 | `70-font-list-negative.png` | ✅ |
| 10 | §10.3 半件（缺 P3） | `[error] WenJin P3 not found`、退出码 4、**一个文件都不落盘** | 报错指向 `c:\wj\WenJinMinchoP3-Regular.ttf`；无任何 `copied` 行；`dir Fonts\WenJin*` → `File not found`；`if errorlevel 5` 不打印、`if errorlevel 4` 打印 `RC-GE-4` → 退出码**恰为 4** | `60-halfinstall.png` `63-check-nofiles.png` `67-rc.png` | ✅ |

**结论：P10 实机判据 10/10 通过。** 全有或全无、两行三态、逐平面所有权清理与负向防线均在真机成立。

## 1. 现场事实（供后续轮次复用）

- 本盘 `%SystemRoot%` = `C:\ReactOS`，控制台起始目录 `C:\Users\Administrator`。
- 本盘**无 `wget`**；`tools.iso` 挂在 D:（卷标 `ROSPINYIN_TOOLS`），可用
  `copy d:\wget.exe c:\wj\` 起步。
- ⚠️ D: 里的 `INSTALL-ROSPINYIN.EXE` 是 **751,816 B 的旧件**（12-12 刻盘），
  不能当被测件。共享下载的新 CLI 为 **765,671 B**，与 `build-standalone` 一致。
- HTTP 共享实测速率约 0.7–1 MB/s：P0 约 30 s、P2 约 45 s、P3 约 20 s。
- 记事本改字体需「Alt+O → Font…」；字体列表框不响应 `End`/字母跳转，
  **只能点右侧滚动条下箭头**逐格翻（WenJin 在列表末尾，约需 22 格）。
  点条目时列表会在选中后轻微滚动，二次点击要按新截图重定位（本轮先误点到 Wingdings）。
- ⚠️ **UTF-16 的 `.txt` 会把 `check_m1.py` 打崩**：它按 `.txt` 后缀全树 `read_text(utf-8)`，
  遇到 `FF FE` BOM 直接 `UnicodeDecodeError`（`check_m1.py:1637`）。本轮探测文件已改名
  `m0/share/glyph.dat`（不进扫描集合），门禁恢复 177/177。以后放 UTF-16 样本不要用 `.txt`。

## 2. 与计划的偏差（如实记录）

1. **渲染判据换成了「记事本选字体」而非 IME `[全]` 模式**。
   原因：本盘原有 IME 为旧构建（1,152,388 B），且判据 8 的 `/u` 会把它一并卸掉
   （见下条），无法在中途用 IME 打字取证。
   等价性：记事本字体列表 = GDI 族枚举（判据 6），选中后正文渲染 = 逐平面字形（判据 7），
   两者合起来比「IME 打一个生僻字」更直接地证明「字体真的可用」。Plane3 未单独取渲染帧，
   由「P0 下 Plane3 为方框、P2 下 Plane2 变字形」的对照已足够定位分面行为。
2. **`/u` 是整机卸载，顺带卸掉了本盘原存的旧 IME。** 卸载后
   `rospinyin.ime/dat/lexicon : MISSING`、`recorded HKL (none)`、`layout key missing`。
   这是 `/u` 的既定语义（不是新缺陷），但 **6081 盘当前处于「无 IME」状态**。
   字体部分未受影响（本就已清零）。
3. 判据 5 的「显式核对 `%SystemRoot%\Fonts` 三件」与判据 9 的「重启后族名消失」
   均按计划执行，未降级。

## 3. 环境改动（本轮新增，已入本地脚本，不入库）

- `start-vm.sh` 增 `-qmp tcp:127.0.0.1:$QMP_PORT`，`QMP_PORT = 6618 + VNC_DISPLAY`
  （6080→6619、6081→6620、6082→6621；6611/6612 被 m4-6082 实例占用）。
  原 6081 只有 HMP，无法注入绝对坐标，故必须先补通道再重启。
- `p18_step.py`：`shot/click/dblclick/key/type/sleep/cmd` 七个子命令，
  截图前把指针归位 `(760,40)`，避免悬停高亮被误读为选中。

## 4. 未覆盖 / 待决

- **Plane3 单帧渲染**：见 §2.1，判据上已闭环，但若后续要「三平面各一张」可补。
- **6081 是否恢复 IME**：需 owner 裁决。恢复路径 = `/step1`→重启→`/step2`→重启→
  `/step3`→`/step4`（CLI 用法明确要求 ReactOS 上分步 + 每次重启），
  且 `ImmInstallIMEW` 需目标文件未被映射（历史坑：错误码 3）。助手未擅自执行。
- **长文件名注册值**：`WenJin Mincho Plane 0/2/3`（25 字符）作为 `Fonts` 值名
  在重启后仍可枚举（判据 6/4），S1 登记的最大风险**未发生**，可销项。
