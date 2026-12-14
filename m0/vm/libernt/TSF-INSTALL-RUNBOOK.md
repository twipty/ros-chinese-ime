# RosPinyin 安装步骤（平台分叉版，逐步可验证）

适用：LiberNT amd64 Dec 构建 `0.4.17-amd64-dev 20261209-4b393a4`，干净基线
`snapshots/libernt-amd64-base-4b393a4-font.qcow2`（`start-clone.sh` 默认 `BASE`，
已含 Droid 字体 + 10 家族 FontLink）；ReactOS 主线见文末 §B。
**2026-12-15 实跑留档**（完整命令/输出/哈希/判据）：`T1-INSTALL-BASELINE-20261215.md`。
原则：**一步一个判据，判据不成立就停**，不许"先装完再看"。
路线先由平台决定（依据见 `ROUTE-RECHECK.md`），装错路线后面每一步都白做。

> 注：下文的 8000 端口写法是 6084 共享（`m0/share`）；在 clone（HTTP 8001，`m0/share-clone`）上把
> `8000` 换成 `8001`，并确保 `PKG64\INST.EXE` 是 `de3339…` 的新安装器。

```
S0 判定平台路线 ──► S1 复位基线 ──► S2 通传输 ──► S3 校载荷 ──► S4 安装
                                                                    │
   S9 上屏 ◄── S8 显式激活判定 ◄── S7 默认布局+重启 ◄── S6 加载门 ◄── S5 只读核验
```

| 步骤 | 做什么 | 判据（全部成立才往下走） |
|---|---|---|
| S0 | 读系统版本与 IMM/CTF 开关 | `ver` 为 LiberNT；`cicero=1` → 走 TSF 线 |
| S1 | 复位克隆机 | 桌面出现，`C:\TEST` 不存在 |
| S2 | 打通 HTTP + 取引导脚本 | `wget` 可用，`C:\TEST\GET.BAT` 落地 |
| S3 | 拉载荷并校验 | 4 个文件 SHA-256 与 `MANIFEST.TXT` 全等 |
| S4 | `/tsf` 安装 | 退出码 0，`/status` 四段全"已装" |
| S5 | 只读核验注册与文件 | 5 项全对（含 `00000804` **没有** `Layout Id`） |
| S6 | 平台加载门（本次新增，决定性） | `fLoadFlag=2` 且 `IME|inquire_caps` 全 0 且 `IME|inquire_class class_info=1` |
| S7 | `/tsfdefault` + 重启 | `Preload[1]=00000804`、`Locale=00000804`，重启后桌面回来 |
| S8 | 重启后自动激活判定 | 真 HKL `0x08040804`；`active`/`loaded` 二者取值如实记录 |
| S9 | 显式激活 + 上屏 | `ActivateLanguageProfile hr=S_OK`、`loaded=1`、EDIT 里是「你好」 |

---

## S0 判定平台路线

guest 里：

```bat
ver
reg query "HKLM\SYSTEM\CurrentControlSet\Control\IMM"
```

判据：

- `ver` 输出 `LiberNT ...` → 本文件 §A（TSF/TIP）；
- 若 `DontLoadCTFIME=0x1` 且没有 `base\ctf` 组件 → 只能走 IMM32（§B）。

失败含义：平台认错，后面全错。**不许**在 LiberNT 上用 IMM 包试，`/tsf` 会直接拒绝共存。

## S1 复位到干净基线

宿主：

```bash
bash m0/vm/libernt/start-clone.sh reset
bash m0/vm/libernt/start-clone.sh start
python3 m0/vm/qmp.py --port 6615 status
```

判据：`"running": true`；截图是桌面任务栏，不是引导画面；guest 上 `C:\TEST` 不存在。

失败含义：桌面没起来 = 镜像问题，后面全部不作数，先查 `logs/serial-clone.log`。

## S2 打通传输

guest 前台 cmd 注入一行（宿主生成，guest 只下载执行）：

```bat
md C:\TEST & wget http://10.0.2.2:8001/testbat/get.bat -O C:\TEST\GET.BAT & C:\TEST\GET.BAT
```

判据：`GET.BAT` 打印出 `PKG.BAT / TIP.BAT / STAT.BAT / MANIFEST.TXT`；`C:\TOOLS\WGET.EXE` 在 PATH 里。

失败含义：8001 没起（`start-clone.sh status` 看 HTTP 行）或 guest NAT 不通。

## S3 拉载荷并校验

```bat
C:\TEST\PKG.BAT
```

判据（逐字符比对，不看"下载完成"这句话）：

```bat
rhash -a sha256 C:\TEST\PKG64\INST.EXE
rhash -a sha256 C:\TEST\PKG64\rospinyin-tip.dll
rhash -a sha256 C:\TEST\PKG64\rospinyin.dat
```

与 `C:\TEST\MANIFEST.TXT` 对应行第三列相同；`rospinyin.dat` 必须是 `db0c7bcf…`（v2 指纹）。

失败含义：包与构建不是同一份，后续所有现象都不可信。

## S3.5 字体（中文显示的前置，DEF-018）

不装字体时任何汉字（含 `text=你好` 判据）都只会显示成方块，与输入法无关。

```bat
C:\TEST\PKG\INST.EXE /fontinstall C:\TEST\PKG\DROID.TTF
```

判据（重启后看 `/status`）：

```
droid font    : present (installed by RosPinyin font pack)
droid font reg: present
droid fontlink: present
```

`/fontinstall` 会写 `FontLink\SystemLink` 的 **10 个家族**：除 Tahoma / MS Shell Dlg /
MS Shell Dlg 2 / Microsoft Sans Serif / Segoe UI / Arial 外，还含 `Lucida Sans Unicode`、
`Lucida Console`、`Consolas`、`Courier New`。**少了 `Lucida Console` 就是 cmd 方块**——
conhost 默认 TTF 面是它，没有链接就不会回退到 CJK 面（旧版安装器只有 6 个 UI 家族）。

验证 cmd 中文（不经 IME，绕开 TIP 未激活的问题）：用注入器 `CONIN echo 中文测试`（直写
控制台输入队列），`CONSOLE parent` 回读；或直接抓帧看字形。注意 `TYPE` 在 Dec 构建上
对控制台是假成功（见 `tools/ginject/README.md`）。

## S4 `/tsf` 安装

```bat
C:\TEST\TIP.BAT
```

`/tsf` 依次做四件事，全部由安装器完成，不手工 `reg add`：

1. 复制 `rospinyin-tip.dll` + 两个 dat 到 **原生 System32**（64 位视角）；
2. 建 `Keyboard Layouts\00000804`（只写 `Layout File`/`Layout Text`，**不写 `Layout Id`**）；
3. `regsvr32` 注册 CLSID，并由 DLL 写 `HKLM\SOFTWARE\Microsoft\CTF\TIP\{A45DA680-…}\LanguageProfile\0x00000804\{C0F7AF71-…}`，`Enable=1` 写在 `InstallLayoutOrTip` **之后**；
4. 写 `HKCU\Control Panel\International\User Profile\zh-Hans-CN` 的 `0804:{CLSID}{Profile}=1`。

判据：`[tip] OK`；随后 `/status` 里 `tip.dll / tip.dat / lexicon / layout / profile` 全为已装。

失败含义：`[tip] FAILED` 且前一段 `/status` 显示 IMM 包在 → 先 `UNIN.BAT` 再重来。

## S5 只读核验

```bat
C:\TEST\STAT.BAT
```

| 项 | 期望 |
|---|---|
| `System32\rospinyin-tip.dll` | 与宿主构建同大小（≈3.5 MB），不是 0 |
| `HKCR\CLSID\{A45DA680-5DA9-4F56-BAB7-9477DCDB62A6}\InprocServer32` | 默认值 = 上面的完整路径 |
| `HKLM\SOFTWARE\Microsoft\CTF\TIP\{…}` | 有 `LanguageProfile\0x00000804\{C0F7AF71-7740-40F7-B931-E309A3596618}`；`Enable` 存在且为 1，**或值不存在**（`get_language_profile_enabled` 语义：缺值=启用） |
| `HKCU\...\User Profile\zh-Hans-CN` | 有 `0804:{A45DA680…}{C0F7AF71…}=1`（REG_DWORD） |
| `Keyboard Layouts\00000804` | 有 `Layout File`/`Layout Text`，**没有 `Layout Id`** |

注意 `STAT.BAT` 只打印 `/status` 快照，**不含注册表**；上面四项要用 `reg query` 逐条看：

```bat
reg query "HKLM\SYSTEM\CurrentControlSet\Control\Keyboard Layouts\00000804"
reg query "HKCU\Control Panel\International\User Profile\zh-Hans-CN"
reg query "HKLM\SOFTWARE\Microsoft\CTF\TIP\{A45DA680-5DA9-4F56-BAB7-9477DCDB62A6}\LanguageProfile\0x00000804" /s
reg query "HKCR\CLSID\{A45DA680-5DA9-4F56-BAB7-9477DCDB62A6}\InprocServer32"
```

`Layout Id` 是最容易回来的坑：写了它 `LoadKeyboardLayout("00000804")` 返回 `0xF8040804`（`SPECIAL_MASK`），
msctf 走 special 分支，profile 永远不 active。

## S6 平台加载门（本次新增，决定性）

先只跑探针，不装默认布局：

```bash
QMP_PORT=6615 EVIDENCE_ROOT=$PWD/m0/vm/libernt/evidence/tsf-t0/r3-harness \
  tools/tip-harness/run-on-guest.sh --keys a --id s6-loadgate
```

逐条判据：

| 行 | 期望 | 含义 |
|---|---|---|
| `LAYOUT|thread_hkl` | `plain_load_flag=2` | KL 表里"IME 加载成功"；为 1 则本会话已判死 |
| `IME|load` | `exists=1` 且 `handle` 非空 | 步骤 1 通过 |
| `IME|exports_missing` | 只有可选项（`ImeGetImeMenuItems`） | 步骤 2/3 通过 |
| `IME|CtfImeInquireExW` | 两行（0804/0409）都 `hr=0x0`，且打印六组 caps 原值 | 步骤 4a |
| `IME|inquire_caps` | 两行都 `verdict=ok`（`bad_*=0`） | 步骤 4b：caps 六组未越界 |
| `IME|inquire_class` | 两行都 `class_info=1`、`fits15=1` | 步骤 4c：类名注册且 ≤15 字符 |
| `IME|CtfImeInquireExW` 的 `prop`（0804 行） | **必须含 `IME_PROP_UNICODE=0x00080000`** | 步骤 4d：缺这一位，imm32 会把宽类名当 ANSI 串压成 `"M"`，`inquire_class` 必然 0 |
| `IME|ansi_branch_class`（0804 行） | `kept` 应为完整类名、`class_info=1` | 直接复刻平台分支；`kept=M` 就是缺位的确证 |

任一不成立：**停**，不要重装、不要补键。若失败的是最后两行（0804 的 `prop` 缺
`0x00080000`，实测该镜像为 `0x0003000A`），这**不是平台缺口、也不是安装错**：平台同轮
`0409`（`prop=0x00090000`）能成功加载并出字，说明 TSF 链本身可用；缺位来自镜像里的
`msctfime.ime` 与当前源码不一致（`base/ctf/msctfime/msctfime.cpp:157` 无条件
`|= IME_PROP_UNICODE`）。按 `evidence/tsf-t0/r3-harness/FINDING-msctfime-unicode-bit.md`
替换该组件，重启后从 S6 复测，不要继续往后装。

`fLoadFlag` 一旦写 1，本会话任何安装动作都无法复位，只能重启（新会话重建 KL 表）后重测一次；
但**换组件前重启无效**——属性位不变，首加载仍失败。

## S7 设默认布局、语言，然后重启

```bat
C:\TEST\TIP.BAT def
```

判据：`Preload[1]=00000804`，原列表备份进 `HKCU\SOFTWARE\RosPinyin\Tip`（`PreloadBackup`/`PreloadWritten`）。

`Locale` 现在由 `/tsf`**自动写入**（`install.cpp::ensure_user_locale()`，DEF-016 修复，
2026-12-15）：原值备份进 `HKCU\SOFTWARE\RosPinyin\Tip\LocaleBackup`，`/tsfu` 还原或删除。
本 build `ChangeCurrentLanguage` 是 `E_NOTIMPL`，对象语言只能来自 `GetUserDefaultLCID()`，
所以这条写入是激活的前提，不是可选优化。

判据（只读核对，缺了才手工补）：

```bat
reg query "HKCU\Control Panel\International" /v Locale
```

必须 `REG_SZ 00000804`。缺这一步，S9 的 `ActivateLanguageProfile` 必然返回
`0x80070057`（E_INVALIDARG），且**看起来像注册错**（实际不是）。

然后 `system_reset` 重启，等桌面回来（约 45 s）。重启后第一件事：确认用户语言真的变了——
见 S8 第 0 条。

> 注意：这一步只解决「profile 语言与用户语言不一致」，**不解决、也掩盖不了 S6 的属性位问题**。
> `Locale=0804` 会让 0804 成为登录默认布局，于是登录期第一个加载它的进程就踩同一条 ANSI
> 分支（`r3c-beforeafter` 实测：`before_first_apply_layout` 的 `load_flag` 已是 1）。
> 所以 S6 的 `IME_PROP_UNICODE`/`ansi_branch_class` 两行必须先全绿，再走 S7；否则先换
> `msctfime.ime`，重启复测 S6。
>
> **2026-12-15 更新**：`/tsf` 之所以在 12-15 前会部署补丁桥 `rpmsctf.ime`（并改 `IMM\IME File`），
> 是因为当时的 Oct 基线 `msctfime.ime`（216,576 B）缺 `IME_PROP_UNICODE`（DEF-015）。在 Dec 基线
> `4b393a4` 上系统原件（307,656 B）已带该位，**不再需要桥**：`/tsf` 不部署它，`IMM\IME File` 应始终是
> `msctfime.ime`、`imm package : absent`；`r3m-dec-nihao-space` 实测 `prop=0x000D000A`、`plain_load_flag=2`。
> 只有回退到旧镜像时才需要 §S6 原文里的桥路径。

## S8 重启后自动激活判定

```bash
QMP_PORT=6615 EVIDENCE_ROOT=$PWD/m0/vm/libernt/evidence/tsf-t0/r3-harness \
  tools/tip-harness/run-on-guest.sh --keys a --id s8-auto
```

记录四条，不做取舍：

0. `ACT|locales user=0x0804`（**前置门**；仍是 0x0409 说明 S7 的 Locale 没生效，停）；
1. `HKL|GetKeyboardLayout` = `0x08040804`（真布局，不是 `0xF8…`）；
2. `TSF|profile_count` = `total=1 rospinyin=1`，`active=` 如实记录；
3. `MODULE|rospinyin-tip.dll|loaded=` 与 `IMM32|ImmGetContext conv/sentence` 如实记录。

`conv=0x1 sentence=0x8` = msctfime 接管了上下文；`conv=0 sentence=0` = 没接管（与 S6 第 1 条同因）。
2026-12-14 实测：`active=0`、`loaded=0`、`conv=0` —— 平台不会自己激活。

## S9 显式激活 + 上屏

```bash
QMP_PORT=6615 EVIDENCE_ROOT=$PWD/m0/vm/libernt/evidence/tsf-t0/r3-harness \
  tools/tip-harness/run-on-guest.sh --activate --keys "n,i,h,a,o,space" --id s9-nihao
```

判据：`ACT|locales user=0x0804` → `ThreadMgr_Activate hr=S_OK` → `ActivateLanguageProfile hr=S_OK` →
`dll loaded=1` → `ime_msgs>=1`、`result_strs>=1`，EDIT 文本为「你好」。

失败含义（2026-12-15 实测，两条互不相同的缺陷）：

- `ActivateLanguageProfile hr=0x80070057` + `loaded=0`：用户语言不是 0804（DEF-016，回 S7 补 Locale），**不是**注册错。
- `loaded=1` 但 `ime_msgs=0`、`TEXT|after_key` 逐键 ASCII：TIP 被实例化但键事件没路由到它（DEF-017），
  查 `TSF|GetFocus` 与 `CreateContext ec=` 两行，和 `evidence/tsf-t0/t1-harness/t1-FINAL-nihao-20261214/` 对照。

---

## §B ReactOS 主线（IMM32 路线，判据不同）

1. 安装必须走 `ImmInstallIMEW`（`/step2`），得到 `E0xx0804` 形式的 `IME_HKL`；
   手写 `Keyboard Layouts\00000804` 无效（`Imm32InquireIme` 直接 FALSE）。
2. 前置硬约束（源码）：15 个必需导出齐全；`ImeInquire` 报告的 UI 类名 **≤15 字符**且由本模块注册；
   caps 六组合法。类名超长会被 `StringCchCopyW` 截断 → `GetClassInfoW` 失败 → `fLoadFlag=1`。
3. 判据：`ImmIsIME(hkl)=TRUE` 且 `fLoadFlag=2`；`ImeToAsciiEx` 被调用；上屏走 `WM_IME_CHAR`/`TRANSMESSAGE`。

## 附：卸载与复位

```bat
C:\TEST\UNIN.BAT
```

`/tsfu` 按 `PreloadBackup` 还原 Preload、删 CLSID/profile/User Profile 项与布局键（连同 `LocaleBackup` 还原 Locale）。
然后 `start-clone.sh reset` 丢弃差分盘，回到 `$BASE`（默认 `snapshots/libernt-amd64-base-4b393a4-font.qcow2`）。

要直接从「TIP 已装好并验收」的状态起（T1 安装基线），用
`BASE=$PWD/m0/vm/libernt/snapshots/libernt-amd64-4b393a4-font-tip.qcow2 bash start-clone.sh reset`（再 `start`）。

---

## §C T5 可见性验收：工具条与托盘图标（2026-12-15，DEF-020）

在 T1 基线克隆机上（已装 TIP、0804 激活、能打「你好」）：

1. 打开一个 cmd：右下角应立即出现 7 图标浮动工具条（玫瑰/月牙/标点/快全/整句/齿轮/键盘），
   位置随任务栏高度贴在任务区右上（任务栏变高时 y 会变，点击前先截图确认）。
2. 点任务栏 `^` 溢出区：应有玫瑰图标，悬停提示「RosPinyin 拼音输入法」；左键点击切换中/英，
   工具条首图标同步玫瑰↔A。
3. 工具条依次点 Width（月牙↔满月）、Glyph（快/全）、齿轮（弹「RosPinyin 设置」，取消可关）、
   Keyboard（弹软键盘，「标点」页 12 标签完整；标题若带「符号字体缺失」说明该机未装 RoseSymbol）。
4. 输入验证：中文态 `nihao`+空格 → 上屏「你好」。
5. 判定/证据格式、截图与已知限制见 `../m0/vm/libernt/evidence/tsf-t2/toolbar-tray-20261215/README.md`。

注意：用 QMP `--inject type` 做上述操作前必须 `--inject key shift` 切英文（中文态会把字母组词）；
若在本会话点过 Width/标点把状态切成全角，英文态打出的 ASCII 也会是全角，脚本会失败——请另开新 cmd
（新会话默认半角）。QMP 空格键名是 `spc`。替换正在加载的 TIP DLL 需 `move` 旧文件再 `copy` 新文件并
重开 cmd。
