#!/usr/bin/env python3
# RosPinyin - Simplified Chinese pinyin IME for ReactOS
# SPDX-License-Identifier: MIT
# See LICENSE and NOTICE.txt at the repository root.
"""A0-7: platform-neutral core contract checker (no third-party deps).

check_m1.py is the Win32-platform contract: the 16 IMM32 exports, the loader
path, the installer red lines. Those assertions are all true for one frontend
and irrelevant to a second one (Haiku add-on, TSF TIP). check_core.py holds
the complementary set: invariants that must survive *every* frontend.

  * imfw-core headers/sources name no OS header and no platform constant;
  * the reusable conversions (utf8 round trip, UTF-16 units) stay in the core;
  * the platform services interface stays OS-free;
  * every new source file carries an MIT SPDX header.

Run directly, or via `python tools/check_core.py --root <repo>`. It is a
static analyser like check_m1; behaviour is pinned by ctest, not by this file.
"""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

CORE_DIRS = ["framework/include/imfw", "framework/src"]
OS_HEADERS = ["windows.h", "imm.h", "windows.h>", "be/app.h", "InterfaceKit.h"]
# Win32 VK/OEM macro names that must never appear in the core include path.
# Raw hex such as 0xBD is NOT matched: it also occurs as ordinary UTF-8 bytes
# and table data, and a bare-substring test would produce false positives.
VK_CONSTANTS = ["VK_SPACE", "VK_SHIFT", "VK_CONTROL", "VK_MENU",
                "OEM_MINUS", "OEM_PLUS", "OEM_COMMA", "OEM_PERIOD"]
SPDX = "SPDX-License-Identifier: MIT"


class Checker:
    def __init__(self) -> None:
        self.total = 0
        self.failed: list[str] = []

    def check(self, name: str, ok: bool, detail: str = "") -> None:
        self.total += 1
        if ok:
            print(f"[PASS] {name}")
        else:
            self.failed.append(name)
            print(f"[FAIL] {name}" + (f" -- {detail}" if detail else ""))

    def summary(self) -> int:
        passed = self.total - len(self.failed)
        print(f"\n{passed}/{self.total} core checks passed")
        for name in self.failed:
            print(f"  failed: {name}")
        return 1 if self.failed else 0


def read(root: Path, rel: str) -> str:
    p = root / rel
    return p.read_text(encoding="utf-8") if p.is_file() else ""


def strip_comments(text: str) -> str:
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    return re.sub(r"(?<![:\w])//[^\n]*", "", text)


def run(root: Path) -> int:
    c = Checker()
    core_files: list[tuple[str, str]] = []
    for d in CORE_DIRS:
        for p in sorted((root / d).rglob("*")):
            if p.is_file() and p.suffix in {".hpp", ".h", ".cpp"}:
                core_files.append((p.relative_to(root).as_posix(),
                                   strip_comments(p.read_text(encoding="utf-8"))))

    c.check("core exists", len(core_files) >= 10,
            f"only {len(core_files)} files found")

    # A0-1/A0-3: the public core path must not name any OS header or VK
    # constant. The Win32 VK table now lives in platform/win32/imm32/.
    dirty_headers: list[str] = []
    dirty_vk: list[str] = []
    for rel, body in core_files:
        if any(h in body for h in OS_HEADERS):
            dirty_headers.append(rel)
        if any(v in body for v in VK_CONSTANTS):
            dirty_vk.append(rel)
    c.check("A0: imfw-core names no OS header", not dirty_headers,
            ", ".join(dirty_headers[:6]))
    c.check("A0: imfw-core names no Win32 VK/OEM constant", not dirty_vk,
            ", ".join(dirty_vk[:6]))

    # A0-2: platform services stay a pure C++ interface.
    port = strip_comments(read(root, "framework/include/imfw/port.hpp"))
    c.check("A0-2: Port interface is OS-free",
            "class Port" in port and "windows.h" not in port and
            "trace_clock" in port and "make_mutex" in port,
            "port.hpp must remain includable from any frontend")

    # A0-5: UTF-32 -> UTF-8 conversion lives in the core.
    utf8_h = read(root, "framework/include/imfw/utf8.hpp")
    utf8_cpp = read(root, "framework/src/utf8.cpp")
    c.check("A0-5: u32_to_utf8 is a core service",
            "u32_to_utf8" in utf8_h and "std::string u32_to_utf8" in utf8_cpp,
            "a second frontend needs UTF-8 output without a platform codec")

    # A0-4: the reusable UTF-16 conversion is core; the WM_IME_CHAR wrapper
    # is a thin IMM32 projection on top of it.
    emit_h = read(root, "framework/include/imfw/emit_text.hpp")
    emit_cpp = read(root, "framework/src/emit_text.cpp")
    c.check("A0-4: to_utf16_units is a core service",
            "to_utf16_units" in emit_h and emit_cpp.count("to_utf16_units(") >= 2,
            "emit_text() must delegate to the reusable conversion")

    # A0.5-1: window-class names are IMM32 assembly details, not Scheme logic.
    # A second frontend (Haiku BInputServerMethod) has no window classes, so
    # none of the four may be pure virtual; each defaults to nullptr.
    scheme_h = strip_comments(read(root, "framework/include/imfw/scheme.hpp"))
    wclass_names = ["ui_server_class", "composition_class",
                    "candidate_class", "toolbar_class"]
    missing_defaults = [n for n in wclass_names
                        if not re.search(r"virtual\s+const\s+wchar_t\*\s+" +
                                         n + r"\s*\(\)\s*const\s*\{\s*return\s+nullptr;\s*\}",
                                         scheme_h)]
    c.check("A0.5: core Scheme has no mandatory window-class names",
            not missing_defaults,
            "not defaulted to nullptr: " + ", ".join(missing_defaults))

    # A0.5-2: the Win32 assembly still requires all four names. It must assert
    # non-null at load (ImeInquire) instead of passing nullptr into imm32.
    entry = strip_comments(read(root, "framework/platform/win32/imm32/imm_entry.cpp"))
    guard = re.search(r"bool\s+require_window_classes\s*\(\)\s*\{(.*?)\}",
                      entry, re.S)
    guard_body = guard.group(1) if guard else ""
    unguarded = [n for n in wclass_names
                 if n + "() != nullptr" not in guard_body]
    c.check("A0.5: Win32 assembly asserts non-null window classes",
            bool(guard) and not unguarded and "require_window_classes()" in entry,
            "guard missing or unchecked: " + ", ".join(unguarded))

    # A0-6: mutable UI state is wrapped in explicit context objects, not
    # bare module-level g_* globals.
    # X3-b (2026-12-13) moved UiFeedback/UiRuntime/UiSessionContext into
    # ui_session_context.hpp, so the check must follow the definition to its
    # new home instead of pinning the old file -- same rule, new address.
    ui = read(root, "framework/platform/win32/ui/ui_window.cpp")
    ime_ui = read(root, "framework/platform/win32/ui/ime_ui.cpp")
    ui_ctx = read(root, "framework/platform/win32/ui/ui_session_context.hpp")
    c.check("A0-6: UI state lives in context objects",
            "struct UiRuntime" in ui_ctx and "struct UiFeedback" in ui_ctx and
            "struct UiSessionContext" in ui_ctx and
            "UiGeometry g_last_geometry" not in ime_ui and
            "UiStats g_stats" not in ui,
            "per-session state must not be a bare global")

    # SPDX across all source files (mirrors check_m1's rule, core scope).
    # Scope matches check_m1's SCAN_DIRS: the core contract does not own
    # legacy tools that predate SPDX (e.g. glyph-probe/ftpput.cpp).
    scan_dirs = ["framework", "pinyin", "ime", "tests", "cmake"]
    missing: list[str] = []
    for d in scan_dirs:
        for p in sorted((root / d).rglob("*")):
            if not p.is_file() or p.suffix not in {
                    ".cpp", ".h", ".hpp", ".rc", ".def", ".cmake"}:
                continue
            head = "\n".join(p.read_text(encoding="utf-8",
                                         errors="ignore").splitlines()[:6])
            if SPDX not in head and p.name != "miniz.h":
                missing.append(p.relative_to(root).as_posix())
    c.check("MIT SPDX header on core source files", not missing,
            ", ".join(missing[:6]))

    return c.summary()


def main() -> int:
    parser = argparse.ArgumentParser(description="core contract checker")
    parser.add_argument("--root", type=Path,
                        default=Path(__file__).resolve().parent.parent)
    args = parser.parse_args()
    return run(args.root.resolve())


if __name__ == "__main__":
    sys.exit(main())
