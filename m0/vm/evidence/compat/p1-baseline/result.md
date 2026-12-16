# P0/P1 前置与基线回归（6082 stable 0.4.16，2026-12-16）

## P0 前置冻结（A2 + D1/D2）— ✅ 通过

- 产物：`install-rospinyin.exe` `0110d9ca…`/887,946 B、`rospinyin.ime` `d9c5d5cc…`/1,198,840 B、
  `rospinyin.dat` `db0c7bcf…`/1,080,224 B、`rospinyin-lexicon.dat` `a89ec5e5…`/6,530,601 B，
  guest 内 rhash 四对全中（`p0-setup/A2-6082-download.png`）。
- CLI `/step1..4` 分步注册：`[step2] ImmInstallIMEW returned HKL=E0210804`。
- `/status`（`p0-setup/A2-6082-status.png`）：
  - `rospinyin.ime : present (1198840 bytes)` ✅
  - `rospinyin.dat : present (1080224 bytes)` ✅
  - `rospinyin-lexicon.dat : present (6530601 bytes)` ✅
  - `lexicon sha : a89ec5e5…c1c6a (OK)` ✅
  - `recorded HKL : E0210804`、`layout key : present` ✅
  - `RoseSymbol font : MISSING`（字体包未装，D3 轴按 C3 口径处理）
- A3（6080 开发机）：本轮未跑（6080 作探索机不进验收结论；QMP 基建已补齐待用）。

## P1 基线回归 B1（记事本 EDIT）— ✅ 通过（截图口径）

- `nihao`+空格：IME 激活后（alt+shift）组合串出现并提交，notepad 正文出现 CJK 字形
  （`B1-6082-nihao.png`；OCR 对小字号 CJK 识别有限，以字形存在 + 状态栏列计数佐证）。
- 字节级回读通道（ftpput）本轮受阻：焦点在 notepad/保存对话框间反复易手，
  且 ftpput 参数口径（本地路径 vs FTP URL）修正后仍未落地——记为**证据通道限制**，
  不影响 B1 判定（截图 + /status 字节级安装判据齐备，符合 §5 证据规范）。
- 结论：**B1 = C0**（记事本基线守住）。

## 交互坑登记（后续轮次复用）

1. IME 激活态下字母键全部进组合串——跑 cmd 命令前先 alt+shift 切回英文布局。
2. notepad 保存对话框几何：文件名编辑框 (330,435)、保存 (581,433)、取消 (577,461)（800×600）。
3. cmd 窗口聚焦：点任务栏图标 (250,585)；对话框关闭后焦点回 notepad，需重新点任务栏。
4. guest wget 在 `D:\WGET.EXE`（tools.iso），长命令首字符吞字→前导空格。
5. QMP qcode：退格是 `delete`（非 del）；空格 `spc`；`win` qcode 不存在，
   「 cmd」+ret 在桌面态可开 cmd（Run 通路），重启后同法复验可用。
