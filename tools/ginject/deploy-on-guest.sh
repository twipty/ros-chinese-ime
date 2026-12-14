#!/usr/bin/env bash
# Stage ginject.exe into a test guest, run a command script, collect the exchange.
# SPDX-License-Identifier: MIT
#
# Host                                     Guest (6084 by default)
# ----                                     ------------------------
# ginject.py serve  <-- TCP 10.0.2.2:PORT -- ginject.exe --connect 10.0.2.2:PORT
#   reads --command/--script                   uses native SendInput/mouse_event
#   writes <id>/exchange.txt
#
# The guest dials the host, so no QEMU hostfwd and no VM restart are needed:
# QEMU user networking already reaches the host at 10.0.2.2. One QMP injection
# starts everything; every subsequent step goes over the control channel with
# byte-exact replies instead of typed commands.
#
# Usage:
#   tools/ginject/deploy-on-guest.sh --command "PING" --command "KEY n" --id smoke-01
#   tools/ginject/deploy-on-guest.sh --script steps.txt --id seq-01
#   tools/ginject/deploy-on-guest.sh --script steps.txt --port 6624 --no-cleanup
#
# Prerequisites: the target VM's start script (start-libernt.sh for 6084, or
# start-clone.sh for the isolated clone), a focused cmd window in that guest.
# QUIT is appended automatically so the service exits. For the clone pass
# --qmp-port 6615 --http-port 8001 --share <repo>/m0/share-clone.

set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
EXE="$REPO_ROOT/build-cross64/tools/ginject/ginject.exe"
CLIENT="$REPO_ROOT/m0/vm/ginject.py"
SHARE="$REPO_ROOT/m0/share"
EVIDENCE_ROOT="$REPO_ROOT/m0/vm/libernt/evidence/ginject"
QMP="$REPO_ROOT/m0/vm/qmp.py"
QMP_PORT=6614
HTTP_PORT=8000

PORT=6623
ID=""
TIMEOUT_S=90
GAP=0
DO_CLEANUP=1
SCRIPT=""
COMMANDS=()

while [ $# -gt 0 ]; do
    case "$1" in
        --port) PORT="$2"; shift 2 ;;                 # host <-> guest control port
        --qmp-port) QMP_PORT="$2"; shift 2 ;;
        --http-port) HTTP_PORT="$2"; shift 2 ;;
        --share) SHARE="$2"; shift 2 ;;
        --evidence-root) EVIDENCE_ROOT="$2"; shift 2 ;;
        --id) ID="$2"; shift 2 ;;
        --timeout) TIMEOUT_S="$2"; shift 2 ;;
        --gap) GAP="$2"; shift 2 ;;
        --script) SCRIPT="$2"; shift 2 ;;
        --command) COMMANDS+=("$2"); shift 2 ;;
        --no-cleanup) DO_CLEANUP=0; shift ;;
        -h|--help) sed -n '2,34p' "${BASH_SOURCE[0]}"; exit 0 ;;
        *) echo "unknown argument: $1" >&2; exit 2 ;;
    esac
done

[ -z "$ID" ] && ID="$(date +%Y%m%d-%H%M%S)"
EVIDENCE="$EVIDENCE_ROOT/$ID"

say() { printf '[ginject] %s\n' "$*"; }
die() { printf '[ginject] ERROR: %s\n' "$*" >&2; exit 1; }

[ -f "$EXE" ] || die "$EXE 不存在，先跑：cmake --build --preset win64-cross --target ginject"
[ -f "$CLIENT" ] || die "找不到 $CLIENT"
[ -f "$QMP" ] || die "找不到 $QMP"
[ -n "$SCRIPT" ] || [ "${#COMMANDS[@]}" -gt 0 ] || die "至少给一个 --command 或 --script"
if ! python3 - "$QMP_PORT" <<'PY'
import socket, sys
s = socket.socket(); s.settimeout(1.0)
try:
    s.connect(("127.0.0.1", int(sys.argv[1])))
except OSError:
    sys.exit(1)
finally:
    s.close()
PY
then
    die "QMP 端口 $QMP_PORT 不通：先跑对应 VM 的启动脚本（start-libernt.sh / start-clone.sh）"
fi
curl -fsS --max-time 2 -o /dev/null "http://127.0.0.1:$HTTP_PORT/" 2>/dev/null \
    || die "HTTP $HTTP_PORT 不通：对应 VM 的分发服务还没起"

mkdir -p "$SHARE" "$EVIDENCE"

# Build the exact command list in one place: the listener and the evidence log
# must agree with what was actually sent.
CMDS_FILE="$EVIDENCE/commands.txt"
if [ -n "$SCRIPT" ]; then
    grep -vE '^[[:space:]]*(#|$)' "$SCRIPT" > "$CMDS_FILE"
fi
for c in "${COMMANDS[@]}"; do printf '%s\n' "$c" >> "$CMDS_FILE"; done
# RESTORE hands focus back to the cmd that launched the service, so the
# cleanup injection below cannot land in Notepad or the app under test.
printf 'RESTORE\nQUIT\n' >> "$CMDS_FILE"

say "命令序列（RESTORE/QUIT 自动追加）："
sed 's/^/  /' "$CMDS_FILE"

# ---------------------------------------------------------------- stage files
cp -f "$EXE" "$SHARE/ginject.exe"
# CRLF by contract: a label/goto loop is not used here, but the guest cmd is
# still happier with the native line ending (2026-12-14 harness lesson).
{
    echo "@echo off"
    echo "C:"
    echo "cd \\"
    echo "D:\\WGET.EXE http://10.0.2.2:$HTTP_PORT/ginject.exe -O C:\\GINJECT.EXE"
    # Run in-line, NOT via `start`: `start` reparents the process, so
    # AttachConsole(ATTACH_PARENT_PROCESS) fails afterwards (pid=-1, err=87) and
    # CONSOLE cannot read cmd's buffer. ginject is a GUI-subsystem binary, so
    # running it in the foreground of this batch does not create or steal a
    # console — the batch simply resumes when QUIT arrives.
    echo "C:\\GINJECT.EXE --connect 10.0.2.2:$PORT --log C:\\GINJECT.LOG"
} | sed 's/$/\r/' > "$SHARE/gi-run.bat"

# -------------------------------------------------------------- host listener
python3 "$CLIENT" serve --port "$PORT" --script "$CMDS_FILE" \
    --timeout "$TIMEOUT_S" --gap "$GAP" --out "$EVIDENCE/exchange.txt" \
    > "$EVIDENCE/host.out" 2>&1 &
listener_pid=$!

cleanup() {
    if kill -0 "$listener_pid" 2>/dev/null; then
        kill "$listener_pid" 2>/dev/null || true
        wait "$listener_pid" 2>/dev/null || true
    fi
    rm -f "$SHARE/ginject.exe" "$SHARE/gi-run.bat"
}
trap cleanup EXIT

# --------------------------------------------------------------------- inject
inject_type() {
    # Empty Enter absorbs the eaten-first-character quirk (2026-12-08).
    python3 "$QMP" --port "$QMP_PORT" --inject key ret >/dev/null
    python3 "$QMP" --port "$QMP_PORT" --inject type " $1" >/dev/null
    python3 "$QMP" --port "$QMP_PORT" --inject key ret >/dev/null
}

say "注入启动（guest 前台必须是 cmd）"
inject_type "d:\\wget.exe http://10.0.2.2:$HTTP_PORT/gi-run.bat && gi-run.bat"

# -------------------------------------------------------------------- collect
say "等待 guest 回连并执行（最多 ${TIMEOUT_S}s）"
deadline=$(( $(date +%s) + TIMEOUT_S + 10 ))
while kill -0 "$listener_pid" 2>/dev/null; do
    if [ "$(date +%s)" -ge "$deadline" ]; then
        cat "$EVIDENCE/host.out" >&2
        die "超时：guest 没有回连；检查前台 cmd、HTTP $HTTP_PORT、防火墙"
    fi
    sleep 1
done
wait "$listener_pid" || rc=$?
rc=${rc:-0}

if [ "$DO_CLEANUP" -eq 1 ]; then
    inject_type "del c:\\ginject.exe c:\\gi-run.bat c:\\ginject.log" || true
else
    say "--no-cleanup：C:\\GINJECT.EXE 与 C:\\GINJECT.LOG 留在 guest 上"
fi

# --------------------------------------------------------------------- report
echo
echo "---- EXCHANGE ----"
cat "$EVIDENCE/exchange.txt" 2>/dev/null || echo "(没有 exchange.txt)"
echo "------------------"
say "证据目录：${EVIDENCE_ROOT#${REPO_ROOT}/}/$ID"
exit "$rc"
