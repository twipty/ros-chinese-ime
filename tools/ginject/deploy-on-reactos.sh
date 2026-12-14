#!/usr/bin/env bash
# Stage the 32-bit ginject into a ReactOS guest (6080/6081/6082), run a script,
# collect the exchange. These profiles have no QMP: injection goes through
# guestctl.py (VNC RFB KeyEvent + HMP screendump), unlike the LiberNT path.
# SPDX-License-Identifier: MIT
#
# Usage:
#   tools/ginject/deploy-on-reactos.sh --profile 6080 \
#       --command "PING" --command "CONSOLE parent" --id r32-smoke-01
#   tools/ginject/deploy-on-reactos.sh --profile 6081 --script steps.txt
#
# Prerequisites: m0/vm/start-vm.sh <profile> start, a focused cmd window.
# The service dials the host at 10.0.2.2:<port>; no QEMU hostfwd is needed.
# Cleanup is left to the caller (guestctl typing is slow); use --no-cleanup to
# keep C:\GINJECT.EXE and C:\GINJECT.LOG for inspection.

set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
CLIENT="$REPO_ROOT/m0/vm/ginject.py"
GUESTCTL="$REPO_ROOT/m0/vm/guestctl.py"
SHARE="$REPO_ROOT/m0/share"
EVIDENCE_ROOT="$REPO_ROOT/m0/vm/evidence/ginject-reactos"

PROFILE="6080"
PORT=6627
HTTP_PORT=8000
ID=""
TIMEOUT_S=150
GAP=0.3
SCRIPT=""
COMMANDS=()

while [ $# -gt 0 ]; do
    case "$1" in
        --profile) PROFILE="$2"; shift 2 ;;
        --port) PORT="$2"; shift 2 ;;
        --http-port) HTTP_PORT="$2"; shift 2 ;;
        --share) SHARE="$2"; shift 2 ;;
        --evidence-root) EVIDENCE_ROOT="$2"; shift 2 ;;
        --id) ID="$2"; shift 2 ;;
        --timeout) TIMEOUT_S="$2"; shift 2 ;;
        --gap) GAP="$2"; shift 2 ;;
        --script) SCRIPT="$2"; shift 2 ;;
        --command) COMMANDS+=("$2"); shift 2 ;;
        -h|--help) sed -n '2,22p' "${BASH_SOURCE[0]}"; exit 0 ;;
        *) echo "unknown argument: $1" >&2; exit 2 ;;
    esac
done

[ -z "$ID" ] && ID="$(date +%Y%m%d-%H%M%S)"
EVIDENCE="$EVIDENCE_ROOT/$ID"

say() { printf '[ginject32] %s\n' "$*"; }
die() { printf '[ginject32] ERROR: %s\n' "$*" >&2; exit 1; }

EXE="$REPO_ROOT/build-cross/tools/ginject/ginject.exe"
[ -f "$EXE" ] || die "$EXE 不存在，先跑 win32-cross 构建（见 presets/i686-w64-mingw32.cmake）"
[ -f "$CLIENT" ] || die "找不到 $CLIENT"
[ -f "$GUESTCTL" ] || die "找不到 $GUESTCTL"
[ -n "$SCRIPT" ] || [ "${#COMMANDS[@]}" -gt 0 ] || die "至少给一个 --command 或 --script"

mkdir -p "$SHARE" "$EVIDENCE"

# 32-bit build is a distinct filename so a 6084 share never mixes architectures.
cp -f "$EXE" "$SHARE/ginject32.exe"
{
    echo "@echo off"
    echo "C:"
    echo "cd \\"
    echo "D:\\WGET.EXE http://10.0.2.2:$HTTP_PORT/ginject32.exe -O C:\\GINJECT.EXE"
    echo "start C:\\GINJECT.EXE --connect 10.0.2.2:$PORT --log C:\\GINJECT.LOG"
} | sed 's/$/\r/' > "$SHARE/gi32-run.bat"

CMDS_FILE="$EVIDENCE/commands.txt"
if [ -n "$SCRIPT" ]; then
    grep -vE '^[[:space:]]*(#|$)' "$SCRIPT" > "$CMDS_FILE"
fi
for c in "${COMMANDS[@]}"; do printf '%s\n' "$c" >> "$CMDS_FILE"; done

say "命令序列："
sed 's/^/  /' "$CMDS_FILE"

python3 "$CLIENT" serve --port "$PORT" --script "$CMDS_FILE" \
    --timeout "$TIMEOUT_S" --gap "$GAP" --out "$EVIDENCE/exchange.txt" \
    > "$EVIDENCE/host.out" 2>&1 &
listener_pid=$!
sleep 2

say "通过 guestctl 注入启动命令（前台必须是 cmd）"
# Empty Enter first, then a leading space: the VNC path eats the first
# character now and then (same quirk run-on-guest.sh documents), and without
# the guard cmd sees " d:\wget.exe" as an invalid command name.
python3 "$GUESTCTL" --profile "$PROFILE" --human key ret >/dev/null 2>&1 || true
sleep 1
python3 "$GUESTCTL" --profile "$PROFILE" --human \
    text " d:\\wget.exe http://10.0.2.2:$HTTP_PORT/gi32-run.bat && gi32-run.bat" \
    > "$EVIDENCE/inject.out" 2>&1 || true

deadline=$(( $(date +%s) + TIMEOUT_S + 15 ))
while kill -0 "$listener_pid" 2>/dev/null; do
    if [ "$(date +%s)" -ge "$deadline" ]; then
        kill "$listener_pid" 2>/dev/null || true
        cat "$EVIDENCE/host.out" >&2
        die "超时：guest 没有回连（检查前台 cmd / HTTP $HTTP_PORT / guestctl 注入）"
    fi
    sleep 1
done
wait "$listener_pid" || rc=$?
rc=${rc:-0}

echo
echo "---- EXCHANGE ----"
cat "$EVIDENCE/exchange.txt" 2>/dev/null || echo "(没有 exchange.txt)"
echo "------------------"
say "证据目录：${EVIDENCE_ROOT#${REPO_ROOT}/}/$ID"
exit "$rc"
