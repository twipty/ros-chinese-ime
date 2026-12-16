# RosPinyin v0.2.2「玫」— 正式版

> 发布日期：2026-12-16 · 源码 tag：`pipa-v0.2.2` · 许可：MIT（IME/安装器）+ OFL 1.1（RoseSymbol 字体）

## 本版新增与修复

### 工具栏图标全新重绘（ArtCraft 矢量）

- 13 个工具栏图标全部以矢量源重绘（`docs/icos/ui-icons/artcraft`），
  直出 18/36/54/72/144/288 px 六档位图，替换旧位图资源；
- ReactOS IME 与 LiberNT TIP **两条构建共享同一份新光栅**：本版随 CI 重建，
  两个平台的工具栏图标一并替换为矢量重绘版；
- 托盘通知区图标保持品牌玫瑰徽章（v0.2.0 落地版）。

### 软键盘字体集成进 GUI 安装器

- RoseSymbol 键面字体（1.39 MB，OFL 1.1）由 GUI 安装器自动注册：
  首次安装写入 `%SystemRoot%\Fonts\ROSESYM.TTF` + 注册表，重启后软键盘
  「卢恩/音标/纸牌」等符号键面直接可用；
- 卸载时按所有权标记清理（占用中的字体留待重启替换），不碰用户手工装入的
  同名字体（DEF-011 修复后的规则）；
- CLI 安装器 `/tsf` 系列命令同步具备安装/卸载能力。

### LiberNT x64 线（TSF/TIP）补齐

- TIP 浮动工具条与托盘图标落地（DEF-020）：前台唯一自画 + 350 ms 看门狗；
- Win11 品牌图标入注册（`LanguageProfile IconFile`），输入指示器显示品牌图标；
- 真 Win11 工具条判定修复（DEF-024）：同进程 live 线程放行、TSF 焦点信号、
  拒绝 shell 桌面；
- TIP 设置框与字体度量清扫（DEF-025/026/027）；T2 反向互斥/选字/翻页闭环。

### 兼容性实测（M7，6082 stable 0.4.16）

- 记事本 C0 / cmd 控制台 C0（conime 通路实测可用）/ 写字板 C1——
  退出判据三场景结论明确；
- 文件对话框、写字板组合框、旧版 Firefox 52.9 ESR（安装/启动/渲染全通）
  实测记录，证据见 `m0/vm/evidence/compat/`。

## 发布资产（三个构建并列）

| 资产 | 说明 |
|---|---|
| `pipa_v_0.2.2_reactos_gui_i686.exe` | ReactOS 自包含 GUI 安装器（双击安装/卸载；内嵌 IME + dat + 词库 + RoseSymbol 字体） |
| `pipa_v_0.2.2_reactos_cli_i686.zip` | ReactOS CLI bundle：`install-rospinyin.exe` + `rospinyin.ime` + `rospinyin.dat` + `rospinyin-lexicon.dat` |
| `pipa_v_0.2.2_libernt_cli_x64.zip` | LiberNT x64 bundle：`install-rospinyin-x64.exe` + `rospinyin-tip.dll` + dat + 词库 |

辅助文件（`rhash.exe` / `LICENSE` / `NOTICE.txt` / `OFL.txt` / `INFO.txt` / `SHA256SUMS.txt`）与三个构建并列发布。

## 安装

1. ReactOS：下载 GUI 安装器双击运行（平台白名单仅放行 ReactOS）；
   Windows 真机请用 CLI bundle 的 `/step1..4`；
2. LiberNT：解压 x64 bundle 运行 `install-rospinyin-x64.exe /tsf`；
3. 装前核对 SHA256（见 `SHA256SUMS.txt`）；旧版存量升级必须覆盖安装。

## 已知限制

- 字体强依赖：`[全]` 模式需文津 P0/P2/P3 三片（nightly 另需 Droid 字体包），不随包分发；
- 6081 nightly 交叉验证、Firefox 页内输入字节级回读留待 VNC 复核（`COMPATIBILITY-TEST-PLAN.md`）；
- 姓名冷僻字可达性为拼音候选深度的固有取舍（见 HANDOVER §3.3）。
