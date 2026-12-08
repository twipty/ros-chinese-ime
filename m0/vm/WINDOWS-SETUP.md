# QEMU 测试环境 — Windows 原生重建记录

> 重建日期：2026-11-28
> 依据：`docs/plan/COMPATIBILITY-TEST-PLAN.md` §2、`docs/handover/HANDOVER.md` §6.5/§7、
> `m0/vm/{common.sh,run-reactos.sh,run-test-guest.sh,NOVNC-GUIDE.md}`

## 1. 为什么需要重建

项目脚本假设 Linux 沙箱环境：
- QEMU 在 `~/.workbuddy/binaries/qemu-user/`
- HMP monitor 走 Unix socket（`monitor.sock`）+ socat/nc
- `-machine pc,accel=kvm:tcg`（Linux KVM）
- 路径 `/home/twipty/...`

当前是 **Windows 原生环境**（无 WSL、无 KVM、无 socat、无 QEMU），因此按文档的三档 profile
和关键参数，重写为 Windows 适配版。

## 2. 与文档的偏差（已记录）

| 项 | 文档原始 | Windows 重建 | 原因 |
|---|---|---|---|
| HMP monitor | Unix socket + socat | TCP 127.0.0.1:6601/6602/6603 + `hmp.py` | Windows 无 Unix socket/socat |
| 加速 | `accel=kvm:tcg` | `accel=tcg` | Windows 无 /dev/kvm |
| QEMU 路径 | `~/.workbuddy/binaries/qemu-user` | `C:\Program Files\QEMU\` | winget 官方安装 |
| 脚本 | `start-vm.sh`（Linux 版，不入库） | `start-vm.sh`（Windows 适配版，不入库） | 平台适配 |
| stable ISO | `ReactOS-0.4.16-i386.iso` | `ReactOS-0.4.16-i386.zip` 解包出的 ISO | 官网 2026-08 起改为 zip 分发 |
| nightly ISO | 0.4.17-dev-1398 | 0.4.17-dev-1420 | 旧 nightly 已被官方目录替换 |

## 3. 三档 profile（与文档一致）

| Profile | 磁盘 | VNC | noVNC | monitor | 角色 |
|---|---|---|---|---|---|
| 6080 | `reactos.qcow2` | 5901 | 6080 | 6601 | 开发/试装机（不进验收结论） |
| 6081 | `reactos-nightly.qcow2` | 5902 | 6081 | 6602 | 里程碑验收 nightly 侧 |
| 6082 | `reactos-stable.qcow2` | 5903 | 6082 | 6603 | 里程碑验收 stable 侧 |

共享服务（三机共用）：HTTP `:8000` → `m0/share/`（guest 访问 `http://10.0.2.2:8000/`），
FTP `:2121` 回传。

## 4. 安装与配置步骤（已完成部分）

### 4.1 工具
- QEMU 11.1.0：官方安装包 `qemu-w64-setup-20260811.exe`（winget 卡在合并阶段，改为直接下载）
- noVNC 1.5.0：解压到 `m0/vm/noVNC-1.5.0/`
- websockify 0.13.0：`pip install -i https://mirrors.aliyun.com/pypi/simple/ websockify`

### 4.2 镜像（下载中）
- stable：`ReactOS-0.4.16-i386.zip`（198,087,895 B）→ 解包得 `ReactOS-0.4.16-i386.iso`
- nightly：`reactos-bootcd-0.4.17-dev-1420-...7z`（约 114 MB）→ 解包得 ISO

下载使用 `curl -C -`（断点续传），因为境外源慢且连接不稳。

### 4.3 qcow2 磁盘（待下载完成后）
```bash
QEMU_IMG="/c/Program Files/QEMU/qemu-img.exe"
"$QEMU_IMG" create -f qcow2 /d/roseim/m0/vm/reactos.qcow2 8G
"$QEMU_IMG" create -f qcow2 /d/roseim/m0/vm/reactos-nightly.qcow2 8G
"$QEMU_IMG" create -f qcow2 /d/roseim/m0/vm/reactos-stable.qcow2 8G
```

### 4.4 启动顺序
```bash
cd /d/roseim/m0/vm
./start-vm.sh share start          # HTTP :8000（先起，供 guest 下载文件）
./start-vm.sh 6080 start           # 起 QEMU（从硬盘引导）
./start-vm.sh novnc 6080           # noVNC 桥 :6080 -> VNC :5901
# 浏览器打开 http://127.0.0.1:6080/vnc.html?autoconnect=1&resize=remote
```

## 5. 分工纪律（来自项目文档，必须遵守）

- **guest 内键鼠可用 `guestctl.py` 模拟执行**（6080/6081/6082；owner 2026-12-08 起与手打等效，OS 安装向导、输入法切换、打字等均适用）；**6084 仍须 owner 手工**，除非另行授权。
- 我只负责：构建与部署、核对哈希、写操作步骤、HMP `screendump` 只读抓图、整理结果矩阵
- `screendump` 是纯读取，不能替代操作过程截图作为用例证据

## 6. 风险与回滚

- 所有本地脚本加入 `.git/info/exclude`（不入库，与文档一致）
- 系统改动仅：安装 QEMU/websockify、PATH 未改（脚本内显式指定路径）
- 回滚：卸载 QEMU、删除 `m0/vm/start-vm.sh`、`hmp.py`、`noVNC-1.5.0/`、`m0/downloads/` 即可；
  项目源码与 git 状态不受影响
