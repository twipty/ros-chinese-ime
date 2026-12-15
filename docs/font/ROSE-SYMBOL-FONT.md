# RoseSymbol：软键盘符号字体的交付链

> 状态：**代码与发行链已落地（2026-12-06）；2026-12-15 干净克隆机实机复验通过**
> （含纵向度量修正后的键面可读性与 CLI `/tsf` 自动安装）。
> 本文只描述 M6 软键盘键面符号字体的分发问题。全角/扩展区汉字字体
> （文津明朝、Droid Sans Fallback）是另一条线，见本目录其余文档。

## 1. 问题

U6 把 `RoseSymbol` 设为软键盘键面字体的首选（`ui_window.cpp` 的
`kFontFaces` 首位，并用 `GetTextFaceW` 校验真实解析）。该字体覆盖 25 页
键面的 1168 个唯一码点（卢恩、音标、纸牌、麻将、音乐、希腊、希伯来等）。

但这个字体此前**只在测试 VM 里手工安装过**：

- 本体在 `m0/share/RoseSymbol.ttf`（216 KB），`.gitignore` 明确排除 `*.ttf`；
- 生成用的合并/子集化脚本未入仓，不可复现；
- 两个 release 的资产清单不含字体，`NOTICE.txt §6` 写着"不打包任何字体"；
- 6080/6081/6082 的验收截图全部来自 `curl` 下载 → `copy` 到 `Fonts\` →
  `reg add HKLM\...\Fonts` **之后**的 guest。

因此真实用户安装 `install-rospinyin-gui.exe` / `setup-rosxingma.exe` 后，
系统里没有这个字体，GDI 回落到 `Droid Sans Fallback`， exotic 键面渲染为
空白或方框。**这是交付链断裂，不是渲染 bug**：点击上屏走 `WM_CHAR`，与字体
无关，功能仍可用，只是看不见。

## 2. 为什么旧评估的否决理由不再成立

`FONT-BUNDLING-ASSESSMENT.md`（2026-11-18）否决"随包字体"的主要依据是
**16 MB 全量 Noto Sans CJK OTF**（占发行包约 90%、CORE-12748 的
"too large and bad in metrics"），以及 OFL 合规与写注册表红线。

RoseSymbol 与它是两个问题：

| 维度 | 旧评估对象 | RoseSymbol |
| --- | --- | --- |
| 体积 | 16 MB（TTC 109 MB） | **216 KB** |
| 内容 | 全量 CJK，供候选窗/组合窗 | 1168 个键面符号码点的精确子集 |
| 用途 | 改变候选过滤集 | 只影响键面显示，不改输入法数据 |
| ReactOS 渲染 | OTF/CFF，metrics 未知 | TrueType glyf，**6082 实机已验证 1168/1168** |

许可路径评估文档已论证可行：SIL OFL 1.1 允许随软件捆绑，只需随附许可全文
与版权声明、作为独立授权单元、不单独售卖、名字避开保留字体名 `'Source'`。
`RoseSymbol` 满足全部条件。写注册表的顾虑由"复用现有 Droid 可选字体包的
ownership 机制"解决：只删自己装的，绝不覆盖或删除系统已有字体。

## 3. 落地方案（A：随包 + 安装器自动注册）

### 3.1 字体字节入仓为**文本**，不是二进制

`tools/fonts/build_rose_symbol.py --encode` 生成
`framework/include/imfw/generated/rose_symbol_font_data.hpp`（221,504 字节
以 C++ 数组文本编码，约 1.4 MB）。这与 `payload_base64.hpp`、
`lexicon` 载荷头是同一种做法：**仓库不放二进制，CI 构建时不需要联网下载**。

脚本同时记录 13 个上游 Noto 字体的逐文件 SHA-256（`--reproduce` 校验），
以及产出字体的 pinned size / SHA-256（`--check`）：

```
size    221504
sha256  3c5047061e82dfceb0c6f6a7822bcc1495944c11cf8d5b82e0a22bb462041756
family  RoseSymbol
cmap    1172 code points（覆盖 1168 个键面码点）
```

**2026-12-15 纵向度量修正**：U6 合并产物沿用了 NotoSansMath 的
`OS/2.usWinAscent/usWinDescent = 3105/2550`（hhea 1480/-738），而 GDI 的
`CreateFontW(正 lfHeight)` 把 lfHeight 映射到 winAscent+winDescent 的单元上，
于是 16 px 字号下字形只有约 1/3 大——装好 `ROSESYM.TTF` 后软键盘键面反而
变成小点（此前缺字体回退 Droid Sans Fallback 时反而可读）。`build_rose_symbol.py`
现对所有输入先过 `remediate()`：若字节仍是旧 U6 pin（`bbb6c119…21618`）则用
fontTools `recalcTimestamp=False` 只改写四个纵向度量字段（其余表与全部轮廓
逐字节不变，幂等、确定性），再按新 pin 校验/编码：

```
hhea.ascent / descent / lineGap          1069 / -293 / 0
OS/2.sTypoAscender / Descender / LineGap 1069 / -293 / 0
OS/2.usWinAscent / usWinDescent          1069 / 293
```

新单元 1362/1000 与 Droid Sans Fallback 的 335/256 接近：16 px 下
TEXTMETRIC asc=13 desc=3，与 Droid 一致，实测样例墨迹宽 84 px（Droid 78 px）
——键面文字恢复可读。13 个上游源字体的原始合并脚本未入仓（仅 `--reproduce`
校验其逐文件 SHA-256），故该修正以"对 U6 产物的确定性变换"形式记录。

上游版权行与 OFL 全文见 `OFL.txt` 与 `NOTICE.txt §6.2`；字体是**独立 OFL
授权单元**，不并入项目 MIT 代码单元。

### 3.2 为什么安装逻辑在 GUI 而不是 CLI

> 2026-12-15 补记：以下解释的是「字体字节为何由 GUI 链接」的历史原因；CLI 的
> `/tsf`、`/tsfdefault` 随后也集成了字体安装（`install.cpp::install_tip_font()`
> 调用同一个 `rose::install()`，`/tsfu` 调 `remove_tip_font()`），见 §3.5。
> 两条路径共享同一 `rose_symbol_install.hpp` 与同一 ownership 规则。

两个 GUI 的架构注释都写明"注册表写入走 CLI"。但拼音线的
`tools/install-rospinyin/payload_base64.hpp` 是 **28.9 MB 入库快照**，其中
内嵌的 `install-rospinyin.exe` 是提交时手工生成的旧构建产物（CI 不重建它）。
若把字体步骤加进 `install.cpp` 而不重生成该快照，发布出去的 GUI 仍在跑旧
CLI，改动不会生效；重生成则要与 CI 的 MinGW 构建逐字节一致，风险高。

**GUI 自身不在任何 RCDATA 载荷里，CI 每次打 tag 都重新编译它。** 因此字体
安装放在 `tools/shared/rose_symbol_install.hpp`（两条 GUI 共用的 header-only
适配器），由 `do_install()` / `do_uninstall()` 调用：

- 安装：把内嵌字节写为 `%SystemRoot%\Fonts\ROSESYM.TTF`，写
  `HKLM\...\Fonts` 的 `RoseSymbol (TrueType)` 值，写 HKCU ownership 标记；
- **不调用** `AddFontResource` / `WM_FONTCHANGE`：安装器本来就要求重启，
  GDI 在重启后加载新字体，避开 ReactOS 未验证 API；
- 字体安装失败**不阻断** IME 安装，只在完成弹窗给出可见警告（功能不受影响）；
- 卸载（2026-12-12 起由 **CLI** 负责，见 3.4）：`/u` 在删除 HKCU 安装键
  **之前**捕获 ownership 快照，再按 `should_remove()` 判定——只删 `Owned`，
  `System`（预先存在）一律保留，与 Droid 可选包同一规则。删除动作逐步检查
  返回值；字体被 GDI 占用时用 `MOVEFILE_DELAY_UNTIL_REBOOT` 登记重启删除，
  并明确提示"重启后移除"，不再静默残留。

### 3.4 卸载为何下沉到 CLI，以及 payload 快照怎么重打（DEF-011）

原先把清理放在 GUI：GUI 先跑 CLI `/u`，**之后**才读 ownership 标记。但标记
就存在 CLI 会删掉的 `HKCU\SOFTWARE\RosPinyin\Install`（形码为
`HKCU\SOFTWARE\RosXingMa`），于是标记总是先没，字体被判成 `System`，
清理被静默跳过。修复要点：

- 清理实现移到 `tools/shared/rose_symbol_cleanup.hpp`——它只依赖字体
  **元数据**（文件名、注册表值名、Owned 值名），**不引用 221 KB 字形数据**，
  因此 CLI 可以自由使用；`rose_symbol_install.hpp` 只保留安装侧。
- CLI 的 `/u` 在删键前 `rose::owned(key)` 采样，再把快照传
  `uninstall(snapshot, key, detail)`；GUI 不再重复清理。
- **payload 重打**：`payload_base64.hpp` 内嵌 CLI 是入库快照，改 `install.cpp`
  后必须重打才会生效。重打采用"外科式"：把现有 header 的 IME/DAT/LEX 原样
  解出复用，只替换 CLI，按 `pack_payload.py` 输入重新生成；随后做 round-trip
  校验（IME/DAT 压缩字节前后一致、内嵌 CLI 哈希 == 新构建）。
- **注意**：`m0/share/rospinyin.ime`（927,966 B）与 header 内嵌 IME
  （1,152,388 B）不是同一个二进制，**不要**用 `pack_payload.py` 默认参数
  重打，否则会把 IME 降级；必须显式传 `--ime/--dat/--lex`。

### 3.3 release 资产

两条 release job 用 `--emit-ttf` 从入仓文本头还原出独立的
`RoseSymbol.ttf`，连同 `OFL.txt` 一起写入 `SHA256SUMS.txt`。这样离线用户、
只下 CLI 的用户、以及需要逐字节核验的审计方都能拿到同一份字体。

### 3.5 CLI `/tsf` / `/tsfdefault` / `/tsfu` 集成（2026-12-15）

LiberNT 的 TIP 由 CLI 安装（没有 GUI shell 负责字体），因此：

- `/tsf` 与 `/tsfdefault` 在 `install_tip()` 末尾调用 `install_tip_font()`：
  字体缺失或为**自有副本（Owned）**时调用 `rose::install(kPinyinInstallKey)` 写出/刷新
  `ROSESYM.TTF`，并打印 `bundled RoseSymbol soft-keyboard font installed (ROSESYM.TTF);
  reboot to render key faces`；自有副本被 GDI 占用（软键盘已打开）时先写
  `ROSESYM.NEW`，用 `MoveFileExW(..., MOVEFILE_REPLACE_EXISTING |
  MOVEFILE_DELAY_UNTIL_REBOOT)` 登记重启替换。预先存在的系统字体
  （`FontState::System`）保持 `already present; left untouched`，绝不覆盖。
- `/tsfu` 在删除安装键 / state 之前先采样 `rose::owned(kPinyinInstallKey)`，
  再调用 `remove_tip_font(rose_owned)`；只丢弃自己拥有的字体，已有系统字体保留。
- 实机（2026-12-15，clone QMP 6615，干净 Dec 基线 `4b393a4-font`）：
  `/tsf` 安装新字体 → `rhash` 回读 `C:\Windows\Fonts\ROSESYM.TTF`
  `221,504 B`、`sha256=3c5047061e82dfceb0c6f6a7822bcc1495944c11cf8d5b82e0a22bb462041756`
  （与仓内 pin 一致）；重启后软键盘标点/注音/数学页键面文字正常可读；设置框
  全控件可读并可「确定」关闭。追加验证（`verify-final-20261215/README.md`）：
  软键盘打开时对 Owned 字体再次 `/tsf` 会登记 `ROSESYM.NEW -> ROSESYM.TTF` 重启替换，
  重启后 `.NEW` 与 Pending 值消失，仅剩新 `ROSESYM.TTF`；`/tsfu` 在 TIP 激活中登记
  `rospinyin-tip.dll` 与 `ROSESYM.TTF` 重启删除，重启后 System32/Fonts 均无残留
  （保留 200 B 用户设置 `rospinyin-settings.dat`）。证据
  `m0/vm/libernt/evidence/def020-cleanup-20261215/verify-final-20261215/`。

## 4. 门禁

`tools/check_m1.py` 有一条 `M6 字体交付链` 断言，把整条链钉死：

`OFL.txt` 存在且含许可全文、`NOTICE.txt` 声明独立授权单元、生成脚本含
pinned 源哈希与 `--emit-ttf`、生成头含字节数组、两个 GUI 都调用
install/uninstall、两条 CI job 都产出字体资产、`*.ttf` 仍在 gitignore。

`tests/installer_logic_test.cpp::test_rose_symbol_font()` 在宿主侧验证
size/SHA-256/family/file name 常量，以及卸载对称性三态。

## 5. 已知边界（下次 VM 会话要做的）

- ~~**干净 guest 实机复验未做**~~ 安装侧已验（2026-12-12，6080 克隆盘，报告
  `m0/vm/evidence/font-install/REPORT.md`）：干净起点 → 安装 → 文件 221,504 B、
  SHA-256 与源一致、HKLM 值 + Owned 写入。**卸载侧已验**（2026-12-12 同日晚，
  全新克隆盘 + 修复后包，报告 `m0/vm/evidence/font-def011/REPORT.md`）：
  `ROSESYM.TTF`、HKLM `RoseSymbol (TrueType)`、Owned 三项在卸载后全部清除，
  再重启不复活；系统原有字体不受影响。**未验**：文件被 GDI 占用时的
  `DeferredToReboot` 路径（ReactOS 上直接删除成功，未能触发）。
- 采用"写文件 + 注册表 + 重启生效"，未验证 `AddFontResource` 的即时生效
  路径。若 product 要求"装完不重启立即可见"，需要另做 ReactOS API 探针。
- 生成脚本的 `--reproduce` 只校验 13 个源字体的 SHA-256，**不包含从上游
  URL 下载**（与 `mkdat/fetch_data.py` 的模式不同）。上游 URL 与逐字体
  SHA-256 已在脚本常量与 `NOTICE.txt` 中留痕；若要完全从零重建，需按这些
  哈希取得对应版本的 Noto 字体后重跑合并/子集化配方。
- `pipa-v0.2.1` / `rubus-v0.2.1` 已发布且**不含字体资产**（owner 裁决存量
  版本暂不处理）。下一版发版时这两条 release notes 的"本 release 不包含
  字体"口径须改写。
