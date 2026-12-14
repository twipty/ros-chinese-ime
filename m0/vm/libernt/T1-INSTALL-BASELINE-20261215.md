# T1 安装基线（2026-12-15，Dec 构建 `4b393a4`）

> 本文是 **T1 在干净 Dec 基线上的完整安装过程留档**，也是后续 R3/T2 交付与回归的对照基线。
> 一句话：从 `libernt-amd64-base-4b393a4-font.qcow2` 起，按 `TSF-INSTALL-RUNBOOK.md` 走完
> `/tsf` → `/tsfdefault` → 重启 → 判定，得到 `libernt-amd64-4b393a4-font-tip.qcow2`；
> 全程 `plain_load_flag=2`（不翻 1），`prop=0x000D000A`，无显式 `ACT` 即 `ours=1`，
> 实机 `nihao`+空格 上屏「你好」。
>
> 操作手册（判据、失败含义）：`TSF-INSTALL-RUNBOOK.md`；
> 分叉成因：`evidence/tsf-t0/r3-harness/FINDING-t1-success-why.md`；
> 安装轮证据：`evidence/tsf-t0/r3-harness/r3m-dec-nihao-space/`、
> `evidence/ginject-clone/{tsf-install-20261215,tsf-def-20261215,font-cmd-20261215}/`。

---

## 0. 资产与指纹

### 0.1 快照（均为 `qemu-img convert -O qcow2 -c` 压平、`qemu-img check` 无错）

| 快照 `m0/vm/libernt/snapshots/` | 大小 (B) | SHA-256 | 内容 / 用途 |
|---|---:|---|---|
| `libernt-amd64-base-4b393a4.qcow2` | 565,341,696 | `0702f47efbbdf334ccc2937ece9f831024f49cb65be4f6608e3abb73393fac9b` | Dec artifact 原始 qcow2 + `C:\TOOLS\{WGET,RHASH}` + PATH 含 `C:\TOOLS`；**未装字体、未装 TIP** |
| `libernt-amd64-base-4b393a4-font.qcow2` | 571,043,328 | `a3245ea6758fc515e38c6715099ea5195400a49c042733ba4cba7238d49fb6a1` | 上一行 + Droid Sans Fallback（3,081,908 B）+ FontLink `SystemLink` **10 个家族**；`start-clone.sh` 默认 `BASE`；`C:\TEST\PKG\{DROID.TTF,INST.EXE}`、`C:\TEST\cjk.txt` |
| `libernt-amd64-4b393a4-font-tip.qcow2` | 582,184,448 | `6e91353b98478e0956a60ce97d7b738e2d3be107d21f987592692f11b59c888a` | **本次留档**：上一行 + `/tsf` + `/tsfdefault` + 重启后状态（TIP 已装、默认 0804、实测出「你好」）；详见同名 `.ver.txt` |

每个快照旁有同名 `.ver.txt`（来源、构建串、状态、验收、恢复命令）。

### 0.2 构建来源（宿主）

| 项 | 值 |
|---|---|
| 上游构建 | GitHub Actions run `48298563858` → artifact `16282652759`（`LiberNT-img-clang-amd64-4b393a48998.zip`，526,174,903 B，sha256 `16fc71806b82b0294fe18a6d703acac203b65f0f29a28fd4d18fdf95d2b04dba`） |
| 包内 raw | `LiberNT.img` 1,610,612,736 B（2026-12-09 12:21）→ `qemu-img convert -O qcow2 -c` |
| 构建串 | `0.4.17-amd64-dev 20261209-4b393a4`；水印 `master-4b393a4.amd64-clang.1112-091225` |
| `System32\msctfime.ime` | **307,656 B**（Dec 原件，含 `IME_PROP_UNICODE`；无 `rpmsctf.ime` 补丁桥） |

### 0.3 安装载荷（`m0/share-clone/pkg/`，guest 从 `http://10.0.2.2:8001/pkg/` 取）

| 文件 | 大小 (B) | SHA-256 | 说明 |
|---|---:|---|---|
| `INST64.EXE` | 2,933,502 | `de33396916d2dbb1077c1950afed161776f63bcf03ab329be9c8b5bb8dcd089c` | 含 `/tsf`、`/tsfdefault`、`/tsfu`、`/fontinstall`、`ensure_user_locale`、`droid_font.hpp` 10 家族 |
| `rospinyin-tip.dll` | 3,550,116 | `732aca94b1cd2e3364677970a9d6006cbf4ac3d7c8d57434dc6e5aa6ad755da0` | PE32+ x86-64 TIP（`e648fe4` 构建） |
| `rospinyin.dat` | 1,080,224 | `db0c7bcffc42345935a50e59c4046765b6e0766ead4e20c7be6a115785163eba` | 数据格式 v2 指纹 `db0c7bcf…` |
| `rospinyin-lexicon.dat` | 6,530,601 | `a89ec5e500c47c121687e9789fade9b8187c1ec2b69d25d5e82f1a680cfc1c6a` | 词组库（单独分发） |
| `DROID.TTF` | 3,081,908 | `82a74d0ef369ec7979172023cfff87f04f0a617a2871c39ef6aeb0f399c5cdaf` | 字体包 |
| `rospinyin.ime` / `INST32.EXE` | 1,238,238 / 962,265 | `55abb716…` / `59c5bdfb…` | IMM32 线（本次未用） |

---

## 1. 环境与端口（clone，绝不碰 6084）

| 服务 | 值 |
|---|---|
| 启动 | `bash m0/vm/libernt/start-clone.sh [start|status|stop|reset]`；默认 `BASE=snapshots/libernt-amd64-base-4b393a4-font.qcow2` |
| QMP | `127.0.0.1:6615`（`m0/vm/qmp.py --port 6615`，注入需 `--inject`） |
| VNC / noVNC | `127.0.0.1:5906` / `0.0.0.0:6085` |
| HTTP（clone 专属） | `0.0.0.0:8001`，根 `m0/share-clone/`（guest 视角 `http://10.0.2.2:8001/`） |
| HTTP（6084 共享） | `0.0.0.0:8000`，根 `m0/share/`——**旧安装器 5977e9…、带 rpmsctf.ime，clone 不要用它** |
| FTP 回传 | `127.0.0.1:2121`，根 `m0/vm/uploads/`（harness 日志回传） |
| ginject | `bash tools/ginject/deploy-on-guest.sh --qmp-port 6615 --http-port 8001 --share "$PWD/m0/share-clone" --evidence-root "$PWD/m0/vm/libernt/evidence/ginject-clone" --port 6624 --gap 1 --id <id> --command "CONIN ..."` |

---

## 2. 安装前基线（`libernt-amd64-base-4b393a4-font.qcow2`）

```
ver                  : LiberNT [Version 0.4.17-amd64-dev 20261209-4b393a4]
droid font           : present (installed by RosPinyin font pack)
droid font reg       : present
droid fontlink       : present          # 10/10 家族（含 Lucida Console / Consolas / Courier New）
user locale          : 00000409
IMM\IME File         : msctfime.ime     # 系统原件 307,656 B；无 rpmsctf.ime
Preload              : 1=00000409（原样）
C:\TEST              : PKG\{DROID.TTF, INST.EXE}、cjk.txt（其余测试脚本尚未下发）
```

---

## 3. 完整安装过程（实际执行记录，2026-12-15 02:36–03:52）

### S1 复位到字体基线并启动

```bash
export BASE=$PWD/m0/vm/libernt/snapshots/libernt-amd64-base-4b393a4-font.qcow2
bash m0/vm/libernt/start-clone.sh reset && bash m0/vm/libernt/start-clone.sh start
python3 m0/vm/qmp.py --port 6615 status            # {"running": true}
```

判据/实测：约 45 s 后桌面出现（1280×800，水印 `master-4b393a4.amd64-clang.1112-091225`）；
`wget`/`rhash` 已在 PATH（`C:\TOOLS`）。✅

> 打开 cmd：桌面无快捷方式，QMP `meta_l r` 开 Run 框，再按一次 `Shift` 切英文后 `type "cmd"` 回车。
> `Shift` 是 TIP 的中英切换键：每按一次翻转当前线程的输入态，**不要在 Run 框和 cmd 里重复乱按**。

### S2 下发测试工具链与载荷（实际路径）

guest 前台 cmd（经 ginject `CONIN`，记录 `evidence/ginject-clone/tsf-getpkg-20261215/`）：

```bat
d:\wget.exe http://10.0.2.2:8000/testbat/get.bat -O C:\TEST\GET.BAT
C:\TEST\GET.BAT
C:\TEST\PKG.BAT
```

- `GET.BAT` 落地 `C:\TEST\{GET,PKG,INST,TIP,UPG,UNIN,STAT,FONT,EVID}.BAT`、`MANIFEST.TXT`、`README.MD`。
- `PKG.BAT` 拉 `PKG\`（IMM32 套 + 字体）与 `PKG64\`（TIP 套）。
- **注意（实际踩过的坑）**：`GET.BAT`/`PKG.BAT` 当时从 8000 取，`m0/share/pkg/INST64.EXE` 是旧版 `5977e9…` 且
  `m0/share/pkg` 还带 `rpmsctf.ime`（Oct 时代补丁桥）。所以追加一步用 8001 的新安装器覆盖并核对：

```bat
d:\wget.exe http://10.0.2.2:8001/pkg/INST64.EXE -O C:\TEST\PKG64\INST.EXE
rhash C:\TEST\PKG64\INST.EXE
```

`rhash` 实测 = `de33396916d2dbb1077c1950afed161776f63bcf03ab329be9c8b5bb8dcd089c`
（证据 `evidence/ginject-clone/tsf-inst-upload-20261215/`、`tsf-rhash-20261215/`）。✅

> **复现时的规范路径**（已把 `m0/share-clone/testbat/*.bat` 与 `README.md` 的 `8000` 改成 `8001`，
> 见 §5 的「已归一化」记录）：整个 S2 只从 8001 拉，`C:\TEST\PKG64\INST.EXE` 天然就是 `de3339…`。

### S3 载荷校验

`C:\TEST\PKG64\` 四个文件 SHA-256 必须等于 §0.3 与 `C:\TEST\MANIFEST.TXT`：

| 文件 | guest `rhash` | 宿主 `sha256sum` |
|---|---|---|
| `INST.EXE`（= `INST64.EXE`） | `de3339…089c` | 同 |
| `rospinyin-tip.dll` | `732aca94…5da0` | 同 |
| `rospinyin.dat` | `db0c7bcf…3eba` | 同 |
| `rospinyin-lexicon.dat` | `a89ec5e5…1c6a` | 同 |

### S4 `/tsf` 安装

```bat
C:\TEST\TIP.BAT
```

（`TIP.BAT` = 先 `PKG64\INST.EXE /status`，再 `/tsf`，再 `/status`；输出末尾 `[tip] OK`。）

实测 `/status`（`evidence/tsf-t0/r3-harness/r3m-dec-nihao-space/03-tsf-install-status.png`）：

```
rospinyin.dat : present (1080224 bytes)
rospinyin-lexicon.dat : present (6530601 bytes)
lexicon sha : a89ec5e500c47c121687e9789fade9b8187c1ec2b69d25d5e82f1a680cfc1c6a (OK)
droid font : present (installed by RosPinyin font pack)
droid font reg: present
droid fontlink: present
--- LiberNT TIP ---
tip dll : present (3550116 bytes)
tip CLSID : registered
layout 00000804: present (system)
preload[1] : 00000409
imm package : absent
user locale : 00000804
IMM\IME File : msctfime.ime
```

（`ensure_user_locale()` 在 `/tsf` 阶段已写 `Locale=00000804`；`preload[1]` 仍是 00000409，留到 S5。）

### S5 设默认布局（`/tsfdefault`）

```bat
C:\TEST\TIP.BAT def
```

实测：`HKCU\Keyboard Layout\Preload` 写 `1=00000804`（原 `00000409` 备份到 `HKCU\SOFTWARE\RosPinyin\Tip\PreloadBackup` /
`PreloadWritten`）；`HKCU\Control Panel\International\Locale = 00000804`（原值备份 `LocaleBackup`）。
证据 `evidence/ginject-clone/tsf-def-20261215/`。✅

### S6 重启

`system_reset`（或 QMP `system_reset`），等约 45 s 回到桌面。重启后不得再手动碰 `Locale`/`Preload`——
`/tsf` 自己写完了，重启后 `ACT|locales user=0x0804` 由 harness 复核。

### S7 判定（harness，经 ginject `CONIN`）

> 不要用 `tools/tip-harness/run-on-guest.sh` 直接打这台已激活 TIP 的 clone：它用 QMP `type` 注 ASCII 命令行，
> 0804 + 中文态下字母会被 TIP 吃成中文（本轮首次尝试即因此超时）。改走 ginject `CONIN`：

宿主准备 `m0/share-clone/rpth.bat`（与 `run-on-guest.sh` 生成的等价，只是 URL 指向 8001）：

```bat
@echo off
C:
cd \
del HARNESS.LOG >nul 2>&1
del HARNESS.JSN >nul 2>&1
D:\WGET.EXE http://10.0.2.2:8001/rpth.exe -O C:\RPTH.EXE
D:\WGET.EXE http://10.0.2.2:8001/up.txt -O C:\UP.TXT
start C:\RPTH.EXE --log HARNESS.LOG --json HARNESS.JSN --keys "n,i,h,a,o,space"
:rpth_wait
if exist HARNESS.JSN goto rpth_up
ping -n 2 127.0.0.1 >nul
goto rpth_wait
:rpth_up
ping -n 3 127.0.0.1 >nul
ftp -n < C:\UP.TXT
del C:\UP.TXT >nul 2>&1
```

（`rpth.exe` = `build-cross64/tools/tip-harness/rospinyin-tip-harness.exe`；`up.txt` = `open 10.0.2.2 2121` /
`user anonymous anonymous` / `binary` / `put HARNESS.LOG HARNESS.LOG` / `put HARNESS.JSN HARNESS.JSN` / `bye`，CRLF。）

```bash
QMP_PORT=6615 timeout 150 bash tools/ginject/deploy-on-guest.sh \
  --qmp-port 6615 --http-port 8001 --share "$PWD/m0/share-clone" \
  --evidence-root "$PWD/m0/vm/libernt/evidence/ginject-clone" --port 6624 --gap 1 --id tsf-rpth \
  --command "CONIN wget http://10.0.2.2:8001/rpth.bat -O C:\\RPTH.BAT" \
  --command "CONIN C:\\RPTH.BAT"
```

（deploy 自身的引导注入也要 QMP `type`：先保证 cmd 处于 **TIP 英文态**（按一次 `Shift`），否则引导命令行会被吃。）

判据实测（`evidence/tsf-t0/r3-harness/r3m-dec-nihao-space/harness.log` / `harness.json`）：

| 判据 | 期望 | 实测 |
|---|---|---|
| `IME\|CtfImeInquireExW`（0804）`prop` | 含 `IME_PROP_UNICODE=0x80000` | `0x000D000A` |
| `plain_load_flag`（**是否翻 1**） | 恒 2 | `stored_prop=0x000D000A`；`list_item 0804 load_flag=2`；`before_first_apply_layout=2`、`after_first_apply_layout=2`、`after_create_window=2`、`before_ImmGetContext=2`、`after_ImmGetContext=2`（共 7 个观测点全 2） |
| `IME\|inquire_caps` / `inquire_class` | `verdict=ok` / `class_info=1 fits15=1` | 0804、0409 两行均通过 |
| 模块加载 | 三个全 `loaded=1` | `msctfime.ime=1`、`msctf.dll=1`、`rospinyin-tip.dll=1` |
| 自动激活 | 无显式 `ACT` 即 `ours=1` | 全日志无 `ACT|` 行；`S9|after_create_window ours=1 galp_hr=0 enum0804_active=1` |
| 键盘路由 | 字母进 TIP、空格提交 | 5 字母后 EDIT `len=0`；空格 → `WM_IME_STARTCOMPOSITION` / `WM_IME_COMPOSITION(RESULTSTR+RESULTCLAUSE)` / `WM_IME_ENDCOMPOSITION` → `WM_CHAR 0x4F60`、`WM_CHAR 0x597D` |
| harness 结果 | `text="你好"`, `fail=0` | `keys_sent=6, edit_len_before=0, edit_len_after=2, text="你好", fails=0`；`SUMMARY ime_msgs=5 keydowns=6 chars=2 result_strs=1` |

### S8 实机 cmd 输入「你好」

在 cmd 里直接打 `nihao` → 候选窗 `1. 你好 2. 你 …`（`01-cmd-candidate-nihao.png`）→ 空格提交，提示符后为「你好」
（`02-cmd-committed-nihao.png`），均为 `evidence/tsf-t0/r3-harness/r3m-dec-nihao-space/`。✅

### S9 留档快照与恢复复验

```bash
bash m0/vm/libernt/start-clone.sh stop
export LD_LIBRARY_PATH=$HOME/.workbuddy/binaries/qemu-user/usr/lib
Q=$HOME/.workbuddy/binaries/qemu-user/usr/bin/qemu-img
$Q check m0/vm/libernt/clone/libernt-clone.qcow2              # No errors were found
$Q convert -O qcow2 -c m0/vm/libernt/clone/libernt-clone.qcow2 \
    m0/vm/libernt/snapshots/libernt-amd64-4b393a4-font-tip.qcow2
$Q check m0/vm/libernt/snapshots/libernt-amd64-4b393a4-font-tip.qcow2   # No errors were found
sha256sum m0/vm/libernt/snapshots/libernt-amd64-4b393a4-font-tip.qcow2  # 6e91353b…c888a
```

恢复复验（`snap-restore-check`，证据 `evidence/tsf-t0/r3-harness/snap-restore-check/`）：

```bash
export BASE=$PWD/m0/vm/libernt/snapshots/libernt-amd64-4b393a4-font-tip.qcow2
bash m0/vm/libernt/start-clone.sh reset && bash m0/vm/libernt/start-clone.sh start
# 约 45 s 回桌面 → 开 cmd → 切英文 → ginject CONIN 拉 rpth.bat → 等 m0/vm/uploads/HARNESS.JSN
```

实测：桌面正常（`01-desktop-restored.png`）；harness `text="你好", keys_sent=6, edit_len_after=2, fails=0`
（`harness.log`/`harness.json`）。✅ 快照可独立启动并直接复现 T1 判定。

---

## 4. 判据总账（本基线验收）

| # | 判据 | 实测 | 结论 |
|---|---|---|---|
| 1 | Dec 构建串 | `0.4.17-amd64-dev 20261209-4b393a4`（桌面水印 `master-4b393a4.amd64-clang.1112-091225`） | ✅ |
| 2 | 系统 `msctfime.ime` 原件、无补丁桥 | `IMM\IME File = msctfime.ime`、`imm package : absent`、`stored_prop=0x000D000A` | ✅ |
| 3 | TIP 安装与注册 | `tip dll : present (3550116 bytes)`、`tip CLSID : registered`、`layout 00000804: present (system)` | ✅ |
| 4 | 默认布局与语言 | `Preload[1]=00000804`（备份 00000409）；`Locale=00000804`；重启后 `ACT\|locales user=0x0804` | ✅ |
| 5 | 加载标记不翻 1 | `plain_load_flag=2` 于全部 7 个观测点 | ✅ |
| 6 | TIM 桥/TIP 加载 | `msctfime.ime` / `msctf.dll` / `rospinyin-tip.dll` 全 `loaded=1` | ✅ |
| 7 | 自动激活 | `after_create_window ours=1`，无 `ACT\|` 行 | ✅ |
| 8 | 上屏 | harness `text="你好" fails=0`；实机 cmd 候选窗 →「你好」 | ✅ |
| 9 | 快照可恢复 | `libernt-amd64-4b393a4-font-tip.qcow2` 启动桌面 + harness `text="你好" fails=0` | ✅ |

## 5. 已知残留与注意事项

| 项 | 状态/说明 |
|---|---|
| 命令通道 | 0804 + TIP 激活后，QMP `type` 的字母会被 TIP 吃成中文；**入口命令行统一走 ginject `CONIN`**（`WriteConsoleInputW` 直写输入队列，含 CJK），或先把 TIP 切英文（`Shift`，每按一次翻转一次，注意 Run 框/新 cmd 上下文各自的输入态） |
| `run-on-guest.sh` | 其 `inject_type` 用 QMP `type`，在已激活 TIP 的 clone 上不可用（本轮首次跑即超时）；本基线走 ginject 手工版，改造它留待后续 |
| 8000 vs 8001 | `m0/share`（8000）是 6084 的共享，`INST64.EXE` 仍是旧版 `5977e9…` 并带 `rpmsctf.ime`；clone 一律用 8001。本轮把 `m0/share-clone/testbat/{get.bat,pkg.bat,README.md}` 的 `8000` 归一化为 `8001`（安装记录如实保留在 S2） |
| `--keys` 参数 | `run-on-guest.sh` / harness 的 `--keys` 必须逗号分隔，提交键名 `space`（`"n,i,h,a,o,space"`） |
| 记事本 Lucida Console | `测`/`试`/`输` 仍出点（GDI fontlink 局部缺字）；显式选 `Droid Sans Fallback` 完整；cmd 路径不受影响（DEF-018 残留 L1） |
| 安装器中文 usage | cp437 控制台里打印成 `?`（仅观感） |
| 卸载/互斥 | 本基线只验证了安装路径；`/tsfu` 清理与 IMM32 强制互斥的实测属于下一阶段（R3/T2） |

## 6. 复现清单（从 `-font` 快照到 `-tip` 快照）

1. `BASE=…/libernt-amd64-base-4b393a4-font.qcow2 bash start-clone.sh reset && start`。
2. desktop 回桌面后开 cmd（`meta_l r` → `Shift` → `cmd`）；确认 TIP 英文态（避免 QMP 引导被吃）。
3. `C:\TEST` 若不存在：ginject `CONIN d:\wget.exe http://10.0.2.2:8001/testbat/get.bat -O C:\TEST\GET.BAT` → `CONIN C:\TEST\GET.BAT` → `CONIN C:\TEST\PKG.BAT`。
4. ginject `CONIN rhash C:\TEST\PKG64\INST.EXE` 核对 `de3339…`（其余见 §0.3）。
5. `CONIN C:\TEST\TIP.BAT` → 看 `[tip] OK` 与 `/status` 四段（对照 §S4）。
6. `CONIN C:\TEST\TIP.BAT def` → 核对 `Preload[1]=00000804`、`Locale=00000804`。
7. `system_reset` 重启等 45 s 回桌面。
8. 按 §S7 用 ginject + `rpth.bat` 跑 harness（`--keys "n,i,h,a,o,space"`）→ `text="你好" fails=0`；再按 §S8 实机输入复验。
9. 停机压平快照、`qemu-img check`、`sha256sum`，写 `.ver.txt`；按 §S9 用 `BASE=<新快照>` 恢复复验一次。

## 7. 相关文档

| 文档 | 内容 |
|---|---|
| `TSF-INSTALL-RUNBOOK.md` | 安装步骤、每一步判据与失败含义 |
| `README.md` §2.1 | 基线重建历史、快照清单、清理/重建 SOP |
| `evidence/tsf-t0/r3-harness/FINDING-t1-success-why.md` | 6084 成功轮根因、Oct/Dec 分叉时间线、防复发纪律 |
| `evidence/tsf-t0/r3-harness/r3m-dec-nihao-space/` | 本次安装后 harness 与实机 cmd 出字证据 |
| `evidence/tsf-t0/r3-harness/snap-restore-check/` | 新快照恢复复验证据 |
| `evidence/ginject-clone/{tsf-install-20261215,tsf-def-20261215,font-cmd-20261215}/` | 安装/设默认/字体+注入器证据 |
| `docs/DEFECTS.md` DEF-015…019 | 本轮修复/降级闭环的缺陷记录 |
| `libernt/ROUTE.md` §12 | R2/T1 完成记录；下一阶段 R3/T2 |
