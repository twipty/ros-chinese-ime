#!/usr/bin/env bash
# start-libernt.sh - 在本机启动 LiberNT amd64 预装盘（QEMU + noVNC + HTTP/FTP 分发）
#
# 用法:
#   ./start-libernt.sh              启动/补齐服务（幂等）
#   ./start-libernt.sh status       只看状态
#   ./start-libernt.sh stop         只停本 VM（不动 noVNC/HTTP/FTP/其它 VM）
#   ./start-libernt.sh reset        停 VM 并丢弃工作盘差分，下次从干净基底重启
#   ./start-libernt.sh snapshot <名> 停 VM 并把当前工作盘压成独立快照
#                                   （snapshots/libernt-amd64-<名>.qcow2）
#   ./start-libernt.sh restore <名>  停 VM 并丢弃工作盘，用该快照重建差分（回到快照时刻）
#
# 端口/角色:
#   LiberNT amd64  磁盘 libernt-amd64.qcow2（基于官方 raw img 的 qcow2 差分）
#   VNC 127.0.0.1:5905  noVNC 0.0.0.0:6084
#   QMP 127.0.0.1:6614  （owner 2026-12-08 授权注入；用 m0/vm/qmp.py --port 6614 --inject）
#   注意：6083 / 5904 属于 m0/vm/haiku/，不要占用。
#   HTTP 0.0.0.0:8000 (root=m0/share)  FTP 0.0.0.0:2121 (root=m0/vm/uploads)
#
# 约束：QMP 注入仅在本机 owner 已授权的 LiberNT T0 范围内使用；其它 profile
# 的默认纪律仍是 qmp.py 只读，注入必须显式 --inject。
set -euo pipefail

VM_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
LIB_DIR="$VM_DIR/libernt"
SHARE_DIR="$(cd "$VM_DIR/../share" && pwd)"
LOG_DIR="$LIB_DIR/logs"
mkdir -p "$LOG_DIR"

PYTHON="${PYTHON:-/home/twipty/.workbuddy/binaries/python/envs/default/bin/python}"
QEMU_HOME="${QEMU_HOME:-/home/twipty/.workbuddy/binaries/qemu-user}"
QEMU="$QEMU_HOME/usr/bin/qemu-system-x86_64"
QEMU_IMG="$QEMU_HOME/usr/bin/qemu-img"
export LD_LIBRARY_PATH="$QEMU_HOME/usr/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"

# Baseline is named by build (2026-12-15: everything older than the 2026-12-09
# 4b393a4 build was purged). See snapshots/libernt-amd64-base-<build>.ver.txt.
BASE="${BASE:-$LIB_DIR/snapshots/libernt-amd64-base-4b393a4.qcow2}"
LIVE="$LIB_DIR/libernt-amd64.qcow2"
SNAPDIR="$LIB_DIR/snapshots"
SNAP_NAME="${2:-}"
PROFILE=6084
VNC_DISPLAY=5
VNC_PORT=$((5900 + VNC_DISPLAY))
NOVNC_PORT="$PROFILE"
QMP_PORT=6614
MONITOR="$LOG_DIR/monitor-6084.sock"
PIDFILE="$LOG_DIR/qemu-6084.pid"
QEMU_OUT="$LOG_DIR/qemu-6084.out"
SERIAL_LOG="$LOG_DIR/serial-6084.log"

ACTION="${1:-start}"
case "$ACTION" in
    start|status|stop|reset) ;;
    snapshot|restore)
        [ -n "$SNAP_NAME" ] || { echo "用法: $0 $ACTION <快照名>" >&2; exit 2; }
        ;;
    *) echo "用法: $0 [start|status|stop|reset|snapshot <名>|restore <名>]" >&2; exit 2 ;;
esac

port_open() {
    "$PYTHON" - "$1" <<'PY'
import socket, sys
s = socket.socket()
s.settimeout(0.3)
try:
    rc = s.connect_ex(("127.0.0.1", int(sys.argv[1])))
finally:
    s.close()
sys.exit(0 if rc == 0 else 1)
PY
}

qemu_running() {
    pgrep -f "[q]emu-system-x86_64.*libernt-amd64.qcow2" >/dev/null 2>&1
}

qemu_pid() {
    pgrep -f "[q]emu-system-x86_64.*libernt-amd64.qcow2" | head -1
}

launch() {  # launch <pidfile> <logfile> <cmd...>
    local pidfile="$1" logfile="$2"; shift 2
    # QEMU 会在会话 shell 退出时收到 SIGHUP；用 setsid 独立会话避免被收走。
    setsid "$@" >"$logfile" 2>&1 &
    echo $! >"$pidfile"
}

prepare_disk() {
    [ -f "$BASE" ] || { echo "[prepare] 缺少基底盘 $BASE，请先按 README.md 转换官方 img" >&2; return 1; }
    if [ ! -f "$LIVE" ]; then
        "$QEMU_IMG" create -f qcow2 -F qcow2 -b "$BASE" "$LIVE" >/dev/null
        echo "[prepare] 已创建差分工作盘 $LIVE"
    fi
}

status() {
    if qemu_running; then echo "QEMU   : running (pid $(qemu_pid))"; else echo "QEMU   : STOPPED"; fi
    if port_open "$VNC_PORT"; then echo "VNC    : 127.0.0.1:$VNC_PORT LISTEN"; else echo "VNC    : STOPPED"; fi
    if port_open "$NOVNC_PORT"; then echo "noVNC  : 0.0.0.0:$NOVNC_PORT LISTEN"; else echo "noVNC  : STOPPED"; fi
    if port_open "$QMP_PORT"; then echo "QMP    : 127.0.0.1:$QMP_PORT LISTEN"; else echo "QMP    : STOPPED"; fi
    if port_open 8000; then echo "HTTP   : 0.0.0.0:8000 LISTEN (root=$SHARE_DIR)"; else echo "HTTP   : STOPPED"; fi
    if port_open 2121; then echo "FTP    : 0.0.0.0:2121 LISTEN (root=$VM_DIR/uploads)"; else echo "FTP    : STOPPED"; fi
}

stop_vm() {
    local pid=""
    if [ -f "$PIDFILE" ]; then
        candidate="$(cat "$PIDFILE")"
        # 陈旧 pidfile 常见于 guest 自行关机：进程已消失，别让 /proc 读取在最外层报错。
        if [ -d "/proc/$candidate" ] &&
           tr '\0' ' ' <"/proc/$candidate/cmdline" 2>/dev/null | grep -q 'qemu-system-x86_64'; then
            pid="$candidate"
        fi
    fi
    if [ -z "$pid" ] && qemu_running; then
        pid="$(qemu_pid)"
        echo "[stop] pidfile 不可用，按磁盘名回退定位 pid=$pid"
    fi
    if [ -n "$pid" ]; then
        kill "$pid" && echo "[stop] LiberNT QEMU pid=$pid 已停止"
    else
        echo "[stop] LiberNT QEMU 未在运行"
    fi
}

case "$ACTION" in
    status)
        echo "[status] profile=$PROFILE disk=libernt-amd64.qcow2"
        status
        exit 0
        ;;
    stop)
        stop_vm
        status
        exit 0
        ;;
    reset)
        stop_vm
        [ -f "$LIVE" ] && rm -f "$LIVE" && echo "[reset] 已丢弃差分工作盘"
        prepare_disk
        echo "[reset] 下次启动回到干净基底"
        exit 0
        ;;
    snapshot)
        stop_vm
        mkdir -p "$SNAPDIR"
        snap="$SNAPDIR/libernt-amd64-$SNAP_NAME.qcow2"
        [ -f "$snap" ] && { echo "[snapshot] 快照已存在: $snap（换名或先删除）" >&2; exit 1; }
        # 压平成一个不依赖基底/差分的独立盘，避免快照链日后被 reset 弄断。
        echo "[snapshot] 压平 $LIVE -> $snap"
        "$QEMU_IMG" convert -c -O qcow2 "$LIVE" "$snap"
        echo "[snapshot] 完成 $(du -h "$snap" | cut -f1)  恢复: $0 restore $SNAP_NAME"
        exit 0
        ;;
    restore)
        snap="$SNAPDIR/libernt-amd64-$SNAP_NAME.qcow2"
        [ -f "$snap" ] || {
            echo "[restore] 没有快照 $SNAP_NAME；现有: $(ls "$SNAPDIR" 2>/dev/null | tr '\n' ' ')" >&2
            exit 1
        }
        stop_vm
        rm -f "$LIVE"
        "$QEMU_IMG" create -f qcow2 -F qcow2 -b "$snap" "$LIVE" >/dev/null
        echo "[restore] 已用快照 $SNAP_NAME 重建工作盘，下次启动即回到该时刻"
        exit 0
        ;;
    start)
        ;;
esac

prepare_disk

# ---- 1. QEMU ----
if qemu_running; then
    echo "[start] LiberNT QEMU 已在运行，跳过"
else
    if [ -S "$MONITOR" ]; then
        rm -f "$MONITOR"
        echo "[start] 已清理陈旧 monitor: $MONITOR"
    fi
    echo "[start] 启动 LiberNT amd64（磁盘=$LIVE，VNC=127.0.0.1:$VNC_PORT）"
    launch "$PIDFILE" "$QEMU_OUT" \
        "$QEMU" \
        -machine pc,accel=kvm:tcg \
        -m 2048 -smp 2 \
        -L "$QEMU_HOME/usr/share/qemu" \
        -device e1000e,netdev=n0 \
        -netdev user,id=n0 \
        -usb -device usb-tablet \
        -serial file:"$SERIAL_LOG" \
        -monitor unix:"$MONITOR",server,nowait \
        -qmp tcp:127.0.0.1:"$QMP_PORT",server,nowait \
        -vnc 127.0.0.1:"$VNC_DISPLAY" \
        -name libernt-amd64 \
        -boot c \
        -cdrom "$VM_DIR/tools.iso" \
        -drive file="$LIVE",format=qcow2,if=ide,index=0,media=disk
    for _ in $(seq 1 30); do
        qemu_running && break
        sleep 1
    done
    qemu_running || { echo "[start] QEMU 启动失败，见 $QEMU_OUT" >&2; exit 1; }
fi

# ---- 2. noVNC 桥 ----
if port_open "$NOVNC_PORT"; then
    echo "[start] noVNC 桥 $NOVNC_PORT 已在运行，跳过"
else
    echo "[start] 启动 noVNC 桥 $NOVNC_PORT -> 127.0.0.1:$VNC_PORT"
    ( cd "$VM_DIR" && launch "$LOG_DIR/websockify-6084.pid" "$LOG_DIR/websockify-6084.out" \
        "$PYTHON" -m websockify --web noVNC-1.5.0 "$NOVNC_PORT" "127.0.0.1:$VNC_PORT" )
    for _ in $(seq 1 20); do
        port_open "$NOVNC_PORT" && break
        sleep 0.5
    done
    port_open "$NOVNC_PORT" || { echo "[start] noVNC 桥启动失败，见 $LOG_DIR/websockify-6084.out" >&2; exit 1; }
fi

# ---- 3. HTTP 分发（guest 下载测试包）----
if port_open 8000; then
    echo "[start] HTTP 8000 已在运行，跳过"
else
    echo "[start] 启动 HTTP 8000（root=$SHARE_DIR）"
    ( cd "$SHARE_DIR" && launch "$LOG_DIR/http-8000.pid" "$LOG_DIR/http-8000.out" \
        "$PYTHON" -m http.server 8000 --bind 0.0.0.0 )
fi

# ---- 4. FTP 回传 ----
if port_open 2121; then
    echo "[start] FTP 2121 已在运行，跳过"
else
    echo "[start] 启动 FTP 2121（root=$VM_DIR/uploads）"
    ( cd "$VM_DIR" && launch "$LOG_DIR/ftp-2121.pid" "$LOG_DIR/ftp-2121.out" \
        "$PYTHON" ftp_receive.py )
fi

echo
echo "[status] profile=$PROFILE disk=libernt-amd64.qcow2"
status
echo
HOST_IP="$( { hostname -I 2>/dev/null || ip -4 -o addr show scope global 2>/dev/null | awk '{print $4}' | cut -d/ -f1 || true; } | awk 'NR==1 {print $1; exit}')"
echo "打开 noVNC: http://${HOST_IP:-<宿主机IP>}:$PROFILE/vnc.html"
echo "guest 下载: http://10.0.2.2:8000/    回传: ftp://10.0.2.2:2121"
echo "日志目录: $LOG_DIR"
