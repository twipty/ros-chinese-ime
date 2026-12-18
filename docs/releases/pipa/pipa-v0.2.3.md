# RosPinyin v0.2.3 — 兼容提交通道 + 查询式锚点

> 发布日期：2026-12-18 · 源码 tag：`pipa-v0.2.3` · 许可：MIT（IME/安装器）+ OFL 1.1（RoseSymbol 字体）

## 本版新增与修复

### DEF-030：IMM32 标准提交通道 + 查询式光标锚点

- **提交改走 `WM_IME_COMPOSITION + GCS_RESULTSTR`**：`ImeToAsciiEx` 将 UTF-16
  提交串写入输入上下文组合串缓冲区（`ImmLockIMC/ImmLockIMCC/ImmReSizeIMCC`），
  只返回一条标准组合消息；`DefWindowProc` 系原生控件、Firefox 52.9 ESR、
  Chromium、GTK、SDL、AWT、Tcl/Tk、Qt 等只认该通道的应用均能收到提交文本。
  写入失败或超长时回退旧的逐码元 `WM_IME_CHAR`。
- **组合窗/候选窗贴住真实光标**：`caret_anchor()` 优先向焦点窗口发送
  `WM_IME_REQUEST / IMR_QUERYCHARPOSITION` 查询字符屏幕坐标（`anchor_from_caret=3`），
  未应答再回退 `GetCaretPos()` 与鼠标位置；修复 Firefox 地址栏/搜索栏/页内输入
  组合窗落到 client 原点的问题。
- **6082 实机验收（ReactOS 0.4.16）**：Firefox 页面搜索框、地址栏、顶部搜索栏
  三处 `nihao`+空格均 `你好` 一次上屏且 trace `caret=3`；记事本原生 EDIT 提交
  一次且字节核对为 `nihao` + UTF-8 `你好`；证据见
  `m0/vm/evidence/def030-6082/README.md`。cmd/conime 控制台未激活 IME，未计入通过。

### DEF-028：软键盘「其他」类别单击误选希伯来

- 「其他」类别下拉改为按下只 arm、抬起复核同一格后再弹菜单；单次松开不再被
  菜单当作确认而自动选中末项「希伯来」。6082 实机单击只弹出类别菜单，当前页保持
  「标点」（证据 `m0/vm/evidence/def030-6082/09-softkeyboard-other.png`）。

### DEF-029：GUI 安装器内嵌旧 IME 防回归

- GUI 安装器 payload 以本版 0.2.3 IME/DAT/CLI/词库重新打包；CI release 组装前
  运行 `tools/check_gui_payload.py`，要求内嵌 IME 与本次构建 `.ime` 逐字节一致，
  避免“独立 `.ime` 已更新、安装器仍装旧 IME”再次发生。

## 发布资产（三个构建并列）

| 资产 | 说明 |
|---|---|
| `pipa_v_0.2.3_reactos_gui_i686.exe` | ReactOS 自包含 GUI 安装器（内嵌 0.2.3 IME + dat + 词库 + RoseSymbol 字体） |
| `pipa_v_0.2.3_reactos_cli_i686.zip` | ReactOS CLI bundle：`install-rospinyin.exe` + `rospinyin.ime` + `rospinyin.dat` + `rospinyin-lexicon.dat` |
| `pipa_v_0.2.3_libernt_cli_x64.zip` | LiberNT x64 bundle：`install-rospinyin-x64.exe` + `rospinyin-tip.dll` + dat + 词库（TIP 提交/定位路径不受 DEF-030 影响，随版本重建） |

辅助文件（`rhash.exe` / `LICENSE` / `NOTICE.txt` / `OFL.txt` / `INFO.txt` / `SHA256SUMS.txt`）与三个构建并列发布。

## 安装

1. ReactOS：下载 GUI 安装器双击运行（平台白名单仅放行 ReactOS）；
   Windows 真机请用 CLI bundle 的 `/step1..4`；
2. LiberNT：解压 x64 bundle 运行 `install-rospinyin-x64.exe /tsf`；
3. 装前核对 SHA256（见 `SHA256SUMS.txt`）；旧版存量升级必须覆盖安装。

## 已知限制

- 字体强依赖：`[全]` 模式需文津 P0/P2/P3 三片，不随包分发；
- cmd/conime 控制台在本轮 6082 上未激活控制台 IME，未完成提交回归；
- Qt/GTK/Tcl-Tk 等框架按源码物证纳入标准通道，但本机未装应用，未做抽测；
- 姓名冷僻字可达性为拼音候选深度的固有取舍（见 HANDOVER §3.3）。
