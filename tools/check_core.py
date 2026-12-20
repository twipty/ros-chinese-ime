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

    # A1 (Haiku empty add-on probe): the Haiku platform sources are a second
    # frontend and must obey the same platform-neutrality rules as the core.
    # No Win32 headers, no VK/OEM constants, exactly one port() definition,
    # and no link against imfw-engine (A1 is a compile-only probe).
    haiku_dir = root / "framework/platform/haiku"
    haiku_files: list[tuple[str, str]] = []
    if haiku_dir.is_dir():
        for p in sorted(haiku_dir.rglob("*")):
            if p.is_file() and p.suffix in {".hpp", ".h", ".cpp"}:
                haiku_files.append((p.relative_to(root).as_posix(),
                                    strip_comments(p.read_text(encoding="utf-8"))))
    haiku_os_headers = [rel for rel, body in haiku_files
                        if any(h in body for h in ["windows.h", "imm.h"])]
    haiku_vk = [rel for rel, body in haiku_files
                if any(v in body for v in VK_CONSTANTS)]
    c.check("A1: Haiku platform names no Win32 header",
            bool(haiku_files) and not haiku_os_headers,
            ", ".join(haiku_os_headers[:6]))
    c.check("A1: Haiku platform names no VK/OEM constant",
            not haiku_vk, ", ".join(haiku_vk[:6]))

    # port() must have exactly one non-inline definition across the whole tree:
    # Win32 and Haiku live in mutually exclusive presets, but a single build
    # must not pull both. Count definition sites (not the declaration in port.hpp).
    port_defs = []
    for d in ["framework/platform/win32", "framework/platform/haiku"]:
        base = root / d
        if not base.is_dir():
            continue
        for p in base.rglob("*.cpp"):
            body = strip_comments(p.read_text(encoding="utf-8"))
            if re.search(r"const\s+Port\s*&\s*port\s*\(\s*\)\s*\{", body):
                port_defs.append(p.relative_to(root).as_posix())
    c.check("A1: port() has one definition per platform preset",
            len(port_defs) == 2 and
            "framework/platform/win32/port_win32.cpp" in port_defs and
            "framework/platform/haiku/port_haiku.cpp" in port_defs,
            "definitions: " + ", ".join(port_defs))

    # A2: the add-on now links the portable engine + the pinyin scheme, and the
    # four A2 source files exist. A1's "does not link imfw-engine" assertion is
    # deliberately inverted: the engine is the whole point of A2.
    if haiku_dir.is_dir():
        haiku_cmake = strip_comments(
            read(root, "framework/platform/haiku/CMakeLists.txt"))
        # Match a whole target_link_libraries(...) block, not a single line:
        # the A2 link statement lists both engines on their own lines.
        link_blocks = re.findall(r"target_link_libraries\s*\(([^)]*)\)",
                                 haiku_cmake, re.S)
        linked = " ".join(link_blocks)
        c.check("A2: Haiku add-on links imfw-engine",
                "imfw-engine" in linked,
                "A2 wires the engine; A1's no-link era is over")
        c.check("A2: Haiku add-on links rospinyin-engine",
                "rospinyin-engine" in linked,
                "the pinyin scheme must be linked into the add-on")

    a2_files = [
        "pinyin/host/dat_source_haiku.cpp",
        "framework/platform/haiku/haiku_host.cpp",
        "framework/platform/haiku/session_store_haiku.cpp",
    ]
    c.check("A2: Haiku data/host/session sources exist",
            all((root / f).is_file() for f in a2_files),
            "missing: " + ", ".join(f for f in a2_files if not (root / f).is_file()))

    # The BFile data source must keep the M4 hard-failure policy (lexicon_guard)
    # rather than silently degrading to a single-character table.
    dat_haiku = strip_comments(read(root, "pinyin/host/dat_source_haiku.cpp"))
    c.check("A2-1: Haiku data source enforces lexicon guard",
            "lexicon::classify" in dat_haiku and
            "load_lexicon_dat" in dat_haiku and
            "LexiconStatus::Ok" in dat_haiku,
            "BFile source must classify + load the mandatory lexicon")

    host_haiku = strip_comments(read(root, "framework/platform/haiku/haiku_host.cpp"))
    c.check("A2-3: Haiku Host emits clause boundaries",
            "B_INPUT_METHOD_CHANGED" in host_haiku and
            "be:clause_start" in host_haiku and
            "be:clause_end" in host_haiku and
            "be:string" in host_haiku,
            "show() must send be:string + be:clause_start/end")

    store_haiku = strip_comments(read(root, "framework/platform/haiku/session_store_haiku.cpp"))
    c.check("A2-4: Haiku session store carries a messenger key helper",
            "be:reply_to" in store_haiku and
            "FindMessenger" in store_haiku and
            "create_engine" in store_haiku,
            "session store must offer a messenger-keyed acquire/release")

    # A3-protocol: the add-on ORIGINATES B_INPUT_METHOD_STARTED from the first
    # composition; it must never wait for an inbound STARTED (the old bug that
    # made every real-Haiku key fall through as English). Guard the direction:
    # Host emits STARTED in begin_transaction(); the add-on installs its own
    # reply target and no longer defines an inbound on_started handler.
    addon_haiku = strip_comments(read(root, "framework/platform/haiku/ime_addon.cpp"))
    host_for_protocol = strip_comments(read(root, "framework/platform/haiku/haiku_host.cpp"))
    c.check("A3-protocol: Haiku method originates STARTED, no inbound wait",
            "begin_transaction" in host_for_protocol and
            "B_INPUT_METHOD_STARTED" in host_for_protocol and
            "set_reply_target" in addon_haiku and
            "on_started" not in addon_haiku and
            "has_client" not in addon_haiku,
            "Host must emit STARTED via begin_transaction; add-on must not wait")

    # A3-commit: final text must go through CHANGED(be:confirmed=true) so an
    # IME-aware BTextView replaces its blue inline composition. A raw
    # B_KEY_DOWN commit freezes the pinyin letters into the buffer and leaves
    # a garbage glyph (owner 2026-12-19 report). Guard both halves: the Host
    # advertises be:confirmed, and the add-on calls commit() -- never a raw
    # B_KEY_DOWN replay from Filter().
    host_commit = strip_comments(read(root, "framework/platform/haiku/haiku_host.cpp"))
    addon_commit = strip_comments(read(root, "framework/platform/haiku/ime_addon.cpp"))
    c.check("A3-commit: Haiku final text via be:confirmed CHANGED, no raw key replay",
            "be:confirmed" in host_commit and
            "void HaikuHost::commit" in host_commit and
            "fHost.commit(" in addon_commit and
            "replay_commit" not in addon_commit and
            "new BMessage(B_KEY_DOWN)" not in addon_commit,
            "commit must be CHANGED(be:confirmed=true); no B_KEY_DOWN replay")

    # A3-order (owner 2026-12-20 "nihao你好"): BTextView deletes fInline on
    # STOPPED, so a confirmed CHANGED sent AFTER STOPPED is dropped and the raw
    # pinyin stays in the buffer. hide() must defer STOPPED; commit() flushes it
    # only after the confirmed CHANGED. be:selection is a 2-value int32 array.
    c.check("A3-order: STOPPED deferred until after confirmed CHANGED; selection is 2-value array",
            "fStoppedPending" in host_commit and
            "flush_stopped" in host_commit and
            "void HaikuHost::hide" in host_commit and
            "fStoppedPending = true" in host_commit and
            "flush_stopped();" in host_commit and
            host_commit.count('AddInt32("be:selection"') >= 4 and
            "fHost.end_transaction()" in addon_commit,
            "hide() must defer STOPPED; commit() flushes after CHANGED; selection x2")

    # A3-no-sync-warmup: MethodActivated is a SYNCHRONOUS Deskbar menu callback.
    # An earlier revision called scheme_instance() there to warm the code table;
    # measured 8.18 s on QEMU TCG (syslog "scheme warm-up 8177134 us") and froze
    # the whole desktop on the first switch (owner 2026-12-20 "lost response").
    # The callback must do NO blocking work. The code table is built lazily by
    # create_engine() on the first key; DEF-033 removes that cost at the root.
    _method_activated = addon_haiku[
        addon_haiku.index("status_t RosPinyinMethod::MethodActivated"):]
    _method_activated = _method_activated[:_method_activated.index("\n}\n") + 3]
    c.check("A3-no-sync-warmup: MethodActivated does no blocking scheme build",
            "scheme_instance()" not in _method_activated and
            "fWarmedUp" not in _method_activated and
            "system_time()" not in _method_activated and
            "status_t RosPinyinMethod::MethodActivated" in addon_haiku,
            "no synchronous table build in the Deskbar activation callback")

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
