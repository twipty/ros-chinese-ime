#!/usr/bin/env python3
# RosPinyin - Simplified Chinese pinyin IME for ReactOS
# SPDX-License-Identifier: MIT
# See LICENSE and NOTICE.txt at the repository root.
"""Count the five seams that would need touching if the front end changed.

The point is not to freeze an API. It is to make coupling visible: each line
below answers "if I replace IMM32/Win32, how many call sites do I have to
rewrite?" Today every number is small. If one climbs, that is evidence that a
real abstraction is owed, not a reason to add an interface nobody uses (X2-f,
plan §4 mechanism M2).

Run directly:

    python3 tools/seams.py --root .

check_m1.py imports count() and fails when any seam exceeds its cap, so the
numbers cannot drift upward unnoticed in CI.
"""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

# (name, glob paths relative to root, call-site pattern, ceiling)
SEAMS = (
    (
        # S2 raised the cap 4 -> 5: Enter raw-commit adds one engine call site
        # (commit_raw()) beside cancel/backspace/commit_text/feed. Recording it
        # here instead of working around the counter keeps the seam visible.
        # M5 raised the cap 5 -> 6: Ctrl+Shift+S adds set_sentence_enabled(),
        # the sixth engine call in the policy. It is the same "policy tells
        # the engine about a mode flip" seam as the existing mode toggles;
        # recording the new call keeps the count honest.
        "engine",
        ("framework/src/host_key.cpp",),
        r"(?:state|session)\.engine->",
        6,
    ),
    (
        # M3 raised the cap 12 -> 15: punctuation() is a new Scheme policy call,
        # used twice in wants_key (idle page-key / non-page-key paths) and once
        # in route_key. Three more call sites is the visible, intentional cost
        # of putting the punctuation decision in the scheme; raising the cap
        # records that instead of hiding it.
        # 2026-12-02 raised 15 -> 16: English-mode fullwidth must widen letters
        # as well as digits, but the Win32 VK table leaves event.ch == 0 for
        # A-Z, so host_key resolves those through Scheme::input_char(). One new
        # scheme-policy call site, both the claim and the emit path share the
        # same resolver; no existing call was removed or relaxed.
        # P2 (2026-12-13) raised 16 -> 18: the width switch now reaches the
        # CHINESE state, and keeping the keys that layer already owns out of
        # the widening takes two scheme questions -- is_input_char() (pinyin
        # letters belong to the engine) and punctuation() (a mapped key keeps
        # its Chinese glyph). Both live in the one chinese_idle_fullwidth_unit()
        # resolver that the claim and the emit path share, so this is one new
        # policy seam with two calls, not two policy paths.
        "scheme-policy",
        ("framework/src/host_key.cpp", "framework/src/key_route.cpp"),
        r"\bscheme\.|\bscheme_instance\(\)",
        18,
    ),
    (
        # M3 raised the cap 12 -> 13: Ctrl+Shift+Space refreshes the toolbar in
        # the same keystroke, one more UiToolbarSetOpen() beside the existing
        # per-key and lone-Shift refreshes. Still a single UI-exit seam.
        # R14 raised it 13 -> 15: UiSoftKeySymbol() is consulted once in
        # ImeProcessKey (claim the key) and once in ImeToAsciiEx (emit the
        # symbol) — one new UI-exit function with two call sites, not a second
        # policy path. No existing call was removed or relaxed.
        # DEF-012 raised it 15 -> 16: UiSoftKeyPress() is the single call that
        # hands a physical key to the soft keyboard's pressed-key mirror. One
        # new UI exit, one call site, and it sits on the key path before every
        # early return on purpose (Shift and key-up are exactly what the mirror
        # needs). The polling scan it complements stays inside the UI layer, so
        # this is not a second policy path either.
        "ui-exit",
        (
            "framework/platform/win32/imm32/imm_entry.cpp",
            "framework/platform/win32/imm32/win32_host.cpp",
        ),
        r"\bUi[A-Z][A-Za-z0-9_]*\(",
        16,
    ),
    (
        "imm32-abi",
        ("framework/platform/win32/imm32/imm_entry.cpp",),
        r"\bWINAPI\s+(?:Ime[A-Za-z0-9_]+|NotifyIME)\s*\(",
        16,
    ),
    (
        "can-render",
        (
            "framework/src/host_key.cpp",
            "framework/platform/win32/imm32/win32_host.cpp",
        ),
        r"\.can_render\(|\bUiCanRender\(",
        2,
    ),
)


def strip_comments(text: str) -> str:
    """Drop comments so a prose mention cannot be counted as a call site."""
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def count(root: Path) -> dict[str, int]:
    """Return the current call-site count for each seam."""
    result: dict[str, int] = {}
    for name, paths, pattern, _ in SEAMS:
        body = ""
        for rel in paths:
            body += strip_comments((root / rel).read_text(encoding="utf-8"))
        result[name] = len(re.findall(pattern, body))
    return result


def over_cap(root: Path) -> dict[str, tuple[int, int]]:
    """Return {seam: (count, cap)} for every seam above its ceiling."""
    counts = count(root)
    return {name: (counts[name], cap)
            for name, _, _, cap in SEAMS if counts[name] > cap}


def main() -> int:
    ap = argparse.ArgumentParser(description="count front-end seam call sites")
    ap.add_argument("--root", type=Path, default=Path(__file__).resolve().parent.parent)
    args = ap.parse_args()
    root = args.root.resolve()
    counts = count(root)
    for name, _, _, cap in SEAMS:
        value = counts[name]
        print(f"{name:14s} {value:3d} / {cap:3d}  {'OK' if value <= cap else 'OVER CAP'}")
    bad = over_cap(root)
    if bad:
        print("seam cap exceeded: " + ", ".join(
            f"{name}={value}>{cap}" for name, (value, cap) in sorted(bad.items())))
        return 1
    print("all seams within cap")
    return 0


if __name__ == "__main__":
    sys.exit(main())
