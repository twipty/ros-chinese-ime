# LiberNT amd64 本机测试环境

> 用途：RosPinyin 向 LiberNT 移植的**开发期测试机**（阶段 0/1 冒烟）。
> 纪律（2026-12-08 起）：QMP `127.0.0.1:6614` 已开放，owner 已授权本环境用 `m0/vm/qmp.py --port 6614 --inject` 注入键鼠，结果计入 T0 验收证据；其它 profile 仍默认只读，注入必须显式 `--inject`。
> 建立日期：2026-12-07。

## 1. 镜像来源与指纹

| 项 | 值 |
|---|---|
| 上游 | GitHub `LiberNT/LiberNT` release `nt10.0-043-2555-g8e478a22a1e`（2026-10-14） |
| 资产 | `LiberNT-img-clang-amd64-Debug-target0xA00-8e478a22a1e.zip`（官方预装盘，Clang Debug amd64） |
| 原始 URL | https://github.com/LiberNT/LiberNT/releases/download/nt10.0-043-2555-g8e478a22a1e/LiberNT-img-clang-amd64-Debug-target0xA00-8e478a22a1e.zip |
| 下载通道 | `https://gh-proxy.com/` 加速（GitHub 直连约 30 KB/s，代理约 4.6 MB/s） |
| ZIP SHA-256 | `059d153ae68415503461fe171725b32c62b5bd6e1da68ce7142240c7f348fba0` |
| 包内 raw img | `ReactOS.img`，1,073,741,824 B，SHA-256 `0724f3036c6b6313f4dd32fa466a4aebfe9f2b223765c88a260a8fdf127cf400` |
| qcow2 基底盘 | `libernt-amd64-base.qcow2`，625 MiB（由 raw 转换，未改动内容） |
| 工作盘 | `libernt-amd64.qcow2`，基底盘的 qcow2 差分；`reset` 可丢弃改动回到干净基底 |

桌面水印实测：`LiberNT · Development Preview / Target: Windows 11 24H2 26100.1 / Build 8e478a2a-Clang-24.0.0-amd64`。
抓帧证据：`logs/boot-6084.png`（迁端口后重新抓帧，右下角水印同上），
对应 `logs/boot-6084.ppm`、串口日志 `logs/serial-6084.log`。
早期 `boot-1/boot-2` 是占用 6083 时的历史帧，仅作过程记录。

## 2. 启动与端口

```bash
./start-libernt.sh start     # 启动/补齐服务（幂等）
./start-libernt.sh status    # 只看状态
./start-libernt.sh stop      # 只停本 VM，不动 6080/6081/6082（ReactOS）、6083（Haiku）与共享服务
./start-libernt.sh reset     # 丢弃差分工作盘，下次从干净基底启动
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

## 4. 文件清单

```
m0/vm/libernt/
├── README.md                        本说明
├── start-libernt.sh                 启停/状态/重置脚本
├── downloads/*.zip                  官方发布包（231 MiB）
├── ReactOS.img                      包内原始 raw 盘（1 GiB，保持不动）
├── libernt-amd64-base.qcow2         只读基底（由 raw 转换）
├── libernt-amd64.qcow2              工作差分盘
└── logs/                            串口日志、HMP socket、抓帧、服务日志
```

整个 `m0/vm/libernt/` 已写入 `.git/info/exclude`（本地配置，不入库），
不影响在途 dev-loop 的门禁文件集合；需要正式登记时再单独决定纳入版本管理。

## 5. 已知边界

- 本环境是 amd64；`PORTABILITY-ASSESSMENT.md` 阶段 0 要求的 i386 探针**未覆盖**——
  官方 release 无 i386 预装盘，需另行 RosBE 源码构建。
- 网卡驱动、图形性能、32 位进程注入能力均**未实机验证**，仅完成引导到桌面与分发通道连通。
- 未向 registry 写任何 LiberNT 侧配置，未安装 RosPinyin；VM 处于干净初始状态。
