#!/usr/bin/env bash
# start-vm.sh - 一键拉起 6080/6081/6082 ReactOS VM（QEMU + noVNC 桥 + HTTP/FTP）
#
# 用法:
#   ./start-vm.sh              默认 6080，启动所有缺失服务（幂等，可重复运行）
#   ./start-vm.sh 6081         启动 nightly 验收机
#   ./start-vm.sh 6082 start   启动 stable 验收机
#   ./start-vm.sh 6081 status  只看这台机器相关服务的状态
#   ./start-vm.sh 6081 stop    只停这台机器的 QEMU（不动 noVNC/HTTP/FTP/其它 VM）
#   ./start-vm.sh status       兼容旧写法，等价于 6080 status
#
# profile 对应关系:
#   6080  开发机          reactos.qcow2           VNC 5901  noVNC 6080
#   6081  nightly 验收机  reactos-nightly.qcow2   VNC 5902  noVNC 6081
#   6082  stable 验收机   reactos-stable.qcow2    VNC 5903  noVNC 6082
#
# HTTP 8000 与 FTP 2121 为三机共享通道，幂等启动，stop 不会关闭它们。
# 本脚本只负责 VM 生命周期与服务编排；键鼠注入请用 guestctl.py（2026-12-07 起三台放开）。
set -euo pipefail

VM_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SHARE_DIR="$(cd "$VM_DIR/../share" && pwd)"
LOG_DIR="$VM_DIR/logs"
PYTHON="${PYTHON:-/home/twipty/.workbuddy/binaries/python/envs/default/bin/python}"
mkdir -p "$LOG_DIR"

# ---- 参数解析：先 profile 后 action，同时兼容旧的单参数写法 ----
PROFILE=6080
ACTION=start
case "${1:-}" in
    6080|6081|6082) PROFILE="$1"; ACTION="${2:-start}" ;;
    start|status|stop) ACTION="$1" ;;
    "") ;;
    *) echo "用法: $0 [6080|6081|6082] [start|status|stop]" >&2; exit 2 ;;
esac
case "$ACTION" in
    start|status|stop) ;;
    *) echo "用法: $0 [6080|6081|6082] [start|status|stop]" >&2; exit 2 ;;
esac

case "$PROFILE" in
    6080) HDD_NAME=reactos.qcow2;         VNC_DISPLAY=1; MONITOR_NAME=monitor.sock;      VM_NAME=reactos-pinyin;     LOG_SUFFIX= ; QMP_PORT=6610 ;;
    6081) HDD_NAME=reactos-nightly.qcow2; VNC_DISPLAY=2; MONITOR_NAME=monitor-6081.sock; VM_NAME=reactos-pinyin-6081; LOG_SUFFIX=-6081; QMP_PORT=6612 ;;
    6082) HDD_NAME=reactos-stable.qcow2;  VNC_DISPLAY=3; MONITOR_NAME=monitor-6082.sock; VM_NAME=reactos-pinyin-6082; LOG_SUFFIX=-6082; QMP_PORT=6611 ;;
esac
HDD="$VM_DIR/$HDD_NAME"
VNC_PORT=$((5900 + VNC_DISPLAY))
NOVNC_PORT="$PROFILE"
MONITOR="$VM_DIR/$MONITOR_NAME"
SERIAL_LOG="$LOG_DIR/rosdbg${LOG_SUFFIX}.log"
PIDFILE="$LOG_DIR/qemu-${PROFILE}.pid"
QEMU_OUT="$LOG_DIR/qemu-${PROFILE}.out"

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

# 用磁盘名区分实例，避免 stop 6081 时误杀 6080
qemu_running() {
    pgrep -f "[q]emu-system-i386.*${HDD_NAME}" >/dev/null 2>&1
}

qemu_pid() {
    pgrep -f "[q]emu-system-i386.*${HDD_NAME}" | head -1
}

launch() {  # launch <pidfile> <logfile> <cmd...>
    local pidfile="$1" logfile="$2"; shift 2
    nohup "$@" >"$logfile" 2>&1 &
    echo $! >"$pidfile"
}

status() {
    if qemu_running; then echo "QEMU   : running (pid $(qemu_pid))"; else echo "QEMU   : STOPPED"; fi
    if port_open "$VNC_PORT"; then echo "VNC    : 127.0.0.1:$VNC_PORT LISTEN"; else echo "VNC    : STOPPED"; fi
    if port_open "$NOVNC_PORT"; then echo "noVNC  : 0.0.0.0:$NOVNC_PORT LISTEN"; else echo "noVNC  : STOPPED"; fi
    if port_open 8000; then echo "HTTP   : 0.0.0.0:8000 LISTEN (root=$SHARE_DIR)"; else echo "HTTP   : STOPPED"; fi
    if port_open 2121; then echo "FTP    : 0.0.0.0:2121 LISTEN (root=$VM_DIR/uploads)"; else echo "FTP    : STOPPED"; fi
}

case "$ACTION" in
status)
    echo "[status] profile=$PROFILE disk=$HDD_NAME"
    status
    exit 0
    ;;
stop)
    pid=""
    if [ -f "$PIDFILE" ]; then
        candidate="$(cat "$PIDFILE")"
        if tr '\0' ' ' <"/proc/$candidate/cmdline" 2>/dev/null | grep -q 'qemu-system-i386'; then
            pid="$candidate"
        fi
    fi
    if [ -z "$pid" ] && qemu_running; then
        pid="$(qemu_pid)"
        echo "[stop] pidfile 不可用，按磁盘名回退定位 pid=$pid"
    fi
    if [ -n "$pid" ]; then
        kill "$pid" && echo "[stop] $PROFILE QEMU pid=$pid 已停止"
    else
        echo "[stop] $PROFILE 的 QEMU 未在运行"
    fi
    status
    exit 0
    ;;
start)
    ;;
esac

# ---- 1. QEMU ----
if qemu_running; then
    echo "[start] $PROFILE QEMU 已在运行，跳过"
else
    # 上次异常退出可能留下陈旧 monitor socket，QEMU 会因无法 bind 而启动失败
    if [ -S "$MONITOR" ]; then
        rm -f "$MONITOR"
        echo "[start] 已清理陈旧 monitor: $MONITOR"
    fi
    echo "[start] 启动 $PROFILE QEMU（磁盘=$HDD，VNC=127.0.0.1:$VNC_PORT）"
    export ROSPINYIN_HDD="$HDD"
    export ROSPINYIN_VNC_DISPLAY="$VNC_DISPLAY"
    export ROSPINYIN_MONITOR="$MONITOR"
    export ROSPINYIN_VM_NAME="$VM_NAME"
    export ROSPINYIN_SERIAL_LOG="$SERIAL_LOG"
    export ROSPINYIN_QMP_PORT="$QMP_PORT"
    launch "$PIDFILE" "$QEMU_OUT" "$VM_DIR/run-reactos.sh"
    for _ in $(seq 1 30); do
        qemu_running && break
        sleep 1
    done
    qemu_running || { echo "[start] QEMU 启动失败，见 $QEMU_OUT" >&2; exit 1; }
fi

# ---- 2. noVNC 桥（$NOVNC_PORT -> $VNC_PORT）----
if port_open "$NOVNC_PORT"; then
    echo "[start] noVNC 桥 $NOVNC_PORT 已在运行，跳过"
else
    echo "[start] 启动 noVNC 桥 $NOVNC_PORT -> 127.0.0.1:$VNC_PORT"
    ( cd "$VM_DIR" && launch "$LOG_DIR/websockify-${PROFILE}.pid" "$LOG_DIR/websockify-${PROFILE}.out" \
        "$PYTHON" -m websockify --web noVNC-1.5.0 "$NOVNC_PORT" "127.0.0.1:$VNC_PORT" )
    for _ in $(seq 1 20); do
        port_open "$NOVNC_PORT" && break
        sleep 0.5
    done
    port_open "$NOVNC_PORT" || { echo "[start] noVNC 桥启动失败，见 $LOG_DIR/websockify-${PROFILE}.out" >&2; exit 1; }
fi

# ---- 3. HTTP 分发（guest 下载 ime / exe，三机共享）----
if port_open 8000; then
    echo "[start] HTTP 8000 已在运行，跳过"
else
    echo "[start] 启动 HTTP 8000（root=$SHARE_DIR）"
    ( cd "$SHARE_DIR" && launch "$LOG_DIR/http-8000.pid" "$LOG_DIR/http-8000.out" \
        "$PYTHON" -m http.server 8000 --bind 0.0.0.0 )
fi

# ---- 4. FTP 回传（guest 上传结果文件，三机共享）----
if port_open 2121; then
    echo "[start] FTP 2121 已在运行，跳过"
else
    echo "[start] 启动 FTP 2121（root=$VM_DIR/uploads）"
    ( cd "$VM_DIR" && launch "$LOG_DIR/ftp-2121.pid" "$LOG_DIR/ftp-2121.out" \
        "$PYTHON" ftp_receive.py )
fi

echo
echo "[status] profile=$PROFILE disk=$HDD_NAME"
status
echo
HOST_IP="$( { hostname -I 2>/dev/null || ip -4 -o addr show scope global 2>/dev/null | awk '{print $4}' | cut -d/ -f1 || true; } | awk 'NR==1 {print $1; exit}')"
echo "打开 noVNC: http://${HOST_IP:-<宿主机IP>}:$PROFILE/vnc.html"
echo "guest 下载: http://10.0.2.2:8000/    回传: ftp://10.0.2.2:2121"
echo "日志目录: $LOG_DIR"
