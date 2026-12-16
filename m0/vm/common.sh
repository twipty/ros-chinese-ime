# common.sh - ReactOS VM 公共配置（被 run-reactos-install.sh / run-reactos.sh source）
# 项目: ros-pinyin M0 蓝本移植验证
# 说明: 沙箱无 X11，显示走 VNC；HMP monitor 走 unix socket（screendump 截屏用）

# ---- 路径 ----
QEMU_HOME="${QEMU_HOME:-/home/twipty/.workbuddy/binaries/qemu-user}"
export LD_LIBRARY_PATH="$QEMU_HOME/usr/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
QEMU="$QEMU_HOME/usr/bin/qemu-system-i386"

VM_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ISO="$VM_DIR/../downloads/ReactOS-0.4.16-i386.iso"
HDD="${ROSPINYIN_HDD:-$VM_DIR/reactos.qcow2}"
LOG_DIR="$VM_DIR/logs"
mkdir -p "$LOG_DIR"

# ---- QMP（可选）----
# start-vm.sh 按 profile 注入 ROSPINYIN_QMP_PORT（6080→6610 / 6081→6612 / 6082→6611，
# 6082 的 6611 与 k0/p17 历史脚本一致）。未注入时不加 -qmp，保持旧行为。
QMP_ARG=()
if [ -n "${ROSPINYIN_QMP_PORT:-}" ]; then
    QMP_ARG=(-qmp tcp:127.0.0.1:"${ROSPINYIN_QMP_PORT}",server,nowait)
fi

# ---- 多实例参数（由 start-vm.sh 按 profile 注入；默认值保持 6080 兼容）----
# VNC display N 对应 TCP 5900+N。6080/6081/6082 分别用 display 1/2/3。
VNC_DISPLAY="${ROSPINYIN_VNC_DISPLAY:-1}"
VNC_PORT=$((5900 + VNC_DISPLAY))
MONITOR="${ROSPINYIN_MONITOR:-$VM_DIR/monitor.sock}"
VM_NAME="${ROSPINYIN_VM_NAME:-reactos-pinyin}"
SERIAL_LOG="${ROSPINYIN_SERIAL_LOG:-$LOG_DIR/rosdbg.log}"

# ---- 关键参数（与 PLAN.md 1.1 一致）----
# -accel kvm:tcg  有 /dev/kvm 用 KVM，否则自动回落 TCG
# -serial file    ReactOS 内核调试输出 (KDBG) 落地串口日志
# rtl8139 + SLIRP 用户网络: guest 访问宿主机用 10.0.2.2（传文件/下载用）
# usb-tablet: 无需 PS/2 捕获，VNC 指针绝对坐标定位
COMMON_ARGS=(
    -machine pc,accel=kvm:tcg
    -m 512
    -L "$QEMU_HOME/usr/share/qemu"
    -smp 1
    -device rtl8139,netdev=n0
    -netdev user,id=n0
    -device usb-tablet
    -usb
    -serial file:"$SERIAL_LOG"
    -monitor unix:"$MONITOR",server,nowait
    -vnc 127.0.0.1:"$VNC_DISPLAY"
    -name "$VM_NAME"
)
# QMP 追加到 COMMON_ARGS（未配置端口时为空数组，追加零元素）
if [ ${#QMP_ARG[@]} -gt 0 ]; then
    COMMON_ARGS+=("${QMP_ARG[@]}")
fi

# ---- 便捷函数 ----
# 用法: hmp <monitor命令>   例: hmp "info status" / hmp "screendump shot.ppm"
hmp() {
    local sock="$MONITOR"
    [ -S "$sock" ] || { echo "monitor.sock 不存在，VM 未启动？"; return 1; }
    printf '%s\n' "$1" | timeout 10 socat - unix-connect:"$sock" 2>/dev/null \
        || printf '%s\n' "$1" | timeout 10 nc -U "$sock"
}

# HMP 截屏: hmp_screendump <输出ppm路径>  (随后可用 ffmpeg 转 png)
hmp_screendump() {
    hmp "screendump $1" >/dev/null
}
