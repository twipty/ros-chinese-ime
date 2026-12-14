# LiberNT amd64 本机测试环境

> 用途：RosPinyin 向 LiberNT 移植的**开发期测试机**（阶段 0/1 冒烟）。
> 纪律（2026-12-08 起）：QMP `127.0.0.1:6614` 已开放，owner 已授权本环境用 `m0/vm/qmp.py --port 6614 --inject` 注入键鼠，结果计入 T0 验收证据；其它 profile 仍默认只读，注入必须显式 `--inject`。
> 建立日期：2026-12-07。

## 1. 镜像来源与指纹

| 项 | 值 |
|---|---|
> **2026-12-15 起：全部 Oct（`8e478a2`）镜像/磁盘已按 owner 指示清除**，基线统一为 Dec 构建 `4b393a4`。
> 起因与时间线见 `evidence/tsf-t0/r3-harness/FINDING-t1-success-why.md`（12-14 重装误用旧 raw 覆盖了 Dec 盘）。

| 项 | 值 |
|---|---|
| 上游 | GitHub Actions run `48298563858`（`LiberNT/LiberNT` master `4b393a48998`，2026-12-09 12:08 UTC）；**不是 release**——最新 release `nt10.0-043-2555-g8e478a22a1e`（2026-10-14）仍是 Oct 构建 |
| 资产 | `LiberNT-img-clang-amd64-4b393a48998.zip`，526,174,903 B；包内 `LiberNT.img` 1,610,612,736 B（2026-12-09 12:21） |
| 原始 URL | `https://gh-proxy.com/https://api.github.com/repos/LiberNT/LiberNT/actions/artifacts/16282652759/zip` |
| 下载通道 | gh-proxy + 16 路 Range 并行（约 1 MiB/s；单连接约 80 KB/s） |
| ZIP SHA-256 | `16fc71806b82b0294fe18a6d703acac203b65f0f29a28fd4d18fdf95d2b04dba` |
| 构建串 | `0.4.17-amd64-dev 20261209-4b393a4`；水印 `master-4b393a4.amd64-clang.1112-091225` |
| 基底盘 | `snapshots/libernt-amd64-base-4b393a4.qcow2`（540 MiB，`qemu-img check` 无错）＋ 同名 `.ver.txt` |
| `System32\msctfime.ime` | **307,656 B**（`IME_PROP_UNICODE` 齐全 → `fLoadFlag=2` → 能建 TIM） |
| 工作盘 | 克隆 `clone/libernt-clone.qcow2`、6084 `libernt-amd64.qcow2`，均为该基底的差分 |

桌面水印实测：`LiberNT debug build / master-4b393a4.amd64-clang.1112-091225`（`logs/boot-6084.png` 为 Oct 时代的旧帧，仅作历史）。
早期 `boot-1/boot-2` 是占用 6083 时的历史帧，仅作过程记录。

## 2. 启动与端口

```bash
./start-libernt.sh start     # 启动/补齐服务（幂等）
./start-libernt.sh status    # 只看状态
./start-libernt.sh stop      # 只停本 VM，不动 6080/6081/6082（ReactOS）、6083（Haiku）与共享服务
./start-libernt.sh reset     # 丢弃差分工作盘，下次从干净基底启动
./start-libernt.sh snapshot <名>   # 停 VM，把当前状态压平成独立快照 snapshots/libernt-amd64-<名>.qcow2
./start-libernt.sh restore <名>    # 停 VM，丢弃工作盘并用该快照重建（回到快照时刻）
```

| 服务 | 地址 | 说明 |
|---|---|---|
| noVNC | `http://<宿主机IP>:6084/vnc.html`（本机实测 `http://192.168.0.205:6084/vnc.html`） | owner 在此观察/操作 guest |
| VNC | `127.0.0.1:5905` | QEMU display 5 |
| HTTP | `http://10.0.2.2:8000/`（guest 视角）/ `http://127.0.0.1:8000/`（宿主视角） | 根目录 `m0/share/`，下发待测包 |
| FTP | `ftp://10.0.2.2:2121` | 根目录 `m0/vm/uploads/`，guest 回传结果 |
| HMP | `logs/monitor-6084.sock` | `screendump` 抓帧用，不注入输入 |
| QMP | `127.0.0.1:6614` | owner 授权注入；`qmp.py --port 6614 --inject` |

> **端口归属**：6083 / VNC 5904 是 `m0/vm/haiku/` 保留端口（`start-haiku.sh`），
> 本环境最初误占后立即迁到 6084 / VNC 5905；当前 6083、5904 已释放给 Haiku。

QEMU 参数要点：`qemu-system-x86_64`、`-machine pc,accel=kvm:tcg`、`-m 2048 -smp 2`、
`e1000e` + SLIRP 用户网络、`usb-tablet`、IDE 硬盘、`tools.iso` 挂为 D:（含 `wget.exe`）。
启动脚本用 `setsid` 让 QEMU 脱离会话 shell，避免工具调用结束后收到 SIGHUP 退出。

### 2.1 基准状态（2026-12-15 重建为 Dec 构建 `4b393a4`）

旧基线是 2026-10-13 的 `8e478a2`：12-14 上一台 guest 跑到中途 shell 卡死后按当时 SOP 用旧 raw
`ReactOS.img` 重装，把 12-09 换上的 Dec 盘覆盖掉了（成因与时间线见
`evidence/tsf-t0/r3-harness/FINDING-t1-success-why.md`）。2026-12-15 按 owner 指示清除全部 Oct 资产、用 Dec 构建重建：

1. 取 artifact `16282652759`（sha256 `16fc7180…`）→ 解压 `LiberNT.img` →`qemu-img convert -O qcow2 -c`
   得 `snapshots/libernt-amd64-base-4b393a4.qcow2`，并写 `libernt-amd64-base-4b393a4.ver.txt`。
2. 首启进桌面（1024×768，时钟正常走动），装基础工具：

   ```bat
   mkdir C:\TOOLS
   copy D:\WGET.EXE  C:\TOOLS\
   copy D:\RHASH.EXE C:\TOOLS\
   reg add "HKLM\SYSTEM\CurrentControlSet\Control\Session Manager\Environment" /v Path ^
       /t REG_EXPAND_SZ /d "C:\Windows\bin;C:\Windows\System32;C:\Windows;C:\Windows\System32\Wbem;C:\TOOLS" /f
   ```

   **PATH 改动要重启才生效**（LiberNT 登录时读一次环境块；同会话新开 cmd 仍看不到 `C:\TOOLS`）。
3. 验收（重启后）：`wget http://10.0.2.2:8000/netcheck.txt -O C:\TOOLS\p2.txt` →
   `done: 33 bytes written`；`rhash C:\TOOLS\p2.txt` 的 SHA-256 与宿主机一致。
   注意 `tools.iso` 里的 wget 是 ReactOS 极简版：**只支持 http://，不支持 https**；
   `rhash` 认 `-a sha256` / 直接 `rhash <file>`（默认就是 SHA-256），不认 `--sha256`。
4. 停机 → `qemu-img convert -O qcow2 -c clone/libernt-clone.qcow2` 压平回
   `snapshots/libernt-amd64-base-4b393a4.qcow2`（540 MiB，`qemu-img check` 无错）。
   实测：`ver` = `20261209-4b393a4`；`wget` 22 B；`rhash` 与宿主 sha256 一致。
   **字体未装**：`D:\DROID.TTF` 尚未安装，FontLink `SystemLink` 也待补（D: 上的
   `INSTALL-ROSPINYIN.EXE` 是旧 CLI，只有 `/step1…/status/u`，没有 `/fontinstall`）。

5. **中文字体**（2026-12-14 追加）。系统自带 58 个字体全是拉丁字族，**没有任何 CJK 字体**，
   中文一律显示成方框。装 Droid Sans Fallback（`tools/droid-font-pack`，3,081,908 B）：

   ```bat
   wget http://10.0.2.2:8000/r3i.exe -O C:\TOOLS\INST.EXE      :: 必须是含 /fontinstall 的新版安装器
   C:\TOOLS\INST.EXE /fontinstall D:\DROID.TTF                 :: RC=0, "installed optional Droid font pack"
   ```

   装完 `dir C:\Windows\Fonts\DROID.TTF` 在位、`HKLM\...\CurrentVersion\Fonts`
   有 `Droid Sans Fallback (TrueType) = DROID.TTF`，但**记事本里中文仍是方框**：
   默认字族不会自动回退到 CJK，必须补字体链接。系统自带的
   `HKLM\...\CurrentVersion\FontLink\SystemLink` 全部指向 **mingliu / simsun / gulim 这些本机根本不存在的字体**，
   这就是方框的根因。补三条指向 Droid：

   ```bat
   reg add "HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\FontLink\SystemLink" /v "Tahoma" ^
       /t REG_MULTI_SZ /d "DROID.TTF,Droid Sans Fallback" /f
   reg add "...\SystemLink" /v "Microsoft Sans Serif" /t REG_MULTI_SZ /d "DROID.TTF,Droid Sans Fallback" /f
   reg add "...\SystemLink" /v "Lucida Console"       /t REG_MULTI_SZ /d "DROID.TTF,Droid Sans Fallback" /f
   ```

   验收：重启后记事本**显式选 Tahoma** 打开 UTF-16 中文文本，显示为汉字（不是方框）——
   这一步必须显式换字体再验，否则记事本会记住上次选的 Droid，看起来“通过”其实没测到回退链。

6. 压平 → `snapshots/libernt-amd64-base-4b393a4.qcow2`（540 MiB，sha256 `0702f47e…`，`qemu-img check` 无错）+ `.ver.txt`。
   `C:\TOOLS\{WGET,RHASH}` + PATH 含 `C:\TOOLS`，**未装字体、未装 TIP**。
7. **中文字体 + cmd 方块（DEF-018，2026-12-15）**：用含 `/fontinstall` 的 `INST64.EXE`（`de3339…`）装
   `DROID.TTF` 并写 `FontLink\SystemLink` **10 个家族**（Tahoma / MS Shell Dlg / MS Shell Dlg 2 /
   Microsoft Sans Serif / Segoe UI / Arial / Lucida Sans Unicode / **Lucida Console** / Consolas / Courier New；
   conhost 默认 TTF 面是 Lucida Console，少了它就是 cmd 方块）→ 压平为
   `snapshots/libernt-amd64-base-4b393a4-font.qcow2`（545 MiB，sha256 `a3245ea6…`）＝**`start-clone.sh` 默认 `BASE`**。
   （上面第 5 条是 12-14 在旧基线上的手工排查记录，只写了 3 条链接；正式基线以本条为准。）
8. **T1 安装基线（2026-12-15 03:4x）**：从 `-font` 快照起 `/tsf` → `/tsfdefault` → 重启 → harness 判据全绿、
   实机 cmd `nihao`+空格→「你好」→ 压平 `snapshots/libernt-amd64-4b393a4-font-tip.qcow2`
   （555 MiB，sha256 `6e91353b…`）。完整安装过程与判据见 **`T1-INSTALL-BASELINE-20261215.md`**；
   恢复：`BASE=$PWD/m0/vm/libernt/snapshots/libernt-amd64-4b393a4-font-tip.qcow2 bash start-clone.sh reset`。

## 3. 操作方式（owner 已授权 QMP 注入）

1. 打开 noVNC 链接，等待出现桌面（水印如上即为启动成功）。
2. guest 里用桌面 `Command Prompt` 或浏览器访问 `http://10.0.2.2:8000/`。
   若网络未起，可先用 D: 的 `tools.iso`（含 `wget.exe`）作下载工具；网卡型号是 `e1000e`，
   若设备管理器报缺驱动，告诉我，我改成 `rtl8139` 后 `reset` 重启。
3. 当前 `m0/share/` 内的 `rospinyin.ime` / `install-rospinyin.exe` / `install-rospinyin-gui.exe`
   全是 **PE32 i386**：amd64 LiberNT 只能注入 32 位进程；GUI 安装器的
   `ProductName` 白名单仍只有 `ReactOS`，在 LiberNT 上会被拒，勿当作平台缺陷。
4. 要验注册链路，用 CLI 安装器分步执行（每步后观察，不要一次性全跑）：

   ```bat
   install-rospinyin.exe /step1
   install-rospinyin.exe /step2
   install-rospinyin.exe /step3
   install-rospinyin.exe /step4
   ```

   `/step2` 调 `ImmInstallIMEW`，LiberNT/ReactOS 同源实现会内部写 `HKCU\Keyboard Layout\Preload`
   并立即激活；这正是 M0「不写 Preload」红线需要在新平台重验的点。HKL 记录在
   `HKCU\SOFTWARE\RosPinyin\Install`。
5. 需要 64 位 `.ime` 加载/切换验收时，先补 `x86_64-w64-mingw32` 构建目标（项目当前只有 i686 路径），
   再做 64 位裸 `LoadLibrary`/`FreeLibrary` 冒烟。

### 3.1 guest 侧测试工具链（C:\TEST）

安装/升级/卸载/取证都写成 bat，主机只注入一句，避免逐条注入被吞字符或算错坐标：

```bat
md C:\TEST & wget http://10.0.2.2:8000/testbat/get.bat -O C:\TEST\GET.BAT & C:\TEST\GET.BAT
```

> **clone（QMP 6615 / HTTP 8001）** 用 `m0/share-clone/` 下的同一套脚本，只改端口：
> `d:\wget.exe http://10.0.2.2:8001/testbat/get.bat -O C:\TEST\GET.BAT` → `C:\TEST\GET.BAT` → `C:\TEST\PKG.BAT`。
> clone 的 `share-clone/testbat/*.bat` 已归一化为 8001；**不要用 8000 的 `m0/share`**（那是 6084 的共享，
> `INST64.EXE` 仍是旧版 `5977e9…` 且带 `rpmsctf.ime`）。

之后在 guest 里按需运行：`PKG.BAT`（拉载荷到 `PKG` / `PKG64`）、`INST.BAT`（IMM32）、
`TIP.BAT`（LiberNT TIP，`TIP.BAT def` 设默认布局）、`UPG.BAT`（刷新后就地升级）、
`UNIN.BAT`（两包一起卸）、`STAT.BAT`（只读快照）、`FONT.BAT`（字体 + `FONT.BAT fix` 写 FontLink）、
`EVID.BAT`（把快照打成 `EVID.TXT` 并 `ftpput` 回传 `m0/vm/uploads/`）。

- 脚本源：`m0/vm/libernt/testbat/`（改这里）；分发目录：`m0/share/testbat/`（HTTP 根）；
- 载荷与清单由 `m0/vm/libernt/mk-testkit.sh` 从**当前构建产物**铺进 `m0/share/pkg/`，
  同时生成带大小 + SHA-256 的 `MANIFEST.TXT`（原子写，避免 guest 下到半截清单）；
- `PKG64` 必须用 64 位安装器（`INST64.EXE`），否则写 `System32` 会被重定向到 `SysWOW64`；
- 载荷文件名不能改：安装器按 `rospinyin.ime` / `rospinyin.dat` / `rospinyin-lexicon.dat` /
  `rospinyin-tip.dll` 从自己所在目录取文件；只有安装器本体可以改名成 `INST.EXE`；
- 控制台里中文提示会显示成 `?`（cmd 字体限制），要文本证据走 `EVID.BAT`。

上述 bat 解决「装/查/取证」；**逐键注入**另用 guest 内服务 `ginject.exe`：
`tools/ginject/deploy-on-guest.sh --command "FG" --command "KEY n" --id <名>`，
只注入一句启动 bat，之后所有按键/点击由 guest 本机 `SendInput` 产生、文本结果回传宿主，
不需要 hostfwd，也不需要重启 QEMU。协议与边界见 `tools/ginject/README.md`。

**agent 实验不要占用 owner 的 6084 工作机**：`start-clone.sh` 从
`snapshots/libernt-amd64-base-4b393a4-font.qcow2`（默认 `BASE`）复制一台独立测试机（QMP 6615 /
VNC 5906 / noVNC 6085 / HTTP 8001，独立差分盘 `clone/` 与 `m0/share-clone/`），
用完 `start-clone.sh reset` 回到干净快照；6084 的磁盘、端口和 `m0/share` 不受影响。
要从「TIP 已装好」的状态起（T1 基线），用 `BASE=…/snapshots/libernt-amd64-4b393a4-font-tip.qcow2` 跑 `reset` / `start`。

## 4. 文件清单

```
m0/vm/libernt/
├── README.md                        本说明
├── start-libernt.sh                 启停/状态/重置脚本
├── downloads/
│   ├── LiberNT-img-clang-amd64-4b393a48998.zip    Dec 构建包（502 MiB，sha256 16fc7180…）
│   └── LiberNT.img                                包内 raw 盘（1.5 GiB，2026-12-09 12:21）
├── libernt-amd64.qcow2              6084 工作差分盘（基于 base-4b393a4）
├── TSF-INSTALL-RUNBOOK.md            安装步骤、每步判据与失败含义（S0–S9）
├── T1-INSTALL-BASELINE-20261215.md   完整安装过程留档（Dec 基线，T1 验收）
├── snapshots/
│   ├── libernt-amd64-base-4b393a4.qcow2           压平基准（540 MiB，C:\TOOLS + PATH，未装字体）
│   ├── libernt-amd64-base-4b393a4-font.qcow2      + Droid 字体 + FontLink 10 家族（545 MiB，clone 默认 BASE）
│   ├── libernt-amd64-4b393a4-font-tip.qcow2       + /tsf + /tsfdefault（555 MiB，T1 安装基线）
│   └── *.ver.txt                                  构建串/来源/SHA-256/状态/恢复命令旁挂
└── logs/                            串口日志、HMP socket、抓帧、服务日志
```

快照 SHA-256 与完整指纹见 `T1-INSTALL-BASELINE-20261215.md` §0 及各 `.ver.txt`。

整个 `m0/vm/libernt/` 已写入 `.git/info/exclude`（本地配置，不入库），
不影响在途 dev-loop 的门禁文件集合；需要正式登记时再单独决定纳入版本管理。

## 5. 已知边界

- 本环境是 amd64；`PORTABILITY-ASSESSMENT.md` 阶段 0 要求的 i386 探针**未覆盖**——
  官方 release 无 i386 预装盘，需另行 RosBE 源码构建。
- 网卡驱动、图形性能、32 位进程注入能力均**未实机验证**，仅完成引导到桌面与分发通道连通。
- `-base-4b393a4` 快照里 registry 改动只有两处：HKLM `Session Manager\Environment` 的 `Path`（追加 `C:\TOOLS`）、
  `...\CurrentVersion\Fonts` 的 `Droid Sans Fallback (TrueType)`；`-font` 快照另加
  `...\FontLink\SystemLink` 的 10 个家族（DEF-018）。两份都**未安装 RosPinyin、未登记 TIP/IME、未改 `Preload`**。
  `-4b393a4-font-tip` 快照是 `/tsf` + `/tsfdefault` 的安装后状态（TIP 已注册、`Preload[1]=00000804`、`Locale=00000804`）。
- 字体只做了**显示**必要的链接；LiberNT 自带字体里另有 `Noto Sans JP` 等 CJK 字族，
  但哪个被 shell 选中未查清，也不在本阶段范围内。
