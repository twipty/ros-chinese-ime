#!/usr/bin/env bash
# Source at the top of every msys2 step in the two i686 CI jobs.
# setup-msys2 puts /mingw32/bin ahead of inherited PATH, so merely appending
# the pinned toolchain through GITHUB_PATH is not enough (measured 2026-12-17).
# sourced, never executed: it must modify the caller's PATH.
set -u
: "${ROSPINYIN_PINNED_MINGW32_BIN:?pinned toolchain install step did not run}"
: "${ROSPINYIN_PINNED_MINGW32_ROOT:?pinned toolchain install step did not run}"
PINNED_BIN="$(cygpath -u "$ROSPINYIN_PINNED_MINGW32_BIN")"
PINNED_ROOT="$(cygpath -u "$ROSPINYIN_PINNED_MINGW32_ROOT")"
test -x "$PINNED_BIN/gcc.exe" || { echo "FATAL: pinned gcc missing at $PINNED_BIN"; exit 1; }
export PATH="$PINNED_BIN:$PATH"
printf 'pinned gcc: %s %s [%s]\n' \
  "$(gcc -dumpmachine)" "$(gcc -dumpversion)" "$PINNED_BIN"
