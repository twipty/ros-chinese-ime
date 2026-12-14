#!/usr/bin/env bash
# Deploy the TIP harness to the LiberNT guest (6084), run it, pull the log back.
# SPDX-License-Identifier: MIT
#
# Why this exists: every previous round copied the exe by hand and copied the
# log back by hand, which is how "the result we looked at" and "the binary we
# built" quietly diverge. This script makes the deployment mechanical:
#
#   host                                   guest (6084)
#   ----                                   ------------
#   build-cross64/.../rospinyin-tip-harness.exe
#     -> m0/share/rpth.exe     (HTTP 8000)  -> D:\WGET.EXE -> C:\RPTH.EXE
#     -> m0/share/rpth.bat                  -> start /wait, writes C:\HARNESS.LOG
#   m0/vm/uploads/HARNESS.LOG  (FTP 2121)  <- ftpput
#     -> m0/vm/libernt/evidence/tsf-t0/harness/<id>/
#
# Prerequisites (checked, not assumed):
#   - m0/vm/libernt/start-libernt.sh start has run: QMP 127.0.0.1:6614,
#     HTTP 8000 rooted at m0/share, FTP 2121 rooted at m0/vm/uploads;
#   - a cmd prompt is focused in the guest. Injection cannot switch focus, and
#     whatever window is in front receives the text - QMP focus follows the
#     foreground window (2026-12-08 lesson).
#
# Everything the guest keeps is deleted at the end (K7): the runner leaves no
# exe, bat, log or json behind.
#
# Usage:
#   tools/tip-harness/run-on-guest.sh                     # --keys a, evidence id auto
#   tools/tip-harness/run-on-guest.sh --keys "a,Shift+a" --layout 0804 --id shift-a
#   tools/tip-harness/run-on-guest.sh --dump-env --id env-01
#   tools/tip-harness/run-on-guest.sh --no-cleanup        # keep guest files for debugging

set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
EXE="$REPO_ROOT/build-cross64/tools/tip-harness/rospinyin-tip-harness.exe"
SHARE="$REPO_ROOT/m0/share"
UPLOADS="$REPO_ROOT/m0/vm/uploads"
EVIDENCE_ROOT="${EVIDENCE_ROOT:-$REPO_ROOT/m0/vm/libernt/evidence/tsf-t0/harness}"
QMP="$REPO_ROOT/m0/vm/qmp.py"
# 6614 = 6084 (owner's machine, never use for experiments);
# 6615 = the throwaway clone from start-clone.sh.
QMP_PORT="${QMP_PORT:-6614}"

KEYS="a"
ID=""
DUMP_ENV=0
ACTIVATE=0
WARM=0
TIM=0
LAYOUT=""
TIMEOUT_S=180
DO_CLEANUP=1

while [ $# -gt 0 ]; do
    case "$1" in
        --keys) KEYS="$2"; shift 2 ;;
        --id) ID="$2"; shift 2 ;;
        --dump-env) DUMP_ENV=1; shift ;;
        --activate) ACTIVATE=1; shift ;;
        --warm) WARM=1; shift ;;
        --tim) TIM=1; shift ;;
        --layout) LAYOUT="$2"; shift 2 ;;
        --timeout) TIMEOUT_S="$2"; shift 2 ;;
        --no-cleanup) DO_CLEANUP=0; shift ;;
        -h|--help) sed -n '2,40p' "${BASH_SOURCE[0]}"; exit 0 ;;
        *) echo "unknown argument: $1" >&2; exit 2 ;;
    esac
done

[ -z "$ID" ] && ID="$(date +%Y%m%d-%H%M%S)"

say() { printf '[harness] %s\n' "$*"; }
die() { printf '[harness] ERROR: %s\n' "$*" >&2; exit 1; }

# ---------------------------------------------------------------- preconditions
[ -f "$EXE" ] || die "$EXE 不存在，先跑：cmake --build --preset win64-cross --target rospinyin-tip-harness"
[ -f "$QMP" ] || die "找不到 $QMP"
if ! python3 - "$QMP_PORT" <<'PY'
import socket, sys
s = socket.socket()
s.settimeout(1.0)
try:
    s.connect(("127.0.0.1", int(sys.argv[1])))
except OSError:
    sys.exit(1)
finally:
    s.close()
PY
then
    die "QMP 端口 $QMP_PORT 不通：先跑 m0/vm/libernt/start-libernt.sh start"
fi
if ! curl -fsS --max-time 2 -o /dev/null "http://127.0.0.1:8000/" 2>/dev/null; then
    die "HTTP 8000 不通：start-libernt.sh 还没起（guest 靠这个取 exe）"
fi

# ------------------------------------------------------------------- stage files
mkdir -p "$SHARE" "$UPLOADS" "$EVIDENCE_ROOT/$ID"
cp -f "$EXE" "$SHARE/rpth.exe"

# Relative names, and the batch cd's to C:\ first. The guest ftp.exe eats the
# backslash in `put C:\HARNESS.LOG` and asks for `C:HARNESS.LOG` (owner catch,
# 2026-12-14), so no local path in the upload script may contain one.
ARGS="--log HARNESS.LOG --json HARNESS.JSN"
# `[ ... ] && ARGS=...` would return 1 when no layout was asked for, and
# `set -e` would then abort the run before the batch file is even written.
if [ -n "$LAYOUT" ]; then
    ARGS="$ARGS --layout $LAYOUT"
fi
if [ "$ACTIVATE" -eq 1 ]; then
    ARGS="$ARGS --activate"
fi
if [ "$WARM" -eq 1 ]; then
    ARGS="$ARGS --warm"
fi
if [ "$TIM" -eq 1 ]; then
    ARGS="$ARGS --tim"
fi
if [ "$DUMP_ENV" -eq 1 ]; then
    ARGS="$ARGS --dump-env"
else
    ARGS="$ARGS --keys \"$KEYS\""
fi

# The upload script is written HERE, not on the guest (owner, 2026-12-14):
# `echo put C:\HARNESS.LOG` in a guest batch loses the backslash by the time
# ftp.exe parses it and asks for `C:HARNESS.LOG`. A host-side file is
# byte-exact, and the batch only has to `ftp -n < C:\UP.TXT`.
{
    echo "open 10.0.2.2 2121"
    echo "user anonymous anonymous"
    echo "binary"
    echo "put HARNESS.LOG HARNESS.LOG"
    echo "put HARNESS.JSN HARNESS.JSN"
    echo "bye"
} | sed 's/$/\r/' > "$SHARE/up.txt"

# The guest batch is line-oriented on purpose: typing a long compound command
# into a cmd prompt loses the first character now and then (2026-12-08), while a
# batch file is transferred byte-exact over HTTP.
{
    echo "@echo off"
    echo "C:"
    echo "cd \\"
    echo "del HARNESS.LOG >nul 2>&1"
    echo "del HARNESS.JSN >nul 2>&1"
    echo "D:\\WGET.EXE http://10.0.2.2:8000/rpth.exe -O C:\\RPTH.EXE"
    echo "D:\\WGET.EXE http://10.0.2.2:8000/up.txt -O C:\\UP.TXT"
    # `start /wait` does NOT wait for a GUI image on LiberNT: it returns as soon
    # as the process is created, so the upload ran before the harness had even
    # written its first log line (2026-12-14, R3 evidence run 1). Poll for the
    # json instead -- the harness writes it right before exiting -- and only
    # then upload. PING is the only delay primitive the guest cmd ships.
    echo "start C:\\RPTH.EXE $ARGS"
    echo ":rpth_wait"
    echo "if exist HARNESS.JSN goto rpth_up"
    echo "ping -n 2 127.0.0.1 >nul"
    echo "goto rpth_wait"
    echo ":rpth_up"
    # One extra beat: the json is flushed before the process fully exits.
    echo "ping -n 3 127.0.0.1 >nul"
    echo "ftp -n < C:\\UP.TXT"
    echo "del C:\\UP.TXT >nul 2>&1"
# CRLF, not LF: the guest cmd runs plain sequential lines fine on LF, but a
# `goto`/`:label` loop is misparsed (observed 2026-12-14: the wait loop fell
# straight through to ftp). Batch files are CRLF by contract here.
} | sed 's/$/\r/' > "$SHARE/rpth.bat"

rm -f "$UPLOADS/HARNESS.LOG" "$UPLOADS/HARNESS.JSN"

# ------------------------------------------------------------------- inject
inject_type() {
    # An empty Enter first: it settles focus and absorbs the eaten-first-char
    # quirk without executing anything.
    python3 "$QMP" --port "$QMP_PORT" --inject key ret >/dev/null
    python3 "$QMP" --port "$QMP_PORT" --inject type " $1" >/dev/null
    python3 "$QMP" --port "$QMP_PORT" --inject key ret >/dev/null
}

say "注入下载并执行 rpth.bat（前台必须是 cmd）"
# `wget` is on PATH in the 2026-12-14 baseline (C:\TOOLS). Hardcoding d:\wget.exe
# was only valid for the old 6084 tools ISO and fails on a fresh clone.
inject_type "wget http://10.0.2.2:8000/rpth.bat && rpth.bat"

# ------------------------------------------------------------------- collect
say "等待 guest 回传日志（最多 ${TIMEOUT_S}s）"
deadline=$(( $(date +%s) + TIMEOUT_S ))
while [ ! -s "$UPLOADS/HARNESS.LOG" ]; do
    if [ "$(date +%s)" -ge "$deadline" ]; then
        die "超时：$UPLOADS/HARNESS.LOG 没出现。检查 guest 前台是否 cmd、HTTP/FTP 是否在跑"
    fi
    sleep 3
done

# ftpput is the last step of the batch, so the json may still be in flight.
for _ in 1 2 3 4 5 6 7 8 9 10; do
    [ -s "$UPLOADS/HARNESS.JSN" ] && break
    sleep 1
done

cp -f "$UPLOADS/HARNESS.LOG" "$EVIDENCE_ROOT/$ID/harness.log"
[ -s "$UPLOADS/HARNESS.JSN" ] && cp -f "$UPLOADS/HARNESS.JSN" "$EVIDENCE_ROOT/$ID/harness.json"

# ------------------------------------------------------------------- cleanup
if [ "$DO_CLEANUP" -eq 1 ]; then
    inject_type "del c:\\rpth.exe c:\\rpth.bat c:\\up.txt c:\\harness.log c:\\harness.jsn"
    rm -f "$SHARE/rpth.exe" "$SHARE/rpth.bat"
    say "guest 与 share 已清理（K7）"
else
    say "--no-cleanup：C:\\RPTH.EXE 与日志留在 guest 上"
fi

# ------------------------------------------------------------------- summary
echo
EVIDENCE_REL="${EVIDENCE_ROOT#${REPO_ROOT}/}"
say "证据目录：$EVIDENCE_REL/$ID"
echo "---- SUMMARY ----"
grep -E '^(SUMMARY|FAIL)\|' "$EVIDENCE_ROOT/$ID/harness.log" || echo "(没有 SUMMARY 行：宿主可能没跑起来)"
echo "-----------------"
if grep -q '^FAIL|' "$EVIDENCE_ROOT/$ID/harness.log"; then
    exit 1
fi
