#!/usr/bin/env bash
# start-clone.sh - independent LiberNT test VM cloned from the frozen base snapshot.
# SPDX-License-Identifier: MIT
#
# Why: the 6084 VM is the owner's working machine and must not be used for
#      agent experiments. This clone has its own disk, ports and HTTP share.
#
#   VNC 127.0.0.1:5906   noVNC 0.0.0.0:6085   QMP 127.0.0.1:6615
#   HTTP 0.0.0.0:8001 (root=m0/share-clone)
#   No FTP: ginject returns results over its own TCP channel, not ftpput.
#
# Usage: start-clone.sh [start|status|stop|reset]
#   reset = stop + recreate the differential disk from the 2026-12-14 base.
set -euo pipefail

VM_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
LIB_DIR="$VM_DIR/libernt"
CLONE_DIR="$LIB_DIR/clone"
SHARE_DIR="$(cd "$VM_DIR/.." && pwd)/share-clone"
LOG_DIR="$LIB_DIR/logs"
mkdir -p "$CLONE_DIR" "$SHARE_DIR" "$LOG_DIR"

PYTHON="${PYTHON:-/home/twipty/.workbuddy/binaries/python/envs/default/bin/python}"
QEMU_HOME="${QEMU_HOME:-/home/twipty/.workbuddy/binaries/qemu-user}"
QEMU="$QEMU_HOME/usr/bin/qemu-system-x86_64"
QEMU_IMG="$QEMU_HOME/usr/bin/qemu-img"
export LD_LIBRARY_PATH="$QEMU_HOME/usr/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"

# Frozen baseline, named by build (see README §2.1 + <base>.ver.txt). Never modified here.
# 2026-12-15: switched from the 2026-10-13 (8e478a2) image to the 2026-12-09 CI build (4b393a4)
# that produced the T1 「你好」 acceptance. Override with BASE=/path/to.qcow2.
BASE="${BASE:-$LIB_DIR/snapshots/libernt-amd64-base-4b393a4-font.qcow2}"
BASE_VER_FILE="${BASE%.qcow2}.ver.txt"
[ -f "$BASE" ] || { echo "[base] 缺少基线: $BASE（重建见 README §2.1）" >&2; exit 1; }
LIVE="$CLONE_DIR/libernt-clone.qcow2"
VNC_DISPLAY=6
VNC_PORT=5906
NOVNC_PORT=6085
QMP_PORT=6615
HTTP_PORT=8001
MONITOR="$LOG_DIR/monitor-clone.sock"
PIDFILE="$LOG_DIR/qemu-clone.pid"
QEMU_OUT="$LOG_DIR/qemu-clone.out"
SERIAL_LOG="$LOG_DIR/serial-clone.log"

ACTION="${1:-start}"
case "$ACTION" in
    start|status|stop|reset) ;;
    *) echo "用法: $0 [start|status|stop|reset]" >&2; exit 2 ;;
esac

port_open() {
    "$PYTHON" - "$1" <<'PY'
import socket, sys
s = socket.socket(); s.settimeout(0.3)
try:
    rc = s.connect_ex(("127.0.0.1", int(sys.argv[1])))
finally:
    s.close()
sys.exit(0 if rc == 0 else 1)
PY
}

qemu_pid() {
    pgrep -f "[q]emu-system-x86_64.*libernt-clone.qcow2" | head -1
}

launch() {  # launch <pidfile> <logfile> <cmd...>
    local pidfile="$1" logfile="$2"; shift 2
    setsid "$@" >"$logfile" 2>&1 &
    echo $! >"$pidfile"
}

prepare_disk() {
    [ -f "$BASE" ] || { echo "[prepare] 缺少快照 $BASE" >&2; return 1; }
    if [ ! -f "$LIVE" ]; then
        "$QEMU_IMG" create -f qcow2 -F qcow2 -b "$BASE" "$LIVE" >/dev/null
        echo "[prepare] 已创建独立差分盘 $LIVE"
    fi
}

stop_vm() {
    local pid
    pid="$(qemu_pid || true)"
    if [ -n "$pid" ]; then
        kill "$pid" && echo "[stop] clone QEMU pid=$pid 已停止"
    else
        echo "[stop] clone QEMU 未在运行"
    fi
    rm -f "$PIDFILE" "$MONITOR"
}

status() {
    local pid; pid="$(qemu_pid || true)"
    if [ -n "$pid" ]; then echo "QEMU   : running (pid $pid)"; else echo "QEMU   : STOPPED"; fi
    for pair in "VNC:$VNC_PORT" "noVNC:$NOVNC_PORT" "QMP:$QMP_PORT" "HTTP:$HTTP_PORT"; do
        name="${pair%%:*}"; port="${pair##*:}"
        if port_open "$port"; then echo "$name    : 0.0.0.0:$port LISTEN"; else echo "$name    : STOPPED"; fi
    done
    echo "DISK   : $LIVE"
    echo "BASE   : $BASE"
    [ -f "$BASE_VER_FILE" ] && sed 's/^/         /' "$BASE_VER_FILE"
    echo "SHARE  : $SHARE_DIR"
}

case "$ACTION" in
    status) echo "[status] clone profile=6085"; status; exit 0 ;;
    stop)   stop_vm; status; exit 0 ;;
    reset)
        stop_vm
        [ -f "$LIVE" ] && rm -f "$LIVE"
        prepare_disk
        echo "[reset] 下次启动回到 $BASE 的干净状态"
        exit 0
        ;;
    start) ;;
esac

# Guard the QEMU-only ports. noVNC/HTTP are idempotent services and may still
# be running from a previous `reset` of this same clone.
for port in "$VNC_PORT" "$QMP_PORT"; do
    if port_open "$port"; then
        echo "[start] 端口 $port 已被占用；请先确认没有别的 VM 使用该端口" >&2
        exit 1
    fi
done

prepare_disk

# ---- 1. QEMU ----
echo "[start] 启动 clone（VNC 127.0.0.1:$VNC_PORT, QMP 127.0.0.1:$QMP_PORT）"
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
    -name libernt-clone \
    -boot c \
    -cdrom "$VM_DIR/tools.iso" \
    -drive file="$LIVE",format=qcow2,if=ide,index=0,media=disk
for _ in $(seq 1 30); do
    qemu_pid >/dev/null && break
    sleep 1
done
qemu_pid >/dev/null || { echo "[start] QEMU 启动失败，见 $QEMU_OUT" >&2; exit 1; }

# ---- 2. noVNC 桥（幂等）----
if port_open "$NOVNC_PORT"; then
    echo "[start] noVNC 桥 $NOVNC_PORT 已在运行，跳过"
else
    ( cd "$VM_DIR" && launch "$LOG_DIR/websockify-clone.pid" "$LOG_DIR/websockify-clone.out" \
        "$PYTHON" -m websockify --web noVNC-1.5.0 "$NOVNC_PORT" "127.0.0.1:$VNC_PORT" )
    for _ in $(seq 1 20); do
        port_open "$NOVNC_PORT" && break
        sleep 0.5
    done
    port_open "$NOVNC_PORT" || { echo "[start] noVNC 桥启动失败，见 $LOG_DIR/websockify-clone.out" >&2; exit 1; }
fi

# ---- 3. HTTP 分发（独立 share，绝不读写 6084 的 m0/share）----
if port_open "$HTTP_PORT"; then
    echo "[start] HTTP $HTTP_PORT 已在运行，跳过"
else
    ( cd "$SHARE_DIR" && launch "$LOG_DIR/http-clone.pid" "$LOG_DIR/http-clone.out" \
        "$PYTHON" -m http.server "$HTTP_PORT" --bind 0.0.0.0 )
fi

echo
status
echo
echo "打开 clone: http://<宿主机IP>:$NOVNC_PORT/vnc.html"
echo "guest 下载: http://10.0.2.2:$HTTP_PORT/"
