#!/usr/bin/env python3
# RosPinyin - Simplified Chinese pinyin IME for ReactOS
# SPDX-License-Identifier: MIT
# See LICENSE and NOTICE.txt at the repository root.
"""M1 contract checker (no third-party dependencies).

Verifies WBS 2.2 and the M0 red lines without needing a Windows toolchain:

  * every new source file carries the MIT SPDX header
  * no Japanese-specific logic, names or kana survived the skeleton rewrite
  * all 16 mandatory IMM32 exports are declared, exported and implemented
  * the version resource satisfies the ImmLoadLayout checks (WBS 2.2.3)
  * the loader path stays quiet: DLL_PROCESS_ATTACH may only call the class
    registration allowlist, that registration may only call RegisterClassExW,
    and ImeInquire must be able to refuse (A1 / A1b)
  * the installer's registry writes stay inside a two-key allowlist and it
    never sets the default input language (deployment preference)
  * the installer exposes step-by-step registration (M0 red line #4)
  * the layout name is identical in the DLL, resources and installer

Why allowlists instead of blocklists: until 2026-11-18 the contract read "the
installer never writes Preload", implemented as a scan for the substring
"Preload". That asserted a property nobody can honour (ReactOS writes the
Preload entry itself inside ImmInstallIMEW) while a new spelling such as
L"Keyboard Layout\\" L"Preload" would have slipped through. The N/N' probe
runs showed delivery is harmless and loader-path behaviour is what matters,
so the checks below assert what call sites are reachable, not what words
appear in the file.

Run directly or via ctest (target name: m1-contract).
"""

from __future__ import annotations

import argparse
import importlib.util
import json
import re
import sys
from pathlib import Path

REQUIRED_EXPORTS = {
    "ImeConversionList", "ImeConfigure", "ImeDestroy", "ImeEscape",
    "ImeInquire", "ImeProcessKey", "ImeSelect", "ImeSetActiveContext",
    "ImeToAsciiEx", "NotifyIME", "ImeRegisterWord", "ImeUnregisterWord",
    "ImeGetRegisterWordStyle", "ImeEnumRegisterWord",
    "ImeSetCompositionString", "ImeGetImeMenuItems",
}

SCAN_DIRS = [
    "framework", "pinyin", "ime", "tests", "cmake",
    "tools/install-rospinyin", "tools/syntax_stub",
]
SOURCE_SUFFIXES = {".cpp", ".h", ".hpp", ".rc", ".def", ".cmake"}
JAPANESE_WORDS = [
    "mzimeja", "MZ-IME", "Katayama", "片山",
    "Hiragana", "Katakana", "Roma-ji", "日本語", "カタカナ",
]
# M6/P9 registered exception: the soft-keyboard SYMBOL DATA deliberately
# includes a kana page (owner-approved P9 feature), but it contains no
# Japanese input logic, no kana-to-Hanzi mapping and no Japanese identifiers.
# Only the kana-codepoint half of the check is skipped, for the data table and
# its one test; the Japanese-word check still applies to them and to every
# other source file.
KANA_DATA_FILES = {
    "framework/platform/win32/ui/soft_keyboard_data.hpp",
    "tests/soft_keyboard_data_test.cpp",  # pins the same data table, no logic
}
LAYOUT_TEXT = "中文(简体) - RosPinyin"


def strip_cpp_comments(text: str) -> str:
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def def_symbols(text: str) -> set[str]:
    names: set[str] = set()
    in_exports = False
    for raw in text.splitlines():
        line = raw.split(";")[0].strip()
        if not line:
            continue
        if line.upper() == "EXPORTS":
            in_exports = True
            continue
        if in_exports and not line.upper().startswith(("LIBRARY", "EXPORTS")):
            names.add(line.split()[0])
    return names


def function_body(src: str, signature_re: str) -> str | None:
    m = re.search(signature_re + r"\s*\{(.*?)\n\}", src, re.S)
    return m.group(1) if m else None


def guid_string_from_header(text: str, name: str) -> str | None:
    """Format a `const GUID name = {0xA, 0xB, 0xC, {0xD, ...}}` as a string.

    R3: the installer duplicates the frozen TIP GUIDs as registry-path strings
    (it never links msctf). This turns the authoritative binary definition in
    tip/guids.hpp into the same "{XXXXXXXX-...}" form so the two are compared
    instead of trusted, which is the failure mode that cost a full round on
    2026-12-08 (a one-byte CLSID typo).
    """
    m = re.search(re.escape(name) + r"\s*=\s*\{(.*?)\}\s*;", text, re.S)
    if not m:
        return None
    numbers = [int(v, 16) for v in re.findall(r"0x([0-9a-fA-F]+)", m.group(1))]
    if len(numbers) < 11:
        return None
    data4 = numbers[3:11]
    return ("{%08X-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X}"
            % (numbers[0], numbers[1], numbers[2], *data4))


TRACE_GUARD_RE = re.compile(
    r"#\s*if\s+defined\s*\(\s*ROSPINYIN_TRACE\s*\)(.*?)#\s*endif", re.S)


def strip_trace_blocks(text: str) -> str:
    """Remove `#if defined(ROSPINYIN_TRACE) ... #endif` sections.

    The diagnostic trace opens a file from DllMain, which is fine because it
    only exists in the trace build. Shipping behaviour is what the loader-path
    checks assert, so the guarded blocks must be removed before scanning --
    otherwise the checker would fail on code that the release build never
    compiles.
    """
    return TRACE_GUARD_RE.sub("", text)


def calls_in(src: str) -> set[str]:
    """Identifiers used as `Name(` -- a cheap call-site extractor.

    Only capitalised names are collected, which is what Win32 APIs and our own
    free functions look like; language keywords (`if`, `switch`, `break`) and
    `return` are lowercase and therefore ignored.
    """
    return set(re.findall(r"\b([A-Z][A-Za-z0-9_]*)\s*\(", src))


def call_arguments(src: str, open_paren: int) -> str:
    """Text between the parenthesis at `open_paren` and its match."""
    depth = 0
    for i in range(open_paren, len(src)):
        ch = src[i]
        if ch == "(":
            depth += 1
        elif ch == ")":
            depth -= 1
            if depth == 0:
                return src[open_paren + 1:i]
    return ""


def split_top_level(text: str) -> list[str]:
    parts: list[str] = []
    depth = 0
    current: list[str] = []
    for ch in text:
        if ch in "([{":
            depth += 1
        elif ch in ")]}":
            depth -= 1
        if ch == "," and depth == 0:
            parts.append("".join(current).strip())
            current = []
        else:
            current.append(ch)
    parts.append("".join(current).strip())
    return parts


REG_KEY_CALL_RE = re.compile(r"\bReg(?:Open|Create|Delete)Key(?:Ex)?[AW]?\s*\(")


def reg_key_writes(src: str) -> list[tuple[str, str]]:
    """(hive, subkey-expression) for every Reg{Open,Create,Delete}Key call."""
    out: list[tuple[str, str]] = []
    for m in REG_KEY_CALL_RE.finditer(src):
        args = split_top_level(call_arguments(src, m.end() - 1))
        if len(args) >= 2:
            out.append((args[0].strip(), args[1].strip()))
    return out


class Checker:
    def __init__(self) -> None:
        self.total = 0
        self.failures: list[str] = []

    def check(self, label: str, ok: bool, detail: str = "") -> None:
        self.total += 1
        if ok:
            print(f"[PASS] {label}")
        else:
            suffix = f" -- {detail}" if detail else ""
            print(f"[FAIL] {label}{suffix}")
            self.failures.append(label)

    def summary(self) -> int:
        print(f"\n{self.total - len(self.failures)}/{self.total} checks passed")
        if self.failures:
            for name in self.failures:
                print(f"  failed: {name}")
            return 1
        return 0


def read(root: Path, rel: str) -> str:
    return (root / rel).read_text(encoding="utf-8")


def strip_cmake_comments(text: str) -> str:
    """Drop `#` comments and `#[[ ]]` bracket comments.

    Needed since X2-e1: the platform CMakeLists explains *why* a TU sits in
    one library and not the other, and those explanations name the very paths
    the checks below look for. Matching against the commented text would let a
    file "belong" to a library it is only mentioned in.
    """
    text = re.sub(r"#\[\[.*?\]\]", "", text, flags=re.S)
    return re.sub(r"#[^\n]*", "", text)


def run(root: Path) -> int:
    c = Checker()

    # 1. MIT headers on every new source file, with one narrow vendored
    # exception: miniz is public domain (Unlicense), so claiming MIT for it
    # would be both wrong and useless. S1 v4 authorised this single file.
    vendored_unlicense = {"tools/install-rospinyin/miniz.h"}
    missing_spdx: list[str] = []
    source_files: list[Path] = []
    for d in SCAN_DIRS:
        for p in sorted((root / d).rglob("*")):
            if p.is_file() and p.suffix in SOURCE_SUFFIXES:
                source_files.append(p)
                # KANA_DATA_FILES / vendored_unlicense are POSIX-style paths;
                # on Windows relative_to() uses backslashes, so normalise.
                rel = str(p.relative_to(root)).replace("\\", "/")
                head = "\n".join(p.read_text(encoding="utf-8").splitlines()[:6])
                if "SPDX-License-Identifier: MIT" not in head:
                    if not (rel in vendored_unlicense and
                            "SPDX-License-Identifier: Unlicense" in head):
                        missing_spdx.append(rel)
    # CMakeLists.txt files are source too (2026-11-19): the residue check
    # below must see them, but they carry no SPDX header line, so they join
    # the residue scan only — the SPDX check above stays suffix-gated.
    for d in SCAN_DIRS:
        for p in sorted((root / d).rglob("CMakeLists.txt")):
            if p.is_file() and p not in source_files:
                source_files.append(p)
    c.check("MIT SPDX header on all source files", not missing_spdx,
            ", ".join(missing_spdx[:5]))

    # 2. No Japanese-specific residue in the rewritten M1 tree.
    kana = re.compile(r"[\u3040-\u30ff\u31f0-\u31ff]")
    residue: list[str] = []
    for p in source_files:
        text = p.read_text(encoding="utf-8")
        hits = [w for w in JAPANESE_WORDS if w in text]
        rel = str(p.relative_to(root)).replace("\\", "/")
        if kana.search(text) and rel not in KANA_DATA_FILES:
            hits.append("kana characters")
        if hits:
            residue.append(f"{p.relative_to(root)}: {', '.join(hits)}")
    c.check("no Japanese logic / names / kana in the M1 tree", not residue,
            "; ".join(residue[:5]))

    # 3. Export set.
    def_text = read(root, "ime/rospinyin.def")
    exports = def_symbols(def_text)
    c.check("rospinyin.def exports exactly the 16 IMM32 entry points",
            exports == REQUIRED_EXPORTS,
            f"missing={sorted(REQUIRED_EXPORTS - exports)} "
            f"extra={sorted(exports - REQUIRED_EXPORTS)}")

    abi = read(root, "framework/platform/win32/imm32/imm32_abi.h")
    # X2-d split the IMM32 host layer into four translation units. Claims about
    # the *layer* (what it may call, what it links, what it converts) read
    # `entry_all`; claims about *ownership* read one named file and, where a
    # second copy is the failure mode, say so explicitly -- "the string is
    # somewhere" cannot distinguish "moved" from "copied", which is the false
    # green this project hit three times during X2-a0/c.
    IMM32 = "framework/platform/win32/imm32/"
    entry = read(root, IMM32 + "imm_entry.cpp")
    # Function-body assertions read the comment-stripped text: every one of them
    # asks "is this call here", and a comment that names the call answers yes.
    entry_code = strip_cpp_comments(entry)
    key_translate = read(root, IMM32 + "key_translate.cpp")
    result_string = read(root, IMM32 + "result_string.cpp")
    imm32_ddk = read(root, IMM32 + "imm32_ddk.h")
    emit_hdr = read(root, "framework/include/imfw/emit_text.hpp")
    win32_host = read(root, IMM32 + "win32_host.cpp")
    trace_line = read(root, IMM32 + "trace_line.cpp")
    entry_all = "\n".join([entry, key_translate, win32_host, trace_line])
    abi_missing = [n for n in REQUIRED_EXPORTS
                   if not re.search(r"\b" + n + r"\s*\(", abi)]
    impl_missing = [n for n in REQUIRED_EXPORTS
                    if not re.search(r"\bWINAPI\s+" + n + r"\s*\(", entry)]
    c.check("all 16 exports declared in imm32_abi.h", not abi_missing,
            ", ".join(sorted(abi_missing)))
    c.check("all 16 exports implemented in imm_entry.cpp", not impl_missing,
            ", ".join(sorted(impl_missing)))

    # 4. IME key-handling contract.
    # M1 shipped an inert passthrough IME (WBS 2.4.1) where ImeProcessKey
    # always returned FALSE and ImeToAsciiEx returned 0. M2 replaces that
    # behaviour with real pinyin key handling: ImeProcessKey decides key
    # ownership through imfw::wants_key() and ImeToAsciiEx dispatches to
    # imfw::handle_key(), which emits WM_IME_CHAR TRANSMESSAGEs on commit.
    # Since X2-a both policy functions live in framework/src/host_key.cpp, so
    # the assertions below are split: the entry file must only *translate*, the
    # policy file must *decide*. The historical M1 snapshot is not the shipping
    # behaviour either way.
    policy = read(root, "framework/src/host_key.cpp")
    process_body = function_body(entry_code, r"BOOL\s+WINAPI\s+ImeProcessKey\s*\([^)]*\)")
    ascii_body = function_body(entry_code, r"UINT\s+WINAPI\s+ImeToAsciiEx\s*\([^)]*\)")
    c.check("ImeProcessKey delegates key ownership to wants_key (host-tested)",
            process_body is not None and
            "const bool consume = state != nullptr && imfw::wants_key(*state, event, host);"
            in process_body)
    # Both call sites, pinned individually: the shift branch answers "not ours"
    # but still has to run the lone-Shift latch, so a substring test that only
    # asks "is wants_key mentioned" passes while one of the two is deleted --
    # observed while writing this assertion.
    c.check("Shift reaches the same policy from the ownership path",
            process_body is not None and
            "if (state != nullptr) imfw::wants_key(*state, event, host);"
            in process_body)
    # The M1 stub was "return FALSE;" and nothing else. Detect that shape
    # precisely: the live function must return the decision, not a constant.
    c.check("ImeProcessKey no longer unconditionally returns FALSE",
            process_body is not None and "consume ? TRUE : FALSE" in process_body)
    # Key-up must be declined here and nowhere else: ReactOS routes WM_KEYUP
    # through IntImmProcessKey too, and ImeToAsciiEx gets no lParam, so a
    # claimed key-up feeds every keystroke to the engine twice (doubled or
    # missing characters). See HANDOVER §11.4. X2-a split this into "the
    # adapter carries the bit" + "the policy refuses it"; both halves are
    # required, so both are asserted.
    c.check("ImeProcessKey declines key-up (ImeToAsciiEx cannot see lParam)",
            "kKeyUpBit" in key_translate and
            process_body is not None and "event.key_up" in process_body and
            "if (event.key_up) return false;" in policy)
    c.check("ImeToAsciiEx dispatches key processing to handle_key",
            ascii_body is not None and "imfw::handle_key(" in ascii_body)
    # DEF-030 (2026-12-18): commits use IMM32's standard
    # WM_IME_COMPOSITION/GCS_RESULTSTR channel, with WM_IME_CHAR kept only as
    # the fallback when the input context cannot be written.
    c.check("DEF-030: commits use WM_IME_COMPOSITION/GCS_RESULTSTR (WM_IME_CHAR fallback kept)",
            "kImeCompositionMessage" in emit_hdr and
            "0x010F" in emit_hdr and
            "kGcsResultStr" in emit_hdr and
            "0x0800" in emit_hdr and
            "emit_composition_commit" in emit_hdr and
            "emit_text(" in emit_hdr and
            "write_result_string(" in key_translate and
            "imfw::emit_composition_commit(" in key_translate and
            "imfw::emit_text(" in key_translate and
            "WM_IME_CHAR" in key_translate)
    # The IMC write must lock/unlock every handle it takes and resize before
    # writing, or GCS_RESULTSTR would point past the 100-byte initial block.
    c.check("DEF-030: IMC result-string write locks, grows and unlocks in pairs",
            result_string.count("ImmLockIMC(") >= 1 and
            result_string.count("ImmUnlockIMC(") >= 1 and
            result_string.count("ImmLockIMCC(") >= 1 and
            result_string.count("ImmUnlockIMCC(") >= 1 and
            "ImmGetIMCCSize(" in result_string and
            "ImmReSizeIMCC(" in result_string and
            "dwResultStrLen" in result_string and
            "dwResultStrOffset" in result_string and
            "sizeof(rpimm::ddk::CompositionString)" in result_string and
            "sizeof(CompositionString) == 100" in imm32_ddk and
            "offsetof(InputContext, hCompStr) == 0x118" in imm32_ddk)
    c.check("G1: commit path handles multi-codepoint text (words)",
            ascii_body is not None and
            "imfw::win32::emit_commit(hIMC, lpTransMsgList, result.commit)" in ascii_body and
            "apply_commit" in policy and
            "chosen->text[0]" not in entry_all and
            "chosen->text[0]" not in policy)
    # Audit 2026-11-17 §2.1 (P0): ImeToAsciiEx takes a TRANSMSGLIST whose
    # uMsgCount header is pre-filled with the capacity; messages live at
    # ->TransMsg[0]. Writing at offset 0 clobbers the header and shifts
    # every message, which is exactly what broke composition on the VM.
    abi = read(root, "framework/platform/win32/imm32/imm32_abi.h")
    c.check("G1 ABI: ImeToAsciiEx takes TRANSMSGLIST, not a bare TRANSMSG array",
            "struct TransMsgList" in abi and
            "rpimm::TransMsgList* lpTransMsgList" in key_translate and
            "rpimm::TransMsg* lpTransMsg" not in entry_all)
    c.check("G1 ABI: messages written via list->TransMsg with uMsgCount capacity",
            "lpTransMsgList->TransMsg" in key_translate and
            "lpTransMsgList->uMsgCount" in key_translate and
            any(needle in key_translate for needle in (
                "offsetof(rpimm_list, TransMsg) == sizeof(UINT)",
                "offsetof(rpimm_list, TransMsg) == sizeof(void*)")))
    # LiberNT x64 (A1): the ILP32 offset assertion used to be guarded by
    # `_WIN32 || __i686__ || __i386__`, which is also true on x64 and made
    # every 64-bit build fail with (8 == 4). Require BOTH width branches so a
    # later cleanup cannot silently drop one of them.
    c.check("G1 ABI: TRANSMSGLIST offset assertion is width-aware (Win32/Win64)",
            "defined(_WIN32) && !defined(_WIN64)" in key_translate and
            "defined(_WIN64)" in key_translate and
            "offsetof(rpimm_list, TransMsg) == sizeof(UINT)" in key_translate and
            "offsetof(rpimm_list, TransMsg) == sizeof(void*)" in key_translate)
    # G1 hardening: the emission logic is host-testable in imfw-engine, and
    # the host delegates instead of re-implementing the UTF-16 conversion.
    c.check("G1: commit emission (standard + fallback) lives in imfw-engine (host-tested)",
            (root / "framework/include/imfw/emit_text.hpp").is_file() and
            (root / "framework/src/emit_text.cpp").is_file() and
            "imfw::emit_text" in key_translate and
            "imfw::emit_composition_commit" in key_translate and
            "sizeof(imfw::TransMsgSlot) == sizeof(rpimm::TransMsg)" in key_translate)

    # 4b. Framework gap dispositions (xingma/XINGMA-PLAN.md 3.4).
    configure_body = function_body(entry_code, r"BOOL\s+WINAPI\s+ImeConfigure\s*\([^)]*\)")
    c.check("G3: ImeConfigure delegates to the Scheme configure hook",
            configure_body is not None and
            "scheme_instance().configure" in configure_body)
    c.check("G3+G2: successful configure reloads data and sessions",
            configure_body is not None and
            "reload_sessions()" in configure_body and
            "return TRUE" in configure_body)
    # X2-c moved the two questions into the router (key_route.cpp); asking them
    # again in handle_key() would let the two answers drift apart.
    route_cpp = strip_cpp_comments(read(root, "framework/src/key_route.cpp"))
    c.check("G4: selection/page key policy comes from the Scheme",
            "#include <imfw/host.hpp>" in policy and
            "scheme.is_selection_key(ch)" in route_cpp and
            "scheme.page_key(ch)" in route_cpp and
            "bool is_page_key" not in policy and
            "is_selection_key" not in entry_all)
    store_hpp = read(root, "framework/platform/win32/imm32/session_store.hpp")
    c.check("G2: sessions reload at runtime via reload_sessions",
            "void reload_sessions()" in store_hpp)
    scheme_hpp = read(root, "framework/include/imfw/scheme.hpp")
    c.check("G2: framework no longer passes a code table to engines",
            "create_engine() const" in scheme_hpp and
            "CodeTable&" not in scheme_hpp and
            "reload_data" in scheme_hpp)
    c.check("G2: the framework host holds no shared code table",
            "shared_table" not in store_hpp and
            "CodeTable" not in store_hpp and
            not (root / "framework/platform/win32/imm32/dat_loader.hpp").is_file() and
            not (root / "framework/platform/win32/imm32/dat_loader.cpp").is_file())
    c.check("G2: reload lets the scheme refresh its data (reload_data hook)",
            "scheme_instance().reload_data()" in
            read(root, "framework/platform/win32/imm32/session_store.cpp"))
    # Audit 2026-11-17 §2.2: reload must refresh data BEFORE dropping
    # sessions (data-first), so a throwing reload_data leaves the old
    # sessions consistent with the old data.
    reload_body = function_body(
        read(root, "framework/platform/win32/imm32/session_store.cpp"),
        r"void\s+reload\s*\(\s*\)")
    c.check("G2: reload refreshes data before dropping sessions (data-first)",
            reload_body is not None and
            reload_body.index("reload_data()") < reload_body.index("clear()"))
    c.check("G2: the pinyin scheme owns its data (dat_source)",
            (root / "pinyin/include/rospinyin/dat_source.hpp").is_file() and
            (root / "pinyin/src/dat_source.cpp").is_file() and
            (root / "pinyin/host/dat_source_win.cpp").is_file() and
            "load_pinyin_table" in read(root, "pinyin/src/scheme.cpp") and
            "dat_filename" not in read(root, "pinyin/src/scheme.cpp"))
    composition_ui = read(root, "framework/platform/win32/ui/composition_window.cpp")
    c.check("G4: compositions decode as UTF-8 (CJK allowed)",
            "utf8_to_wide" in win32_host and "utf8_to_wide" in composition_ui)
    # Regression guard: PinyinSession::feed() is a no-op until on_select(true),
    # so a missing activation makes the IME silently swallow every pinyin key.
    # X2-d moved that call into the shared activation path; the assertion follows
    # it instead of pinning a line that no longer means anything.
    activate_body = function_body(entry_code, r"void activate_session\([^)]*\)")
    select_body = function_body(entry_code, r"BOOL\s+WINAPI\s+ImeSelect\s*\([^)]*\)")
    c.check("ImeSelect activates the engine session on select",
            activate_body is not None and "on_select(true)" in activate_body and
            select_body is not None and "activate_session(hIMC)" in select_body)

    # 5. Version resource (WBS 2.2.3).
    rc = read(root, "ime/rospinyin_res.rc")
    version_checks = {
        "FILETYPE=VFT_DRV": bool(re.search(r"FILETYPE\s+0x3L?\b", rc)),
        "FILESUBTYPE=VFT2_DRV_INPUTMETHOD": bool(re.search(r"FILESUBTYPE\s+0xBL?\b", rc)),
        "zh-CN/Unicode StringFileInfo block": 'BLOCK "080404b0"' in rc,
        # The langid now comes from a macro so a 0409 A/B control build can be
        # produced; the zh-CN default is asserted by the gate below.
        "Translation langid/1200 from ROSPINYIN_TRANSLATION_LANGID":
            bool(re.search(r"Translation\",\s*ROSPINYIN_TRANSLATION_LANGID,\s*1200", rc)),
        "OriginalFilename=rospinyin.ime": 'VALUE "OriginalFilename", "rospinyin.ime' in rc,
        "FileDescription names RosPinyin": "RosPinyin" in rc,
    }
    for label, ok in version_checks.items():
        c.check(f"version resource: {label}", ok)

    # 6. Loader-path behaviour (A1 / A1b, replacing the M0 #1 word blocklist).
    #    The N/N' probe runs (6 boots, release binary) showed that being
    #    delivered into the logon path is harmless; what hurts is doing
    #    failable work there and swallowing the failure. So the assertion is
    #    now "what may the attach path call", which also covers calls added
    #    later under a different spelling.
    dllmain = strip_cpp_comments(
        strip_trace_blocks(read(root, "framework/platform/win32/imm32/dllmain.cpp")))
    attach = dllmain.split("DLL_PROCESS_ATTACH", 1)[-1].split("break;", 1)[0]
    attach_calls = calls_in(attach)
    allowed_attach = {"DisableThreadLibraryCalls", "RegisterUIServerClass"}
    c.check("DLL_PROCESS_ATTACH calls only the class-registration allowlist",
            attach_calls <= allowed_attach,
            f"unexpected: {sorted(attach_calls - allowed_attach)}")

    ui_server = strip_cpp_comments(read(root, "framework/platform/win32/imm32/ui_server.cpp"))
    reg_body = function_body(ui_server, r"ATOM RegisterUIServerClass\([^)]*\)")
    reg_calls = calls_in(reg_body or "")
    c.check("UI class registration only calls RegisterClassExW "
            "(no window, registry or file work at load)",
            reg_body is not None and reg_calls <= {"RegisterClassExW"},
            "body missing" if reg_body is None else
            f"unexpected: {sorted(reg_calls - {'RegisterClassExW'})}")

    # A1b: refusing beats half-initialising. ImeInquire is the one entry point
    # imm32 must be able to trust; if it cannot fill the structure it has to
    # say so instead of letting the loader use garbage -- that silent-success
    # pattern is exactly what the reference IME did before the 0xF4.
    imm_src = strip_cpp_comments(read(root, "framework/platform/win32/imm32/imm_entry.cpp"))
    inquire_body = function_body(imm_src, r"BOOL WINAPI ImeInquire\([^)]*\)")
    dangerous_inquire = {"ImmInstallIME", "ImmInstallIMEW", "CreateFileA",
                         "CreateFileW", "CreateThread", "LoadLibraryA",
                         "LoadLibraryW", "RegisterClassExW"}
    inquire_calls = calls_in(inquire_body or "")
    c.check("ImeInquire can refuse and touches no loader/registry API",
            inquire_body is not None and "return FALSE" in inquire_body and
            not (inquire_calls & dangerous_inquire),
            "body missing" if inquire_body is None else
            ("no rejection path" if "return FALSE" not in inquire_body else
             f"unexpected: {sorted(inquire_calls & dangerous_inquire)}"))

    # 7. Installer contract (M0 #4, D3) and the surviving deployment
    #    preference: never make ourselves the default input language.
    installer = read(root, "tools/install-rospinyin/install.cpp")
    code = strip_cpp_comments(installer)

    # Positive allowlist: every registry key the installer can reach is either
    # our own HKCU bookkeeping key or the layout key it just created. A new
    # write -- whatever it is called -- needs a new subkey expression and
    # fails here, which is what a blocklist of words could not deliver.
    # P2 optional font pack adds one narrowly-scoped HKLM Fonts value; the
    # default-input-language preference is enforced separately below.
    # R3 adds two, both owned by the TIP branch: kTipStateKey is our own HKCU
    # backup slot, and kPreloadKey is the layout list that only /tsfdefault
    # may rewrite (pinned by the R3 checks further down).
    # 2026-12-14 adds kFontLinkKey: the font pack's fallback chain. Additive by
    # construction (append one line per family, never clear a list), and /u
    # removes exactly that line -- pinned immediately below.
    # R3/T2 adds kChineseLayoutKey: LiberNT ships no 00000804 layout, so /tsf
    # creates that one key (only when missing) and /tsfu deletes it only when
    # the marker says we made it -- both pinned further down.
    # 2026-12-14 adds kUserProfileKey: activate_default_textservice's
    # find_user_input_method reads HKCU\Control Panel\International\User
    # Profile\<tag> for the "0804:{CLSID}{Profile}" DWORD. intl.cpl writes it
    # on Windows; LiberNT ships no equivalent, so /tsf writes exactly that one
    # value and /tsfu removes it (both pinned in the R3 block below).
    # 2026-12-15 adds kInternationalKey and kImeKey (DEF-015/016): the TIP
    # cannot be activated unless the user Locale matches the profile language,
    # and 0804 cannot load at all while the image's msctfime.ime lacks
    # IME_PROP_UNICODE. /tsf writes exactly one value in each key, backs the
    # old value up in kTipStateKey first, and /tsfu puts it back -- pinned in
    # the R3 block below.
    allowed_subkeys = {"kRegInstall", "sub", "kFontsKey", "kTipStateKey",
                       "kPreloadKey", "kTipClsidKey", "kFontLinkKey",
                       "kChineseLayoutKey", "kUserProfileKey",
                       "kInternationalKey", "kImeKey"}
    # `root` is the hive parameter of the three REG_SZ helpers added for
    # DEF-015/016; it is not a free pass -- the check right below pins every
    # call site of those helpers to one of the two real hives.
    allowed_hives = {"HKEY_CURRENT_USER", "HKEY_LOCAL_MACHINE",
                     "HKEY_CLASSES_ROOT", "root"}
    writes = reg_key_writes(code)
    # Namespace-qualified constants are the same key as the bare name.
    def bare_subkey(expr: str) -> str:
        # `sub` and `sub.c_str()` denote the same key; the allowlist names the
        # variable, so drop the accessor syntax before comparing (2026-12-14:
        # the user-profile write passes sub.c_str() and was reported as an
        # unknown key even though `sub` is allowed).
        name = expr.rsplit("::", 1)[-1].strip()
        return name.replace(".c_str", "").replace("()", "").replace(" ", "")

    bad_writes = [(h, s) for h, s in writes
                  if h not in allowed_hives or
                  bare_subkey(s) not in allowed_subkeys]
    c.check("installer registry writes stay in the narrow allowlist "
            "(own HKCU key, layout key, optional Fonts key, FontLink, TIP keys)",
            bool(writes) and not bad_writes,
            "no Reg*Key call found" if not writes else str(bad_writes))
    # The REG_SZ helpers take the hive as an argument, so the allowlist above
    # cannot see it. Pin the call sites instead: only the per-user international
    # key and the machine IMM key may be touched, and only through them.
    helper_hives = set(re.findall(
        r"\b(?:read_sz_value|write_sz_value|delete_sz_value)\s*\(\s*"
        r"(HKEY_[A-Z_]+)\s*,", code))
    c.check("the REG_SZ helpers are only called with a real HKEY_* constant",
            bool(helper_hives) and
            helper_hives <= {"HKEY_CURRENT_USER", "HKEY_LOCAL_MACHINE"},
            f"hives: {sorted(helper_hives)}")

    # Every place that formats a registry path must start from kKeyboardLayouts.
    # `sub` appears in both the install and the uninstall path, so a rule that
    # only looked at the first occurrence would let the second one drift.
    path_builds = []
    for m in re.finditer(r"\bswprintf\s*\(", code):
        args = split_top_level(call_arguments(code, m.end() - 1))
        if len(args) >= 4 and "\\\\" in args[2]:
            path_builds.append(args[3])
    c.check("every formatted layout subkey starts from kKeyboardLayouts",
            bool(path_builds) and all(b == "kKeyboardLayouts" for b in path_builds),
            f"prefixes: {sorted(set(path_builds))}")

    # Negative: the API that would make us the default input language. This is
    # a preference now, not a red line -- ReactOS writes the Preload entry
    # itself inside ImmInstallIMEW -- but we still must not do it ourselves.
    default_layout_apis = ["ActivateKeyboardLayout", "SystemParametersInfo",
                           "ImmSetDefaultLayout", "LoadKeyboardLayoutW",
                           "LoadKeyboardLayoutA"]
    api_hits = [w for w in default_layout_apis if w in code]
    c.check("installer never sets the default input language",
            not api_hits, ", ".join(api_hits))

    c.check("installer uses the HKL returned by ImmInstallIMEW "
            "instead of a hard-coded id",
            "ImmInstallIMEW" in code and "save_hkl(hkl)" in code and
            "E0100804" not in code)
    steps = ["/step1", "/step2", "/step3", "/step4", "/status", "/u", "/i",
             "/fontinstall", "/tsf", "/tsfdefault", "/tsfu"]
    c.check("installer exposes step-by-step registration commands",
            all(s in code for s in steps),
            ", ".join(s for s in steps if s not in code))

    # R3 (2026-12-14): the LiberNT TIP package. Four properties are pinned
    # because each one fails silently or breaks a working install:
    #   a) IMM and TIP are mutually exclusive on one 0804, in both directions;
    #   b) the TIP payload is dll + dat + lexicon, the same three files the
    #      runtime needs, copied through the native (non-redirected) view;
    #   c) a default layout is written ONLY in the explicit /tsfdefault branch,
    #      after a backup, and /tsfu restores it;
    #   d) the installer's identifiers equal the frozen ones in tip/guids.hpp.
    tip_cli = code
    cli_wmain = function_body(tip_cli, r"int wmain\(int argc, wchar_t\*\* argv\)") or ""
    install_tip_body = function_body(
        tip_cli, r"int install_tip\(bool make_default\)") or ""
    uninstall_tip_body = function_body(tip_cli, r"int uninstall_tip\(\)") or ""
    apply_preload_body = function_body(
        tip_cli, r"int apply_preload_default\(\)") or ""
    read_preload_body = function_body(
        tip_cli, r"bool read_preload\(std::vector<std::wstring>\* out\)") or ""
    write_preload_body = function_body(
        tip_cli,
        r"bool write_preload\(const std::vector<std::wstring>& ids\)") or ""
    tip_copy_body = function_body(
        tip_cli, r"int tip_copy_one\(const wchar_t\* name\)") or ""
    regsvr32_body = function_body(
        tip_cli, r"int run_regsvr32\(const wchar_t\* dll_path, bool unregister\)") or ""

    c.check("R3: IMM 与 TIP 双包在 0804 上双向强制互斥",
            "imm_package_present()" in install_tip_body and
            "tip_registered()" in function_body(
                tip_cli, r"int step1_copy_payload\(\)") and
            "tip_dll_present()" in function_body(
                tip_cli, r"int step1_copy_payload\(\)"))

    c.check("R3: HKCR CLSID 只被只读探测，注册/反注册交给 TIP 的 regsvr32",
            tip_cli.count("kTipClsidKey") == 2 and
            "kTipClsidKey" in (function_body(
                tip_cli, r"bool tip_registered\(\)") or "") and
            "RegSetValueExW" not in (function_body(
                tip_cli, r"bool tip_registered\(\)") or ""),
            f"kTipClsidKey occurrences: {tip_cli.count('kTipClsidKey')}")

    c.check("R3: TIP 按 dll + dat + lexicon 三件成套拷贝并逐件校验",
            "tip::kTipDllFileName" in install_tip_body and
            "kDatFileName" in install_tip_body and
            "kLexiconFileName" in install_tip_body and
            "tip_verify_copy" in install_tip_body)

    c.check("R3: TIP 文件与 regsvr32 走 native System32 视图（x64 TIP 读真 System32）",
            "Wow64DisableWow64FsRedirection" in tip_cli and
            "Wow64RedirectionScope" in tip_copy_body and
            "Wow64RedirectionScope" in regsvr32_body and
            "GetSystemDirectoryW" in regsvr32_body)

    c.check("R3: 默认布局只在 /tsfdefault 显式分支写入，且先备份后写",
            "if (make_default)" in install_tip_body and
            "apply_preload_default()" in install_tip_body and
            'L"/tsf") == 0) return install_tip(false)' in cli_wmain and
            'L"/tsfdefault") == 0) return install_tip(true)' in cli_wmain and
            "write_tip_state(kPreloadBackupValue" in apply_preload_body and
            "write_preload(want)" in apply_preload_body and
            "restore_preload_default()" in uninstall_tip_body and
            'L"/tsfu") == 0) return uninstall_tip()' in cli_wmain)

    c.check("R3: Preload 键只被 read/write_preload 触碰（改动面最小）",
            tip_cli.count("kPreloadKey") == 3 and
            "kPreloadKey" in read_preload_body and
            "kPreloadKey" in write_preload_body,
            f"kPreloadKey occurrences: {tip_cli.count('kPreloadKey')}")

    # The 2026-12-08 TIP round lost half a day to a CLSID typed with one wrong
    # field (DCD62A6 instead of DCDB62A6). The installer needs the string form
    # for registry paths, so compare it against the binary definition rather
    # than trusting a second hand copy.
    tip_product_hdr = read(root, "tip/guids.hpp")
    installer_tip_hdr = read(root, "tools/install-rospinyin/tip_guids.hpp")
    product_clsid = guid_string_from_header(tip_product_hdr,
                                            "kClsidRosPinyinTip")
    product_profile = guid_string_from_header(tip_product_hdr,
                                              "kGuidRosPinyinTipProfile")
    c.check("R3: 安装器 TIP 标识与冻结 tip/guids.hpp 逐字段一致",
            product_clsid is not None and product_profile is not None and
            f'L"{product_clsid}"' in installer_tip_hdr and
            f'L"{product_profile}"' in installer_tip_hdr and
            f'L"0804:{product_clsid}"' in installer_tip_hdr,
            f"clsid={product_clsid} profile={product_profile}")

    # The GUI must stay a true single-exe installer. The CLI is the third
    # RCDATA payload, (M4) the word list is the fourth and (P1) the U-mode
    # component index is the fifth. windres needs escaped string macros here:
    # bare 0xHH byte lists are stored as 16-bit words and silently double the
    # blob.
    gui_res = read(root, "tools/install-rospinyin/gui_res.rc")
    gui_code = strip_cpp_comments(
        read(root, "tools/install-rospinyin/gui.cpp"))
    payload_header = read(root, "tools/install-rospinyin/payload_base64.hpp")
    names = ("IME", "DAT", "CLI", "LEX", "UMODE")
    c.check("GUI embeds five byte-exact RCDATA payloads",
            all(f"ROSPINYIN_IDR_{n}_PAYLOAD" in gui_res and
                (f"ROSPINYIN_{n}_PAYLOAD_RC_BYTES" in gui_res or
                 f"ROSPINYIN_{n}_PAYLOAD_RC_BYTES_0" in gui_res) and
                f"ROSPINYIN_{n}_PAYLOAD_BYTES" not in gui_res
                for n in names),
            "RCDATA must use escaped string macros, not 0xHH byte lists")
    # M4 windres workaround: LEX is split into 8 RCDATA segments because one
    # 116k-literal blob hangs windres (O(n^2)). Pin the geometry so a future
    # "simplification" back to a single blob cannot silently break the build.
    c.check("M4: word list is split into windres-safe RCDATA segments",
            "ROSPINYIN_LEX_RCDATA_SEGMENTS 8" in payload_header and
            all(f"ROSPINYIN_LEX_PAYLOAD_RC_BYTES_{i}" in gui_res
                for i in range(8)) and
            "load_lexicon_resource_bytes" in gui_code,
            "8 segments keep windres fast; GUI must concatenate in ID order")
    c.check("GUI does not look for a loose CLI beside itself",
            "module_dir" not in gui_code and
            "ROSPINYIN_IDR_CLI_PAYLOAD" in gui_code,
            "single-exe contract")
    # M4: the generated header must contain the LEX constants, and GUI/CLI
    # must agree on the exact word-list file name.
    c.check("M4: generated payload header carries the word list",
            "ROSPINYIN_IDR_LEX_PAYLOAD 104" in payload_header and
            "kLexUncompressedSize = 6530601" in payload_header and
            "kLexCompressedSize" in payload_header and
            "kLexCrc32" in payload_header,
            "re-run pack_payload.py after changing the word list")
    c.check("M4: GUI and CLI use the same word-list file name",
            "kLexiconFileName" in gui_code and
            "kLexiconFileName" in strip_cpp_comments(
                read(root, "tools/install-rospinyin/install.cpp")),
            "GUI extracts the word list under the name the CLI copies")
    # P1: the generated header must carry the 5th payload constants and GUI/CLI
    # must agree on the exact file name the runtime loader reads.
    c.check("P1: generated payload header carries the U-mode index",
            "ROSPINYIN_IDR_UMODE_PAYLOAD 115" in payload_header and
            "kUmodeUncompressedSize = 602651" in payload_header and
            "kUmodeCompressedSize" in payload_header and
            "kUmodeCrc32" in payload_header and
            "kUmodeCompressedSha256" in payload_header,
            "re-run pack_payload.py after regenerating rospinyin-umode.dat")
    c.check("P1: GUI and CLI use the same U-mode file name",
            "kUmodeFileName" in gui_code and
            "kUmodeFileName" in strip_cpp_comments(
                read(root, "tools/install-rospinyin/install.cpp")),
            "GUI extracts the U-mode index under the name the CLI copies")
    # DEF-029 (2026-12-17): the GUI installer's checked-in payload embeds a
    # COPY of rospinyin.ime. Rebuilding the IME without regenerating that
    # header silently shipped the pre-ArtCraft IME (old comma-shaped toolbar
    # icon on 6082). Pin the guard script and its CI wiring so the drift can
    # no longer pass a release unnoticed.
    gui_payload_guard = read(root, "tools/check_gui_payload.py")
    ci_release = read(root, ".github/workflows/ci.yml")
    c.check("DEF-029: GUI 内嵌 IME 与发布 IME 一致性门禁就位",
            "embedded_source_sha" in gui_payload_guard and
            "built IME sha256" in gui_payload_guard and
            "re-run tools/install-rospinyin/pack_payload.py" in
                gui_payload_guard and
            "python3 tools/check_gui_payload.py --ime stage/rospinyin.ime"
                in ci_release and
            "source SHA-256:" in payload_header and
            "kImeCompressedSize" in payload_header)

    # 8. One layout name across DLL, resources and installer.
    header = read(root, "ime/rospinyin.h")
    places = {
        "ime/rospinyin.h": LAYOUT_TEXT in header,
        "ime/rospinyin_res.rc": LAYOUT_TEXT in rc,
        "tools/install-rospinyin/install.cpp": LAYOUT_TEXT in installer,
    }
    c.check("layout text is identical in header, resources and installer",
            all(places.values()),
            ", ".join(k for k, v in places.items() if not v))

    # 9. Core files exist and the engine contract is host-testable.
    for rel in ["framework/include/imfw/engine.hpp",
                "framework/include/imfw/scheme.hpp",
                "framework/include/imfw/session.hpp",
                "framework/src/engine.cpp",
                "framework/platform/win32/imm32/dllmain.cpp",
                "framework/platform/win32/imm32/imm_entry.cpp",
                "framework/platform/win32/imm32/key_translate.cpp",
                "framework/platform/win32/imm32/result_string.cpp",
                "framework/platform/win32/imm32/trace_line.cpp",
                "framework/platform/win32/imm32/win32_host.cpp",
                "framework/platform/win32/ui/README.md",
                "pinyin/include/rospinyin/scheme.hpp",
                "pinyin/src/scheme.cpp",
                "ime/scheme_reg.cpp",
                "tests/session_test.cpp",
                "tools/syntax_stub/windows.h"]:
        c.check(f"present: {rel}", (root / rel).is_file())

    # The reusable framework must stay free of pinyin knowledge: the plugin
    # seam is imfw::Scheme (see framework/README.md).
    scheme_cpp = read(root, "pinyin/src/scheme.cpp")
    ui_server = read(root, "framework/platform/win32/imm32/ui_server.cpp")
    c.check("UI server class name comes from the Scheme",
            "ui_server_class" in ui_server and
            "L\"RosPinyinUISrv\"" in scheme_cpp)
    # IMM32 truncates the ImeInquire class name into IMEINFOEX.wszUIClass[16]
    # and then looks it up; 16+ characters means imm32 rejects the IME with
    # fLoadFlag=1 and nothing else to show for it. Guard the contract here so
    # the failure cannot come back through a rename.
    uiclass = re.search(r'kUiServerClass\[\]\s*=\s*L"([^"]*)"', scheme_cpp)
    c.check("ImeInquire UI class name fits IMEINFOEX.wszUIClass[16]",
            uiclass is not None and len(uiclass.group(1)) <= 15,
            f"len={len(uiclass.group(1))}" if uiclass else "kUiServerClass not found")
    # X2-a0 (audit A-P0-2): the assembly supplies the *factory*; the framework
    # owns scheme_instance(). Assert the definition form rather than the bare
    # word, because the word legitimately appears in the file's comments ("it
    # does not define scheme_instance()") — the first version of this check
    # passed on that comment alone, which is exactly the kind of false green
    # this gate exists to prevent.
    scheme_reg = strip_cpp_comments(read(root, "ime/scheme_reg.cpp"))
    c.check("scheme_reg hands the framework its Scheme (X2-a0: factory, not the entry point)",
            "Scheme* scheme_factory()" in scheme_reg and
            "PinyinScheme" in scheme_reg and
            "Scheme& scheme_instance" not in scheme_reg)
    c.check("X2-a0: the injection seam lives in the reusable core (imfw-engine)",
            (root / "framework/include/imfw/scheme_registry.hpp").is_file() and
            "src/scheme_registry.cpp" in read(root, "framework/CMakeLists.txt"))
    # The seam's second consumer: a letters-only scheme in samples/ assembled by
    # -DROSPINYIN_SCHEME=toy. G4 says a second input method needs no framework
    # edit; this is the cheapest standing proof that the claim still holds.
    scheme_reg_toy = read(root, "ime/scheme_reg_toy.cpp")
    c.check("X2-a0: the toy scheme is assembled through the same three lines",
            "Scheme* scheme_factory()" in scheme_reg_toy and
            "ToyScheme" in scheme_reg_toy and
            "ROSPINYIN_SCHEME" in read(root, "ime/CMakeLists.txt"))
    # X2-b: the host smoke test must exist *and be registered*, because a test
    # file nobody runs is worse than no file (it looks like coverage). The
    # static half checks registration and that the expected log really pins the
    # toggle; ctest listing it is the runtime half.
    smoke_src = read(root, "tests/host_smoke_test.cpp")
    c.check("X2-b: host smoke is present and registered in ctest",
            (root / "tests/host_smoke_test.cpp").is_file() and
            "add_test(NAME host-smoke" in read(root, "tests/CMakeLists.txt") and
            "check_log(" in smoke_src and
            "set_open(0)" in smoke_src and
            "feed:z" in smoke_src)

    # 状态指示器 (2026-11-19): Shift switches the IME's Chinese/English state,
    # *not* the keyboard layout. Both halves have a way to regress that no unit
    # test can see, so they are pinned here:
    #
    #   * the caption must be composed from fOpen. This check is deliberately
    #     two-sided: the new call must be there AND the old direct
    #     scheme.toolbar_label() must be gone, because "toolbar_label appears
    #     somewhere" was true both before and after the fix -- the same
    #     false-green shape the X2-a0 check above was rewritten for.
    #   * fOpen can move without this DLL being told (imm32's Ctrl+Space sets it
    #     directly), so the toolbar is synced from the key path. Two call
    #     sites: every message, plus right after the Shift gesture. Counted, so
    #     deleting either one fails even though the other keeps compiling.
    ime_ui_win32 = strip_cpp_comments(
        read(root, "framework/platform/win32/ui/ime_ui.cpp"))
    entry_win32 = strip_cpp_comments(
        read(root, "framework/platform/win32/imm32/imm_entry.cpp"))
    soft_key_win32 = strip_cpp_comments(
        read(root, "framework/platform/win32/ui/soft_keyboard.cpp"))
    ui_window_win32 = strip_cpp_comments(
        read(root, "framework/platform/win32/ui/ui_window.cpp"))
    ime_ui_bridge = strip_cpp_comments(
        read(root, "framework/platform/win32/imm32/ime_ui.h"))
    # M6/P9 S2 owner rework: the text caption is gone. All six state bits
    # (open, fullwidth, punctuation language, glyph tier, sentence, soft-key
    # visibility) are painted INTO the seven icons through the platform-free
    # ToolbarState mapping. The old caption composer must not be used by the
    # Win32 bridge any more.
    c.check("状态指示器: Win32 工具条图标承载 fOpen+全半角+中英标点+快全+整句状态",
            "ctx.toolbar.set_state(icons)" in ime_ui_win32 and
            "const ToolbarState icons{" in ime_ui_win32 and
            "toolbar_text_with_mode_width" not in read(
                root, "framework/include/imfw/toolbar_text.hpp") and
            "toolbar_text_with_mode_width" not in read(
                root, "framework/src/toolbar_text.cpp") and
            "scheme.toolbar_label()" not in ime_ui_win32 and
            "add_test(NAME toolbar-state" in read(root, "tests/CMakeLists.txt") and
            "add_test(NAME toolbar-text" in read(root, "tests/CMakeLists.txt"))
    # R11: the punctuation button is a SEPARATE persisted control. Pin both
    # halves: the toolbar dispatches its own action, the UI bridge routes it
    # through the scheme (which owns the settings blob) and updates the live
    # session gate; the settings dialog must NOT duplicate the control.
    toolbar_window_win32 = strip_cpp_comments(
        read(root, "framework/platform/win32/ui/toolbar_window.cpp"))
    settings_dialog_win32 = strip_cpp_comments(
        read(root, "framework/platform/win32/ui/settings_dialog.cpp"))
    c.check("R11: 独立中英标点按钮接线且不改字符宽度",
            "case ui::ToolbarAction::TogglePunctuation:" in ime_ui_win32 and
            "scheme_instance().toggle_punctuation_mode()" in ime_ui_win32 and
            "state->punct_fullwidth = !english" in ime_ui_win32 and
            "ToolbarIcon::Punctuation" in toolbar_window_win32 and
            "active_[i] ? kPunctuationZh : kPunctuationEn" in toolbar_window_win32 and
            "ID_ENG_PUNCT" not in settings_dialog_win32 and
            "bool toggle_punctuation_mode() const" in read(
                root, "pinyin/include/rospinyin/scheme.hpp"))
    c.check("状态指示器: the key path syncs the toolbar (per message + after Shift)",
            entry_win32.count("imfw::UiToolbarSetOpen(") >= 2,
            f"call sites={entry_win32.count('imfw::UiToolbarSetOpen(')}")

    # 2026-12-01 UI-ICON-SPEC.md adjustment (R12): the design-time PNGs are
    # compiled into ui_icon_raster.hpp and blitted as spans. 2026-12-15
    # ArtCraft vector redraw: all seven buttons (13 states x 2 products) come
    # from the .vectorcraft masters, so toolbar_window.cpp has no GDI font or
    # geometric painter left; the live Scheme accent picks the product set.
    toolbar_state_hdr = read(root,
        "framework/platform/win32/ui/toolbar_state.hpp")
    scheme_hdr = read(root, "framework/include/imfw/scheme.hpp")
    c.check("R12: 最新图标方案落地（ArtCraft 矢量重绘 7 按钮全栅格 + 注入主题色）",
            '#include "ui_icon_raster.hpp"' in toolbar_window_win32 and
            toolbar_window_win32.count("draw_raster(dc, raster_for(") >= 7 and
            "draw_glyph_text" not in toolbar_window_win32 and
            "CreateUiFont" not in toolbar_window_win32 and
            "Ellipse(" not in toolbar_window_win32 and
            "active_[i] ? kOpenOn : kOpenOff" in toolbar_window_win32 and
            "active_[i] ? kWidthFull : kWidthHalf" in toolbar_window_win32 and
            "active_[i] ? kPunctuationZh : kPunctuationEn" in toolbar_window_win32 and
            "active_[i] ? kGlyphFull : kGlyphQuick" in toolbar_window_win32 and
            "active_[i] ? kSentenceOn : kSentenceOff" in toolbar_window_win32 and
            "raster_for(accent_, kSettings)" in toolbar_window_win32 and
            "active_[i] ? kKeyboardOn : kKeyboardOff" in toolbar_window_win32 and
            "kxingmaGlyphQuick" in toolbar_window_win32 and
            "kpinyinGlyphFull" in toolbar_window_win32 and
            "kpinyinOpenOff" in toolbar_window_win32 and
            "petals" not in toolbar_window_win32 and
            "bool fullwidth = false" in toolbar_state_hdr and
            "std::uint32_t accent_rgb = 0" in toolbar_state_hdr and
            "virtual std::uint32_t accent_rgb() const noexcept { return 0; }"
                in scheme_hdr and
            "std::uint32_t PinyinScheme::accent_rgb()" in
                read(root, "pinyin/src/scheme.cpp"))

    # R13 (owner 2026-12-01): the previous "title bar" was painted inside a
    # WS_POPUP client area, so there was no native caption/close button and no
    # way to switch/close the keyboard. Require the real caption, the client
    # tab strip and a WM_CLOSE path that hides rather than destroys.
    c.check("R13: 软键盘用系统标题栏+关闭按钮（页签在客户区顶部）",
            "WS_CAPTION | WS_SYSMENU" in soft_key_win32 and
            "AdjustWindowRectEx(" in soft_key_win32 and
            "void SoftKeyboardWindow::on_close()" in soft_key_win32 and
            "kTitleHeight" not in soft_key_win32 and
            "close_rect" not in soft_key_win32 and
            "case WM_CLOSE:" in ui_window_win32 and
            "DefWindowProcW(hwnd, msg, wp, lp);" in ui_window_win32)

    # R14: a visible soft keyboard maps physical printable keys to the symbol
    # under them on the selected page. Both halves must exist: claiming the
    # key in ImeProcessKey and emitting the symbol in ImeToAsciiEx.
    c.check("R14: 物理键直接上屏当前页软键盘符号",
            "bool SoftKeyboardWindow::symbol_for_vk(" in soft_key_win32 and
            "bool UiSoftKeySymbol(" in ime_ui_bridge and
            "bool UiSoftKeySymbol(" in ime_ui_win32 and
            entry_win32.count("imfw::UiSoftKeySymbol(") == 2 and
            "emit_commit(hIMC, lpTransMsgList, soft_symbol)" in entry_win32)

    # R15 (owner 2026-12-01): "全半角切换无效" had two causes -- the toolbar
    # toggle never persisted, and English-mode ASCII bypassed the IME entirely.
    # 2026-12-02: width is PER-SESSION. New sessions are always halfwidth,
    # only the toolbar button / Ctrl+Shift+Space flips them, and English mode
    # widens every printable ASCII unit (letters come from Scheme::input_char,
    # not from event.ch -- reading only event.ch widened digits only).
    # P2 (owner 2026-12-13): the switch must also reach the CHINESE state for
    # digits, letters and symbols. The English claim keeps its `!is_open()`
    # gate, and the Chinese claim is the separate idle resolver -- pin both so
    # a future edit cannot drop one half again.
    host_key_src = strip_cpp_comments(read(root, "framework/src/host_key.cpp"))
    session_state_hdr = read(root, "framework/include/imfw/session_state.hpp")
    settings_hdr = read(root, "framework/include/imfw/settings.hpp")
    c.check("R15/R19: 会话级半角默认 + 全角覆盖字母/数字/符号",
            "bool fullwidth = false" in settings_hdr and
            "bool fullwidth = false" in toolbar_state_hdr and
            "session.fullwidth = false;" in session_state_hdr and
            "session.fullwidth = !session.fullwidth;" in host_key_src and
            "state->fullwidth = !state->fullwidth;" in ime_ui_win32 and
            "char32_t printable_ascii_unit(" in host_key_src and
            "char32_t chinese_idle_fullwidth_unit(" in host_key_src and
            "!host.is_open() && session.fullwidth" in host_key_src and
            "host.is_open() && session.fullwidth && !session.composing"
                in host_key_src and
            "apply_character_width(std::u32string(1, cp), true)"
                in host_key_src and
            "apply_character_width(std::u32string(1, unit), true)"
                in host_key_src)

    # R15/R23: right-clicking the keyboard icon opens a 25-category menu, and
    # every symbol page fills all 48 printable slots instead of blank keys.
    toolbar_window_hdr = read(root,
        "framework/platform/win32/ui/toolbar_window.h")
    soft_key_data = read(root,
        "framework/platform/win32/ui/soft_keyboard_data.hpp")
    soft_key_data_test = read(root, "tests/soft_keyboard_data_test.cpp")
    c.check("R15/R23: 软键盘按钮右键选 25 类且每页填满 48 键",
            "using PageHandler" in toolbar_window_hdr and
            "kPageCommandBase" in toolbar_window_win32 and
            "soft_key_tab_label(i)" in toolbar_window_win32 and
            "set_page_handler(&on_toolbar_select_page" in ime_ui_win32 and
            "ctx->keyboard.select_page(page_index)" in ime_ui_win32 and
            "void SoftKeyboardWindow::select_page(" in soft_key_win32 and
            "every symbol page now fills all 48 printable slots" in soft_key_data and
            "each page fills all 48 printable keys" in soft_key_data_test)

    # R16/R18/R23 + 2026-12-06 owner rework: Chinese page labels replace
    # 1..9/A..C in one data table; the strip is now TWO rows of 9 cells with
    # an "其他" dropdown holding every page past the first 17; the caption
    # carries "Rose软键盘-<page>"; the WHOLE toolbar is draggable with a
    # click/drag threshold instead of a 4 px grip.
    ui_window_hdr = read(root, "framework/platform/win32/ui/ui_window.h")
    ui_window_src = strip_cpp_comments(
        read(root, "framework/platform/win32/ui/ui_window.cpp"))
    c.check("R16/R23/2026-12-06: 中文短名页签两排 + 其他下拉共用绘制/命中",
            "kSoftKeyTabLabels" in soft_key_data and
            "soft_key_tab_label(" in soft_key_data and
            "kSoftKeyMenuKeys" not in soft_key_data and
            "soft_key_menu_key" not in soft_key_data and
            "kPrimarySoftKeyPageCount = 17" in soft_key_data and
            "soft_key_page_is_primary(" in soft_key_data and
            "L\"序号\"" in soft_key_data and
            "L\"数字\"" in soft_key_data and
            "L\"音标\"" in soft_key_data and
            "L\"上下标\"" in soft_key_data and
            "L\"拉丁\"" in soft_key_data and
            "kTabsPerRow = 9" in soft_key_win32 and
            "kTabRows = 2" in soft_key_win32 and
            "kSoftKeyTabCellCount == kTabsPerRow * kTabRows" in soft_key_win32 and
            "kOtherTabIndex" in soft_key_win32 and
            "std::wstring window_title(SoftKeyPage page)" in soft_key_win32 and
            "L\"Rose软键盘-\"" in soft_key_win32 and
            "show_other_menu" in soft_key_win32 and
            "TrackPopupMenu" in soft_key_win32 and
            "TPM_BOTTOMALIGN" in soft_key_win32 and
            "x >= cell.left && x < cell.right && y >= cell.top"
                in soft_key_win32 and
            "soft_key_tab_label(i)" in soft_key_win32 and
            "tab label matches the Chinese short name" in soft_key_data_test and
            "exactly one space key per page" in soft_key_data_test and
            "every key face has a case" in soft_key_data_test and
            "L\"RoseSymbol\"" in ui_window_src and
            "CreateFontIfResolved" in ui_window_src)
    c.check("R17: 软键盘可见时物理键直发当前页符号（回归钉死）",
            "bool SoftKeyboardWindow::symbol_for_vk(" in soft_key_win32 and
            entry_win32.count("imfw::UiSoftKeySymbol(") == 2 and
            "emit_commit(hIMC, lpTransMsgList, soft_symbol)" in entry_win32 and
            "every printable key has a symbol on every page" in soft_key_data_test)

    # DEF-010 (2026-12-06): the physical-key scan list used ASCII 0x60 for the
    # backquote key, but Win32's VK is VK_OEM_3=0xC0; the key never highlighted
    # nor emitted. The full VK map + scan list now live in an OS-free header,
    # host-tested against each other, with static_asserts pinning the numeric
    # values to the real Win32 macros in the Win32 TU.
    vk_hdr = read(root,
        "framework/platform/win32/ui/soft_keyboard_vk_win32.hpp")
    c.check("DEF-010: VK→物理键映射与扫描序列 OS-free 可测 + 反引号修复",
            "soft_key_physical_from_vk(" in vk_hdr and
            "kSoftKeyPhysicalScanVks" in vk_hdr and
            "Oem3 = 0xC0" in vk_hdr and
            "soft_key_vk::Oem3,  // DEF-010" in vk_hdr and
            "SVK::Oem3 == VK_OEM_3" in soft_key_win32 and
            "kSoftKeyPhysicalScanVks" in soft_key_win32 and
            "ASCII 0x60 is not a mapped VK" in soft_key_data_test and
            "backquote VK is in the physical scan sequence" in soft_key_data_test)
    # M6 font delivery (2026-12-06): RoseSymbol was a hard dependency of the
    # soft-keyboard key faces but only ever hand-installed into test VMs. Pin
    # the whole chain so it cannot silently revert to "works in the VM only":
    # generated text header in-tree + reproducible recipe + OFL license +
    # both GUI installers auto-installing + both release jobs shipping the
    # standalone asset + no binary .ttf committed.
    font_meta = read(root, "framework/include/imfw/rose_symbol_font.hpp")
    font_win = read(root, "tools/shared/rose_symbol_install.hpp")
    font_cleanup = read(root, "tools/shared/rose_symbol_cleanup.hpp")
    font_script = read(root, "tools/fonts/build_rose_symbol.py")
    font_gen = read(root,
        "framework/include/imfw/generated/rose_symbol_font_data.hpp")
    gui_pinyin = read(root, "tools/install-rospinyin/gui.cpp")
    gui_xingma = read(root, "xingma/tools/install-gui/gui.cpp")
    cli_pinyin = read(root, "tools/install-rospinyin/install.cpp")
    cli_xingma = read(root, "xingma/tools/install/install.cpp")
    ci = read(root, ".github/workflows/ci.yml")
    gitignore = read(root, ".gitignore")
    c.check("M6 字体交付链：可复现生成 + OFL 独立授权单元 + 双线自动安装",
            root.joinpath("OFL.txt").is_file() and
            "SIL OPEN FONT LICENSE" in read(root, "OFL.txt") and
            "字体始终以 OFL 授权" in read(root, "NOTICE.txt") and
            "kFontSha256" in font_meta and
            "should_remove" in font_meta and
            "kRoseSymbolFontData" in font_gen and
            "SOURCE_SHA256" in font_script and
            "--emit-ttf" in font_script and
            "verify_embedded_bytes" in font_win and
            "rose::install(" in gui_pinyin and
            "rose::install(" in gui_xingma and
            "rose::uninstall(" in cli_pinyin and
            "rose::uninstall(" in cli_xingma and
            # 2026-12-16 发版口径（owner）：资产=三构建+并列工具/许可，字体不再以
            # 松散 .ttf 资产出现——它内嵌在两个安装器 payload 里（可复现生成链
            # 由上面的 font_script/font_gen 断言钉住），OFL.txt 作为独立授权单元
            # 与三个构建并列随 release 发布。
            "OFL.txt" in ci and
            "*.ttf" in gitignore)
    # DEF-011 (2026-12-12): the GUI used to clean the font *after* the CLI had
    # deleted the HKCU key that holds the ownership marker, so the font was
    # always classified as System and survived uninstall. Pin the corrected
    # ordering statically: both CLIs sample owned() before deleting that key,
    # and neither GUI tries to clean up the font itself any more.
    # The ordering is compared inside uninstall() only: R3 added a second
    # RegDeleteKeyW(HKEY_CURRENT_USER) call for the TIP state slot, and a
    # whole-file search would have compared against that unrelated call site.
    cli_pinyin_uninstall = function_body(
        strip_cpp_comments(cli_pinyin), r"int uninstall\(\)") or ""
    c.check("DEF-011: 字体卸载所有权在删键前捕获且仅由 CLI 清理",
            "needs_reboot_delete" in font_meta and
            "cleanup_ok" in font_meta and
            "MOVEFILE_DELAY_UNTIL_REBOOT" in font_cleanup and
            "CleanupOutcome uninstall(bool owned_snapshot" in font_cleanup and
            "rose::owned(" in cli_pinyin_uninstall and
            "RegDeleteKeyW(HKEY_CURRENT_USER" in cli_pinyin_uninstall and
            cli_pinyin_uninstall.index("rose::owned(") <
                cli_pinyin_uninstall.index(
                    "RegDeleteKeyW(HKEY_CURRENT_USER") and
            "rose::owned(" in cli_xingma and
            cli_xingma.index("rose::owned(") <
                cli_xingma.index('reg_delete_tree(HKEY_CURRENT_USER') and
            "rose::uninstall(" not in gui_pinyin and
            "rose::uninstall(" not in gui_xingma)
    # DEF-012 (2026-12-13): the soft keyboard's pressed-key mirror read
    # GetAsyncKeyState() only — a per-calling-thread-queue value that a window
    # whose thread holds no focus can never see — so a held physical key was
    # never painted. The fix is an explicit event from the IME key path (same
    # thread, plain call) with the poll kept as a freshness-gated fallback.
    # Three rules, each of which fails SILENTLY in the same way the bug did:
    #   (a) the forward sits in ImeProcessKey BEFORE the Shift and key-up early
    #       returns — those two are exactly the events the mirror needs, and
    #       moving the line below them still compiles and still looks right;
    #   (b) the window owns a state machine (note / freshness / reset) instead
    #       of reading the async key state on its own;
    #   (c) the polling scan survives for the no-IME-context case but is gated
    #       by fresh(), so the explicit answer wins and a lost key-up heals.
    soft_key_hdr = read(root, "framework/platform/win32/ui/soft_keyboard.h")
    press_hdr = read(root, "framework/include/imfw/soft_key_press.hpp")
    press_test = read(root, "tests/soft_key_press_test.cpp")
    c.check("DEF-012: 按键转发在 Shift/key-up 早返回之前（同线程直调）",
            "imfw::UiSoftKeyPress(" in entry_win32 and
            "UiSoftKeyPress(hIMC, uVirtKey, !event.key_up)" in entry_win32 and
            entry_win32.index("imfw::UiSoftKeyPress(") <
                entry_win32.index("event.kind == imfw::KeyKind::Shift") and
            entry_win32.index("imfw::UiSoftKeyPress(") <
                entry_win32.index("if (event.key_up)") and
            "void UiSoftKeyPress(rpimm::InputContext hIMC, UINT vk, bool down)"
                in ime_ui_win32 and
            "keyboard.note_physical_key(vk, down)" in ime_ui_win32)
    c.check("DEF-012: 按下态由显式状态机驱动且可复位（OS-free 可测）",
            "#include <imfw/soft_key_press.hpp>" in soft_key_hdr and
            "SoftKeyPress press_;" in soft_key_hdr and
            "void note_physical_key(UINT vk, bool down);" in soft_key_hdr and
            "kExplicitFreshMs = 500" in press_hdr and
            "void note_key(int slot_for_vk, bool down, std::uint32_t now_ms)"
                in press_hdr and
            "void reset() noexcept" in press_hdr and
            "void SoftKeyboardWindow::note_physical_key(" in soft_key_win32 and
            "press_.note_key(" in soft_key_win32 and
            "press_.reset();" in soft_key_win32 and
            "soft_key_mirror_slot_for_vk(" in soft_key_win32 and
            "add_test(NAME soft-key-press" in read(root, "tests/CMakeLists.txt") and
            "an unmapped key-UP does not darken a held key" in press_test)
    c.check("DEF-012: 轮询保留但被显式态仲裁，槽位映射与扫描表不另起一套",
            "press_.effective(physical_key_slot(), now)" in soft_key_win32 and
            "int effective(int polled_slot, std::uint32_t now_ms) const noexcept"
                in press_hdr and
            "a fresh explicit press beats polling" in press_test and
            "int SoftKeyboardWindow::physical_key_slot() const" in soft_key_win32 and
            soft_key_win32.count("pressed_slot_ = pressed;") == 2 and
            "soft_key_mirror_slot_for_vk" in vk_hdr and
            "same slot as the polling scan for every key" in press_test)
    # DEF-028 (2026-12-17): the soft-keyboard "其他" dropdown used to pop
    # TrackPopupMenu from WM_LBUTTONDOWN while the left button was still held,
    # so the release was consumed as a menu selection (bottom row "希伯来").
    # Pin three rules, each of which silently regresses if reverted:
    #   (a) the base window dispatches WM_LBUTTONUP to a virtual on_left_up;
    #   (b) on_click only ARMS the "其他" cell -- no TrackPopupMenu in it;
    #   (c) on_left_up re-hit-tests the cell before popping, and dismiss clears
    #       the arm, so a stale press cannot fire on an unrelated release.
    ui_window_hdr_28 = read(root, "framework/platform/win32/ui/ui_window.h")
    soft_key_hdr_28 = read(root, "framework/platform/win32/ui/soft_keyboard.h")
    c.check("DEF-028: 下拉菜单抬起触发而非按下触发（松开不再误选末项）",
            "virtual void on_left_up(int /*x*/, int /*y*/) {}"
                in ui_window_hdr_28 and
            "case WM_LBUTTONUP:" in ui_window_win32 and
            "self->on_left_up(x, y);" in ui_window_win32 and
            "void on_left_up(int x, int y) override;" in soft_key_hdr_28 and
            "bool other_tab_armed_ = false;" in soft_key_hdr_28 and
            "void SoftKeyboardWindow::on_left_up(int x, int y)"
                in soft_key_win32 and
            "other_tab_armed_ = true;" in soft_key_win32 and
            "if (!other_tab_armed_) return;" in soft_key_win32 and
            "hit_tab(x, y, &tab_cell) && tab_cell == kOtherTabIndex"
                in soft_key_win32 and
            "other_tab_armed_ = false;" in soft_key_win32 and
            soft_key_win32.count("other_tab_armed_ = false;") >= 2 and
            # TrackPopupMenu must live in show_other_menu, NOT in on_click.
            soft_key_win32.index("void SoftKeyboardWindow::show_other_menu()") <
                soft_key_win32.index("void SoftKeyboardWindow::on_click(") and
            soft_key_win32.count("TrackPopupMenu(") == 1)
    # P10 (2026-12-13): the WenJin pack is three files, ALL-OR-NOTHING, with
    # per-plane ownership. Three rules are worth pinning statically because
    # each one, broken, produces a silent half-install:
    #   (a) the OS-free table carries the full 64-hex SHA-256 of every plane;
    #   (b) /u samples the ownership bitmask BEFORE deleting the HKCU key that
    #       holds it -- the exact ordering bug DEF-011 fixed for RoseSymbol;
    #   (c) /fontinstall routes by the type of its argument instead of growing
    #       a second verb, and the single-file DROID path still exists.
    wenjin_hdr = read(root, "tools/install-rospinyin/wenjin_font.hpp")
    c.check("P10: 文津三件套常量/全量哈希/位图判据 OS-free 可测",
            "kWenjinPlaneCount = 3" in wenjin_hdr and
            "kWenjinAllMask = 0x7u" in wenjin_hdr and
            "WenJinMinchoP0-Regular.ttf" in wenjin_hdr and
            "WenJinMinchoP2-Regular.ttf" in wenjin_hdr and
            "WenJinMinchoP3-Regular.ttf" in wenjin_hdr and
            "2128e910bb0b335011470f38309678ca83a5f8116a09629d3b37c21b71de7f76"
            in wenjin_hdr and
            "62d6cde53928e610c1d836646885b5a20937847c2f0df35de4a8de234fe700bf"
            in wenjin_hdr and
            "1a782d99ba924eb5b80a0dabd57d6f49dd04abcbcf61459e23bac28aef39a270"
            in wenjin_hdr and
            "wenjin_state_label" in wenjin_hdr)
    # P2 (2027-01-01): the per-plane ownership *removal* rule is retired --
    # uninstall never removes WenJin fonts. Ownership bookkeeping (marker
    # value, bits) survives for /fontinstall and /status; the removal
    # predicate must not come back, and /u must still say out loud that a
    # plane survived (the DEF-011 lesson: silent survival hid for two rounds).
    c.check("P2: /u 不再卸载文津字体且逐平面如实报告",
            "uninstall never removes WenJin fonts" in cli_pinyin_uninstall and
            "should_remove_wenjin_plane" not in cli_pinyin and
            "should_remove_wenjin_plane" not in wenjin_hdr and
            "wenjin_owned_mask" in cli_pinyin and
            "wenjin_present_mask" in cli_pinyin_uninstall)
    c.check("P10: /fontinstall 按入参类型分流，DROID 单文件通道保留",
            "FILE_ATTRIBUTE_DIRECTORY" in cli_pinyin and
            "font_install_wenjin(source)" in cli_pinyin and
            "font_install_droid(source)" in cli_pinyin and
            "wenjin font   : " in cli_pinyin and
            "wenjin font reg: " in cli_pinyin)
    # P2 (2027-01-01): the CLI ships the soft-keyboard font with /step1 and
    # closes an already-loaded RosPinyin layout before /step2. Both were
    # found missing on the 2027-01-01 6082 report (blank soft keyboard after
    # an uninstall/reinstall cycle) and the 6081 overwrite-install error 3
    # (ImmInstallIMEW refuses while our layout is the session base layout --
    # win32k has exactly one unload guard, verified on 0.4.16-release).
    cli_pinyin_step1 = function_body(
        strip_cpp_comments(cli_pinyin), r"int step1_copy_payload\(\)") or ""
    cli_pinyin_step2 = function_body(
        strip_cpp_comments(cli_pinyin), r"int step2_install_layout\(\)") or ""
    ime_prep = read(root, "tools/install-rospinyin/ime_prep.hpp")
    c.check("P2: CLI /step1 随 payload 批次安装软键盘字体（硬失败）",
            "bundled RoseSymbol soft-keyboard "
                in cli_pinyin_step1 and
            "installed (ROSESYM.TTF); reboot to render key "
                in cli_pinyin_step1 and
            "present; left untouched" in cli_pinyin_step1 and
            "rose::install" in cli_pinyin_step1 and
            "kVerifyFailed" in cli_pinyin_step1)
    c.check("P2: /step2 先关闭已加载的本输入法布局（M4 §9.1 自动化）",
            "find_layout_by_ime_file" in cli_pinyin_step2 and
            "rose_layout_close" in cli_pinyin_step2 and
            "existing RosPinyin layout unloaded" in cli_pinyin_step2 and
            "find_layout_by_ime_file" in ime_prep and
            "rose_layout_close" in ime_prep and
            "KLF_REORDER" in ime_prep and
            "gspklBaseLayout" in ime_prep)
    c.check("P2: /status 报告当前布局加载态（诊断 'already loaded' 场景）",
            "ime layout" in cli_pinyin and
            "not loaded" in cli_pinyin)
    # P3 (2027-01-01): the WenJin presence probe moves into wenjin_probe.hpp
    # (split out of the OS-free wenjin_font.hpp so host tests on Linux never
    # drag <windows.h> into their chain) so the GUI completion dialog and the
    # main-window banner read the same truth as CLI /status from one
    # implementation (O-S8-2: the fixed 15-line download guide showed even
    # when all three planes were already on disk).
    wenjin_probe_p3 = read(root, "tools/install-rospinyin/wenjin_probe.hpp")
    steps_hpp_p3 = read(root, "tools/install-rospinyin/install_steps.hpp")
    c.check("P3: 文津在盘探测上移共享头，CLI/GUI 单点实现",
            "bool wenjin_font_path(unsigned plane, wchar_t* out"
                in wenjin_probe_p3 and
            "GetFileAttributesW" in wenjin_probe_p3 and
            "GetWindowsDirectoryW" in wenjin_probe_p3 and
            "unsigned wenjin_present_mask()" in wenjin_probe_p3 and
            "bool wenjin_font_path(unsigned plane" not in cli_pinyin and
            "unsigned wenjin_present_mask()" not in cli_pinyin and
            "font::wenjin_font_path" in cli_pinyin and
            "font::wenjin_present_mask()" in cli_pinyin)
    c.check("P3: GUI 文案按态——齐备一行确认，缺失列缺片并保留下载指引",
            "font_hint_message(unsigned present_mask)" in steps_hpp_p3 and
            "font_hint_banner(unsigned present_mask)" in steps_hpp_p3 and
            "文津宋体三片已就位" in steps_hpp_p3 and
            "尚缺：" in steps_hpp_p3 and
            "wenjin_missing_list(present_mask)" in steps_hpp_p3 and
            "kFontHintUrl" in steps_hpp_p3)
    c.check("P3: GUI 两处表面接入探测（弹窗 + 主窗 banner）",
            "font_hint_message(" in gui_pinyin and
            "wenjin_present_mask()" in gui_pinyin and
            "font_hint_banner(" in gui_pinyin and
            "kFontHintBanner.data()" not in gui_pinyin)
    # P4 (2027-01-01): DEF-034 -- the framework-owned toggles moved off
    # Ctrl+Shift (the system claims every Ctrl+Shift+X for layout switching,
    # silently switching the user away before the IME saw the key) onto
    # Ctrl+Alt+G / Ctrl+Alt+S / Ctrl+Alt+Space. One predicate shape, three
    # toggles; the Haiku mirror uses the same modifier set. This anchor pins
    # the predicate so a revert cannot slip back under the system hotkey.
    c.check("P4: DEF-034 热键换 Ctrl+Alt 前缀（谓词钉死防回退）",
            "ctrl && alt && !shift" in key_translate and
            "vk == kModeToggleVk && ctrl && alt" in key_translate and
            "vk == kSentenceToggleVk && ctrl && alt" in key_translate and
            "vk == kLanguageToggleVk && ctrl && alt" in key_translate and
            "ctrl && shift && !alt" not in key_translate and
            "kind_for(char32_t ch, int32 rawChar, bool ctrl, bool alt, bool shift)"
                in read(root, "framework/platform/haiku/key_translate_haiku.cpp"))
    # P5 / DEF-034: without IME_PROP_NEED_ALTKEY, ReactOS 0.4.16 win32k
    # IntImmProcessKey drops every KF_ALTDOWN key before ImeProcessKey, so the
    # Ctrl+Alt+G/S/Space predicates above are unreachable (G only survived by
    # accidentally matching a registry IME hotkey). Pin both the bit and its use.
    c.check("P5: ImeInquire 声明 IME_PROP_NEED_ALTKEY（0.4.16 Alt 组合键门）",
            "kPropNeedAltKey = 0x00000008" in
                read(root, "framework/platform/win32/imm32/imm32_abi.h") and
            "#define IME_PROP_NEED_ALTKEY 0x00000008" in
                read(root, "tools/tip-harness/tsf_probe.cpp") and
            "rpimm::kPropNeedAltKey" in
                read(root, "framework/platform/win32/imm32/imm_entry.cpp"))
    # 2026-12-14: FontLink is part of /fontinstall, not a README step. The
    # stock nightly ships DROID.TTF with no SystemLink chain, so the glyphs are
    # on disk while Tahoma renders boxes next to a clean /status -- the exact
    # 6084 state. Five properties, one per way this can regress silently.
    droid_body = function_body(code, r"int font_install_droid\([^)]*\)")
    c.check("F1: /fontinstall 装完字体必须接 FontLink（新装与已存在两条路都接）",
            droid_body is not None and
            droid_body.count("fontlink_apply()") == 2,
            "body missing" if droid_body is None else
            f"fontlink_apply x{droid_body.count('fontlink_apply()')}")
    link_body = function_body(code, r"int fontlink_apply\(\)")
    write_body = function_body(code, r"bool fontlink_write_family\(.*?\)")
    c.check("F2: FontLink 只追加自己那一行，绝不清空宿主已有链",
            link_body is not None and
            "lines.emplace_back(font::kDroidFontLinkLine)" in link_body and
            "RegDeleteValueW" not in link_body and
            write_body is not None and "REG_MULTI_SZ" in write_body,
            "apply body missing or not additive")
    uninstall_body = function_body(code, r"int uninstall\(\)")
    c.check("F3: /u 先摘 FontLink 再删字体，且只摘自己那一行",
            uninstall_body is not None and
            "fontlink_remove();" in uninstall_body and
            "DeleteFileW(font)" in uninstall_body and
            uninstall_body.index("fontlink_remove();") <
                uninstall_body.index("DeleteFileW(font)") and
            "std::wstring(font::kDroidFontLinkLine)" in code,
            "uninstall body missing or order/scope wrong")
    c.check("F4: /status 单列 droid fontlink（字体在≠链在）",
            "droid fontlink: " in code, "status line missing")
    # 2026-12-14 second half: /u deletes the Fonts value but GDI keeps the file
    # mapped, so the "already present" path runs with a live file and no value.
    # Both entry paths must register; otherwise the reinstall looks fine and the
    # next reboot still shows boxes.
    c.check("F6: 两条 /fontinstall 路径都补写 Fonts 值",
            droid_body is not None and
            droid_body.count("droid_register_font_file()") == 2 and
            function_body(code, r"int droid_register_font_file\(\)") is not None,
            "one path skips registration")
    c.check("F7: /u 删不掉的字体排队到重启，不静默留下冒充系统字体",
            uninstall_body is not None and
            "MOVEFILE_DELAY_UNTIL_REBOOT" in uninstall_body and
            "will disappear after a reboot" in uninstall_body,
            "silent leftover path still reachable")
    droid_hdr = read(root, "tools/install-rospinyin/droid_font.hpp")
    c.check("F5: FontLink 家族表覆盖 ReactOS 与 LiberNT 的两套外壳字体",
            "kFontLinkKey" in droid_hdr and "Tahoma" in droid_hdr and
            "Segoe UI" in droid_hdr and
            "DROID.TTF,Droid Sans Fallback" in droid_hdr,
            "family table drifted")
    # A missing font must be visible, not silent: the caption gains a marker
    # while window_title() itself keeps the pinned "Rose软键盘-<page>" format.
    c.check("M6 字体缺失降级提示：标题追加标记且原格式不变",
            "bool RoseSymbolFontAvailable()" in read(root,
                "framework/platform/win32/ui/ui_window.h") and
            "RoseSymbolFontAvailable()" in ui_window_src and
            "effective_window_title" in soft_key_win32 and
            "符号字体缺失" in soft_key_win32 and
            "std::wstring window_title(SoftKeyPage page)" in soft_key_win32 and
            "L\"Rose软键盘-\"" in soft_key_win32)
    # R19 (2026-12-02): the R18 client-area SetCapture/SetWindowPos loop was
    # replaced by the OS caption drag. Pin that the system owns the move (no
    # manual SetWindowPos in the mouse path) while a short press still clicks.
    c.check("R18/R19: 工具条整条 OS 原生拖拽（跟手/不闪烁/短按不误触）",
            "virtual bool draggable_by_client()" in ui_window_hdr and
            "bool draggable_by_client() const override { return true; }"
                in toolbar_window_hdr and
            "SendMessageW(hwnd, WM_NCLBUTTONDOWN," in ui_window_src and
            "static_cast<WPARAM>(HTCAPTION)" in ui_window_src and
            "GetCursorPos(&down)" in ui_window_src and
            "GetCursorPos(&up)" in ui_window_src and
            "kClickSlop = 4" in ui_window_src and
            "case WM_MOUSEMOVE:" not in ui_window_src and
            "SetCapture(hwnd_)" not in ui_window_src and
            "on_hit_test" not in toolbar_window_win32)

    # R19 (2026-12-02): the page-name/sample line between tabs and keys is
    # gone, and '; ' , . / are as wide as a letter key (row-3 Shift absorbs
    # their widening; every row still spans 30 half-units).
    c.check("R19: 软键盘去页名行 + 标点键与字母同宽",
            "kTabStripHeight = kTabTop + kTabRows * kTabHeight"
                in soft_key_win32 and
            "soft_key_page_sample(page_)" not in soft_key_win32 and
            "{3,18,2},{3,20,2},{3,22,2},{3,24,6}" in soft_key_data and
            "punctuation key is as wide as a letter key" in soft_key_data_test)

    # FR-3/FR-4: the runtime glyph probe is gone. Both halves must hold -- the
    # Host interface no longer offers per-codepoint probing, and the Win32 UI
    # no longer contains the GDI implementation. Keeping only one would leave a
    # dead declaration or an unreachable singleton.
    host_header = read(root, "framework/include/imfw/host.hpp")
    c.check("字形分级: Host exposes mode read/write, not can_render",
            "show_all_glyphs()" in host_header and
            "toggle_glyph_mode()" in host_header and
            "can_render" not in host_header)
    c.check("字形分级: no GDI glyph probe remains in the UI layer",
            not any(token in ime_ui_win32 for token in
                    ("GlyphProbe", "UiCanRender", "GetGlyphIndicesW")),
            "GlyphProbe / UiCanRender / GetGlyphIndicesW must all be removed")
    # And the other half of the model: nothing may switch the layout. The
    # shell's red 中 follows the layout, so any ActivateKeyboardLayout on the
    # Shift path would move the tray indicator the user explicitly wants left
    # alone. ImmInstallIMEW is fine -- that is the installer registering the
    # layout once, not a runtime switch.
    layout_switches = [
        str(p.relative_to(root))
        for d in ("framework", "pinyin", "ime")
        for p in sorted((root / d).rglob("*"))
        if p.is_file() and p.suffix in SOURCE_SUFFIXES
        for word in ("ActivateKeyboardLayout", "LoadKeyboardLayout")
        if word in strip_cpp_comments(p.read_text(encoding="utf-8", errors="ignore"))
    ]
    c.check("Shift never switches the keyboard layout (tray 中 must stay put)",
            not layout_switches, ", ".join(layout_switches))

    # X2-w3: the Input branch re-feeds the pager on every letter, but that is
    # a *replacement*, not a new session. Match the two calls: replace() must
    # exist on the typing path, while commit / Backspace / Escape must still
    # reset() to page 1 (three sites). Changing either one silently changes
    # what the user sees after a page turn.
    host_key_code = strip_cpp_comments(read(root, "framework/src/host_key.cpp"))
    c.check("X2-w3: typing keeps the page, boundary events still reset it",
            "pager.replace(" in host_key_code and
            host_key_code.count("pager.reset(") >= 3,
            "replace() belongs to Input; reset() still owns commit, "
            "Backspace and Escape")

    # X2-f: reuse tools/seams.py instead of restating the call-site patterns
    # here. A second copy of the seam list is exactly the drift this check is
    # meant to catch.
    seams_spec = importlib.util.spec_from_file_location(
        "rospinyin_seams", Path(__file__).with_name("seams.py"))
    seams_mod = importlib.util.module_from_spec(seams_spec)
    seams_spec.loader.exec_module(seams_mod)
    seam_over = seams_mod.over_cap(root)
    c.check("X2-f: front-end seam call sites stay at or below their caps",
            not seam_over,
            ", ".join(f"{name}={value}>{cap}"
                      for name, (value, cap) in sorted(seam_over.items())))

    # X2-a: the key policy must stay portable. The entire point of moving it out
    # of imm_entry.cpp is that tests/host_key_test.cpp links it on the build
    # host; one <windows.h> in this layer and that test stops being possible --
    # which is exactly how the policy ended up with zero coverage before.
    c.check("X2-a: the key policy and its state stay Windows-free",
            (root / "framework/src/host_key.cpp").is_file() and
            (root / "framework/include/imfw/host.hpp").is_file() and
            (root / "framework/include/imfw/session_state.hpp").is_file() and
            "#include <windows.h>" not in policy and
            "#include <windows.h>" not in read(root, "framework/include/imfw/host.hpp") and
            "#include <windows.h>" not in read(root, "framework/include/imfw/session_state.hpp") and
            "src/host_key.cpp" in read(root, "framework/CMakeLists.txt"))
    # X2-c: "what does this key mean" has exactly one owner. Pinned in opposite
    # directions on purpose -- the file that must answer (key_route.cpp) and the
    # file that must no longer answer (handle_key). Checking only the first
    # would stay green with both copies present, and two copies of a routing
    # decision drift the moment one of them is edited: the same false-green
    # shape as the two X2-a0 rewrites.
    intent_hpp = read(root, "framework/include/imfw/intent.hpp")
    handle_body = function_body(policy, r"KeyResult handle_key\([^)]*\)")
    # M3: the signature gained a `bool composing` value parameter (punctuation
    # vs paging on ',' / '.'). It is still a pure function of its inputs -- no
    # session, engine or host -- so the X2-c contract stands; only the exact
    # signature string below changes with the deliberate M3 extension.
    c.check("X2-c: key routing is a pure function of (scheme, key)",
            "Intent route_key(const Scheme& scheme, const KeyEvent& event, "
            "bool composing)" in route_cpp and
            "src/key_route.cpp" in read(root, "framework/CMakeLists.txt") and
            "add_test(NAME key-route" in read(root, "tests/CMakeLists.txt") and
            "#include <windows.h>" not in route_cpp and
            "#include <windows.h>" not in intent_hpp)
    # The forbidden half is spelled as "no policy call at all", not as
    # "no `scheme.`": the first version of this check tested for the literal
    # `scheme.`, and a re-added `scheme_instance().page_key(...)` stayed green
    # because the underscore sits between the two -- the same false-green shape
    # as the X2-a0 ones, this time caught by mutation rather than by review.
    # One scheme_instance() is allowed here: the argument to route_key().
    c.check("X2-c: handle_key dispatches on Intent and asks the scheme nothing",
            handle_body is not None and "route_key(" in handle_body and
            handle_body.count("scheme_instance()") == 1 and
            "page_key(" not in handle_body and
            "is_selection_key(" not in handle_body and
            "input_char(" not in handle_body,
            "handle_key not found" if handle_body is None else "")
    # Every kind needs a branch: a missing one is a key that silently does
    # nothing, and a switch over an enum only warns (no -Werror here).
    kinds_block = re.search(r"enum class IntentKind[^{]*\{(.*?)\};",
                            intent_hpp, re.S)
    intent_kinds = (re.findall(r"(\w+)\s*(?:=[^,]*)?,", kinds_block.group(1))
                    if kinds_block else [])
    unhandled = [k for k in intent_kinds
                 if f"case IntentKind::{k}:" not in policy]
    c.check("X2-c: every Intent kind has a branch in handle_key",
            bool(intent_kinds) and not unhandled,
            ", ".join(unhandled) or "no IntentKind enum found")

    # The layout's language (which "keyboard" ImmInstallIMEW files it under)
    # comes solely from the first VarFileInfo\Translation entry, so it is a
    # build-time fact, not a runtime one. A Simplified Chinese IME must ship as
    # zh-CN (0804); 0409 exists only as an A/B control against the system's
    # built-in Japanese IME. Guard the default so a control build cannot ship.
    ime_cmake = read(root, "ime/CMakeLists.txt")
    res_rc = read(root, "ime/rospinyin_res.rc")
    c.check("ime version resource defaults to zh-CN, 0409 stays a control build",
            'set(ROSPINYIN_IME_LANGID "0804" CACHE STRING' in ime_cmake and
            "ROSPINYIN_IME_LANG_EN" in res_rc and
            "ROSPINYIN_TRANSLATION_LANGID 0x804" in res_rc)
    framework_pinyin_refs = []
    for rel in ["framework/src/code_table.cpp", IMM32 + "imm_entry.cpp",
                IMM32 + "key_translate.cpp", IMM32 + "win32_host.cpp",
                IMM32 + "trace_line.cpp",
                "framework/src/engine.cpp", IMM32 + "session_store.cpp"]:
        # The diagnostic channel is compiled in under ROSPINYIN_TRACE (the
        # product name, not the language); matching that against "pinyin"
        # would make this gate fire on the trace build alone, which is noise.
        # Strip the product token before looking for language knowledge.
        text = strip_cpp_comments(read(root, rel)).replace("ROSPINYIN", "")
        text = text.replace("rospinyin", "")
        if "pinyin" in text.lower():
            framework_pinyin_refs.append(rel)
    c.check("framework core contains no pinyin knowledge",
            not framework_pinyin_refs, ", ".join(framework_pinyin_refs))

    # 10. M2 invariants that cost a whole test round when they regress.
    #
    # P0-3: the composition window measured its own text and stored the new
    # width, but never handed it to Win32, so "zhongguo" stayed clipped to the
    # width of "zhong". Geometry (position AND size) must have exactly one
    # owner: ime_ui's place_windows(), which knows the caret anchor and the
    # screen edges.
    comp_cpp = strip_cpp_comments(read(root, "framework/platform/win32/ui/composition_window.cpp"))
    ime_ui_cpp = strip_cpp_comments(read(root, "framework/platform/win32/ui/ime_ui.cpp"))
    c.check("composition window geometry owned by place_windows (no SetWindowPos)",
            "SetWindowPos" not in comp_cpp and
            "apply_geometry" in ime_ui_cpp)
    # DEF-030, leg B: the popup anchor asks the focused window for the real
    # character cell (Firefox implements IMR_QUERYCHARPOSITION) before falling
    # back to GetCaretPos(). Both the query and the ordered fallback are pinned.
    c.check("DEF-030: 组合窗锚点先问 IMR_QUERYCHARPOSITION 再回退 GetCaretPos",
            "IMR_QUERYCHARPOSITION" in ime_ui_cpp and
            "WM_IME_REQUEST" in ime_ui_cpp and
            "sizeof(IMECHARPOSITION)" in ime_ui_cpp and
            "SendMessageTimeoutW(" in ime_ui_cpp and
            "icp.dwCharPos = 0" in ime_ui_cpp and
            "SMTO_ABORTIFHUNG" in ime_ui_cpp and
            "anchor_from_caret = 3" in ime_ui_cpp and
            ime_ui_cpp.find("IMR_QUERYCHARPOSITION") <
                ime_ui_cpp.find("GetCaretPos("))
    # ...and the per-keystroke repaint must be conditional, otherwise every
    # IMM32 re-entry (1-3 per key) flickers the window.
    c.check("composition repaint is conditional on content change",
            "content_changed" in comp_cpp)

    # P1-1: an .ime without its .dat shows an empty candidate window. The
    # installer must place both and remove both.
    installer_code = strip_cpp_comments(read(
        root, "tools/install-rospinyin/install.cpp"))
    c.check("installer ships and removes the data table too",
            installer_code.count("kDatFileName") >= 3 and
            "kDatFileName" in installer_code.split("int uninstall()")[1])
    # M4: the word list is a third mandatory payload. It must appear in the
    # step1 copy loop, in the SHA verification and in the uninstall loop —
    # a half-install (ime+dat, no lexicon) is the bug this round fixes.
    uninstall_body = installer_code.split("int uninstall()")[1]
    c.check("M4: installer ships, verifies and removes the word list",
            installer_code.count("kLexiconFileName") >= 4 and
            "kLexiconFileName" in uninstall_body and
            "file_sha256" in installer_code and
            "kPolicy.expected_sha256" in installer_code,
            "word list must be copied, hash-checked and cleaned up")
    # P1: the U-mode index is the fourth mandatory payload beside the word
    # list. It must appear in /step1 copy + pin check, /status, /u, /tsf and
    # /tsfu (>= 9 references), and /u must delete it.
    c.check("P1: installer ships, pin-verifies and removes the U-mode index",
            installer_code.count("kUmodeFileName") >= 9 and
            "kUmodeFileName" in uninstall_body and
            "kUmodeSha256" in installer_code and
            "kUmodeSize" in installer_code,
            "U-mode index must be copied, pinned and cleaned up in every chain")

    # P0-2 / M2 Shift toggle: `open` is now a state the IME owns. It is aligned
    # at every activation (AlignOpenStatus), toggled by VK_SHIFT via exactly one
    # helper (set_ime_open), and read through exactly one query (host.is_open()).
    # Before the toggle existed, gating on it was forbidden precisely because
    # nothing ever set the flag; that is no longer true, so the gate is back --
    # but only through the helpers, so no call site can invent its own meaning.
    # X2-a split the helpers across the boundary: set_ime_open() (policy) calls
    # Host::set_open(), and the one ImmSetOpenStatus lives in the adapter.
    gate = function_body(policy, r"bool wants_key\([^)]*\)")
    toggle = function_body(policy, r"void set_ime_open\([^)]*\)")
    # X2-d moved the adapter to win32_host.cpp; the assertion follows it and
    # also pins that the copy is gone from the entry file (a moved call that
    # left its old body behind is exactly the drift this check is for).
    open_writer = function_body(strip_cpp_comments(win32_host),
                                r"void Win32Host::set_open\(bool open\)[^{]*")
    c.check("open status is owned by the IME: aligned, toggled on lone Shift, "
            "read through one helper",
            "AlignOpenStatus(" in entry_code and
            "VK_SHIFT" in key_translate and
            toggle is not None and "host.set_open(" in toggle and
            open_writer is not None and "ImmSetOpenStatus(" in open_writer and
            gate is not None and "host.is_open()" in gate,
            "wants_key/set_ime_open/set_open not found"
            if gate is None or toggle is None or open_writer is None else "")

    # U1 (2026-11-18 真机): both entry points must activate, and since X2-d they
    # do it through one helper. The point of the helper is that the sequence
    # exists once: two copies in two orders is precisely what produced U1.
    active_body = function_body(entry_code,
                                r"BOOL WINAPI ImeSetActiveContext\([^)]*\)")
    c.check("open status aligned on both activation entry points "
            "(ImeSelect and ImeSetActiveContext)",
            select_body is not None and "activate_session(hIMC)" in select_body and
            active_body is not None and "activate_session(hIMC)" in active_body,
            "activate_session missing from one of the two entry points")

    # X2-d. Two claims, both pinned in the failing direction:
    #  * imm_entry.cpp is an entry-point file again -- the four things that made
    #    it 600 lines live in their own TUs now, and the guards below name the
    #    most characteristic symbol of each, so re-merging one fails here;
    #  * the activation sequence exists once. A copy left behind in either entry
    #    point is the U1 bug waiting to re-appear in a different order.
    entry_lines = len(entry.splitlines())
    c.check("X2-d: imm_entry.cpp holds entry points, not a god object",
            entry_lines <= 400 and
            "class Win32Host" not in entry and
            "class Win32Host" in read(root, IMM32 + "win32_host.h") and
            "trace::Line" not in entry and
            "framework_key_char" not in entry and
            "offsetof(" not in entry,
            f"{entry_lines} lines")
    c.check("X2-d: the activation sequence exists once (activate_session)",
            activate_body is not None and
            "AlignOpenStatus(" in activate_body and
            "on_select(true)" in activate_body and
            "UiToolbarShow(" in activate_body and
            select_body is not None and
            active_body is not None and
            "AlignOpenStatus(" not in select_body and
            "AlignOpenStatus(" not in active_body and
            "on_select(true)" not in select_body and
            "on_select(true)" not in active_body and
            "UiToolbarShow(" not in select_body and
            "UiToolbarShow(" not in active_body)
    # The trace channel had two hand-written divide-by-ten loops (pid, tid)
    # inside commit(); both now go through trace_stamp.h's put_uint().
    c.check("X2-d: one decimal formatter in the trace channel",
            "put_uint(" in trace_line and
            "% 10" not in trace_line and
            "unsigned put_uint(char* out, unsigned len, unsigned cap" in
            read(root, "framework/include/imfw/trace_stamp.hpp"))

    # U3 (2026-11-18 真机): dock to the work area, never to the raw screen.
    # SM_CYSCREEN puts the toolbar under the taskbar, and on ReactOS
    # HWND_TOPMOST does not win against it (the taskbar is topmost too and
    # keeps the higher z-order), so the label was clipped to a few pixels.
    toolbar_cpp = strip_cpp_comments(read(root, "framework/platform/win32/ui/toolbar.cpp"))
    c.check("toolbar docks to the work area, not the raw screen",
            "SPI_GETWORKAREA" in toolbar_cpp and
            "screen_h - kToolbarHeight" not in toolbar_cpp)

    # Guest-side hashing (2026-11-19). ReactOS ships no sha256sum and no
    # certutil, while two of our rospinyin.ime builds are both 940,888 bytes
    # with different content -- so a byte count cannot verify a deployment.
    # rhash fills that gap; the constraints are the same as the installer's:
    # CryptoAPI is incomplete on ReactOS (own SHA-256 instead), and msvcrt
    # does not guarantee %llu (HANDOVER 11.4), hence plain %lu sizes.
    rhash_src = strip_cpp_comments(read(root, "tools/rhash/rhash.c"))
    c.check("rhash: own SHA-256, no CryptoAPI, no %llu",
            "0x6a09e667u" in rhash_src and
            "Crypt" not in rhash_src and
            "%llu" not in rhash_src and
            "FILE_SHARE_DELETE" in rhash_src)

    # X2-e1 (audit A-P1-4): the Windows half became two libraries. The failure
    # this has to catch is not "a file moved" but "a file is in both lists":
    # a TU compiled into two libraries means duplicate symbols, and for the
    # stateful ones (the host's session map, the UI's per-HIMC windows) it
    # means two copies of the same cache inside one module -- which links
    # cleanly and misbehaves at runtime. Hence ownership is checked in both
    # directions, and comments are stripped first (they name the paths too).
    plat_cmake = strip_cmake_comments(
        read(root, "framework/platform/win32/CMakeLists.txt"))
    host_block, _, ui_block = plat_cmake.partition("add_library(imfw-win32-ui")
    host_tus = ["imm32/dllmain.cpp", "imm32/imm_entry.cpp",
                "imm32/key_translate.cpp", "imm32/result_string.cpp",
                "imm32/trace_line.cpp",
                "imm32/win32_host.cpp", "imm32/ui_server.cpp",
                "imm32/session_store.cpp"]
    ui_tus = ["ui/ime_ui.cpp", "ui/ui_window.cpp", "ui/composition_window.cpp",
              "ui/candidate_window.cpp", "ui/toolbar.cpp"]
    misplaced = ([t for t in host_tus if t not in host_block or t in ui_block] +
                 [t for t in ui_tus if t not in ui_block or t in host_block])
    c.check("X2-e1: every platform TU belongs to exactly one library",
            bool(ui_block) and not misplaced, ", ".join(misplaced))

    # ...and the assembling .ime compiles none of them. The `/../` form is the
    # one this file used before the split; matching the bare path would also
    # hit the comment that points at the new CMakeLists.
    c.check("X2-e1: ime/ assembles the platform layer instead of compiling it",
            not re.search(r"\.\./framework/platform/win32/", ime_cmake) and
            "imfw-win32-imm32" in ime_cmake and
            "imfw-win32-ui" in ime_cmake,
            "ime/CMakeLists.txt still names platform sources")

    # GNU ld pulls an archive member only for an *undefined reference*, and the
    # 16 names in rospinyin.def are export entries, not references. Without
    # whole-archive on the host library the link dies with "cannot export
    # ImeProcessKey: symbol not defined" -- measured, not guessed (X2-e1).
    c.check("X2-e1: .def exports force the host archive members in",
            re.search(r"--whole-archive\"?\s+imfw-win32-imm32", ime_cmake) and
            "--no-whole-archive" in ime_cmake,
            "whole-archive missing: ld resolves exports against linked objects only")

    # The trace macro is read by the platform libraries, which are configured
    # before ime/. Declared in ime/ it would leave the libraries untraced and
    # the flag would look like it worked.
    c.check("X2-e1: ROSPINYIN_TRACE is declared before the libraries that read it",
            "option(ROSPINYIN_TRACE" in read(root, "CMakeLists.txt") and
            "option(ROSPINYIN_TRACE" not in ime_cmake,
            "option lives in ime/CMakeLists.txt, i.e. after framework/platform/win32")

    # ld's default PE timestamp makes two builds of identical sources differ in
    # a handful of bytes, so "same sha256" stops being an answer to "is this the
    # build I shipped". The whole deployment story (artifact_hashes.py, the
    # guest-side rhash.exe) depends on that answer, hence the flag is pinned.
    #
    # Since X2-e3 the flag lives in cmake/StaticRuntime.cmake and every shipped
    # PE gets it; here the assertion only has to prove this target *asks for it*
    # (a call, not the literal flag -- the literal moved out on purpose).
    static_rt = read(root, "cmake/StaticRuntime.cmake")
    c.check("X2-e1: the .ime links reproducibly (no PE timestamp)",
            "-Wl,--no-insert-timestamp" in static_rt and
            re.search(r"rospinyin_reproducible_pe\(\s*rospinyin-ime\s+CXX\s*\)",
                      ime_cmake) is not None and
            "--no-insert-timestamp" not in ime_cmake,
            "ld stamps link time into the header; hashes stop identifying a build")

    # X2-e2 (audit A-P1-5): the plug-in owns its data end to end, so the Win32
    # half of the .dat read belongs to rospinyin-engine and not to the assembly.
    # The failure this has to catch is the one measured before the move: with
    # the file dropped from the source list, ld resolved load_system_table() to
    # the always-present weak stub and produced a 942,989 B .ime that silently
    # ran on the built-in table (the real one is 948,481 B, and nothing said so).
    #
    # Matched as a *call* (`target_sources(rospinyin-engine PRIVATE ...)`), not
    # as a path: the comment above the block names the same file, and an
    # assertion that matches words has already gone green on a mutant three
    # times in this project.
    pinyin_cmake = strip_cmake_comments(read(root, "pinyin/CMakeLists.txt"))
    c.check("X2-e2: the pinyin data source is a rospinyin-engine source",
            re.search(r"target_sources\(\s*rospinyin-engine\s+PRIVATE\s+"
                      r"host/dat_source_win\.cpp\s*\)", pinyin_cmake) is not None and
            "dat_source_win" not in strip_cmake_comments(ime_cmake),
            "dat_source_win.cpp must be added by pinyin/CMakeLists.txt and not "
            "re-listed by ime/CMakeLists.txt")

    # ...and the Windows build must be unable to do without it. The macro is
    # what removes the stub; without it the stub is present everywhere and the
    # link above succeeds again.
    c.check("X2-e2: Windows builds require a real load_system_table()",
            re.search(r"target_compile_definitions\(\s*rospinyin-engine\s+PRIVATE\s+"
                      r"ROSPINYIN_REQUIRE_SYSTEM_TABLE\s*\)",
                      pinyin_cmake, re.S) is not None,
            "without ROSPINYIN_REQUIRE_SYSTEM_TABLE a missing data source links "
            "cleanly and ships the built-in table")

    # The guard has to cover the stub and nothing else: load_pinyin_table is the
    # Linux/host-test path and must survive.
    src_dat = read(root, "pinyin/src/dat_source.cpp")
    stub_guard = re.search(
        r"#if\s+!defined\(ROSPINYIN_REQUIRE_SYSTEM_TABLE\)(.*?)#endif",
        src_dat, re.S)
    c.check("X2-e2: the guard removes the weak stub only",
            stub_guard is not None and
            "load_system_table" in stub_guard.group(1) and
            "load_pinyin_table" not in stub_guard.group(1))

    # M4: the word list is mandatory in the Windows/release build. The guard
    # owns the pinned size/hash exactly once; the loader must reject every
    # non-Ok state; and the REQUIRE_SYSTEM_TABLE branch must NOT fall back to
    # the built-in table (that would silently recreate single-char input).
    guard_hdr = read(root, "pinyin/include/rospinyin/lexicon_guard.hpp")
    c.check("M4: lexicon_guard pins the word-list size and SHA-256 once",
            "6530601u" in guard_hdr and
            "a89ec5e500c47c121687e9789fade9b8187c1ec2b69d25d5e82f1a680cfc1c6a"
            in guard_hdr and
            "enum class LexiconStatus" in guard_hdr and
            "classify(" in guard_hdr,
            "the runtime guard and the installer must share one pinned value")
    win_src = strip_cpp_comments(read(root, "pinyin/host/dat_source_win.cpp"))
    c.check("M4: the Windows loader rejects a bad word list",
            "lexicon::classify" in win_src and
            "LexiconStatus::Ok" in win_src and
            "return nullptr" in win_src,
            "any non-Ok word-list state must make load_system_table fail")
    fallback = re.search(
        r"#if\s+defined\(ROSPINYIN_REQUIRE_SYSTEM_TABLE\)(.*?)#else",
        src_dat, re.S)
    c.check("M4: release build never falls back to the built-in table",
            fallback is not None and
            "load_builtin_table" not in fallback.group(1) and
            "make_shared<imfw::CodeTable>" in fallback.group(1),
            "an empty table is the no-crash rejection, not a built-in fallback")

    # Nothing compiled into the .ime reads the macro any more, so a define here
    # would be the kind of flag that looks applied and changes no byte. It is
    # declared by the two targets that do read it (platform host, pinyin data
    # source) -- see the ROSPINYIN_TRACE checks above.
    c.check("X2-e2: ROSPINYIN_TRACE is not re-declared on the assembly target",
            "ROSPINYIN_TRACE" not in strip_cmake_comments(ime_cmake),
            "ime/CMakeLists.txt defines a macro nothing in it reads")

    # X2-e6: the trace formatter is an imfw public service, not a host private
    # header. The data source used to name a file inside platform/win32/imm32,
    # which forced rospinyin-engine to carry a path into the host layer. The
    # formatter now lives under framework/include and reaches both clients via
    # imfw-engine's PUBLIC include path -- no new implementation, no second copy.
    ds_code = strip_cpp_comments(read(root, "pinyin/host/dat_source_win.cpp"))
    c.check("X2-e6: pinyin data source uses the public trace header",
            "#include <imfw/trace_stamp.hpp>" in ds_code and
            "#include \"trace_stamp.h\"" not in ds_code,
            "a plugin must not name a file in the host's platform directory")

    c.check("X2-e6: rospinyin-engine has no platform include path",
            "framework/platform/win32/imm32" not in pinyin_cmake,
            "the engine reaches the formatter through imfw-engine, not by "
            "reaching into the host layer")

    dllmain_code = strip_cpp_comments(read(root, IMM32 + "dllmain.cpp"))
    trace_line_code = strip_cpp_comments(trace_line)
    c.check("X2-e6: host callers still share the public formatter",
            "#include <imfw/trace_stamp.hpp>" in dllmain_code and
            "#include <imfw/trace_stamp.hpp>" in trace_line_code,
            "moving the header must not remove it from its original callers")

    trace_pub = read(root, "framework/include/imfw/trace_stamp.hpp")
    c.check("X2-e6: one formatter remains, no private header is resurrected",
            not (root / (IMM32 + "trace_stamp.h")).exists() and
            "kTracePath[]" in trace_pub and
            "unsigned put_uint(char* out, unsigned len, unsigned cap" in trace_pub,
            "a leftover private copy would split the one-decimal-formatter "
            "contract that X2-d established")

    # ------------------------------------------------------------------
    # X2-e3 (audit A-P1-6): the build configuration itself, not one file in it.
    #
    # Everything below is about *where a fact is stated*. The failures they have
    # to catch are the two that already happened in this repository:
    #   * a guard (EXISTS) that turned "this directory is missing" into a
    #     configure that succeeds and ships less -- X2-e2 found the same shape
    #     one layer down, where a missing data source linked cleanly against a
    #     weak stub and produced a 942,989 B .ime instead of 948,481 B;
    #   * the same flag set restated per consumer, which is how tools/httpdl
    #     ended up with -static but no reproducible header while the .ime had
    #     both.
    # ------------------------------------------------------------------
    root_cmake = strip_cmake_comments(read(root, "CMakeLists.txt"))
    c.check("X2-e3: no EXISTS guard can hide a missing subdirectory",
            "EXISTS" not in root_cmake,
            "an EXISTS guard makes a missing directory a silent no-op; "
            "add_subdirectory fails loudly, which is the point")

    c.check("X2-e3: the C language level is stated, not inherited",
            "set(CMAKE_C_STANDARD 11)" in root_cmake and
            "set(CMAKE_C_STANDARD_REQUIRED ON)" in root_cmake and
            "set(CMAKE_C_EXTENSIONS OFF)" in root_cmake,
            "C targets (httpdl, rhash) would follow whatever the compiler "
            "defaults to, which changes across GCC versions")

    # One root variable. CMAKE_SOURCE_DIR and PROJECT_SOURCE_DIR are equal here
    # only because no subdirectory calls project(); the day one does, every
    # CMAKE_SOURCE_DIR silently starts pointing somewhere else.
    stray_source_dir = []
    for cmake_file in sorted(root.rglob("CMakeLists.txt")):
        if any(part in {"build", "build-standalone", "build-trace",
                        "build-intree", "build-toy", "build-cross",
                        "xingma", "vendor", ".git"}
               for part in cmake_file.relative_to(root).parts):
            continue
        if "${CMAKE_SOURCE_DIR}" in cmake_file.read_text(encoding="utf-8"):
            stray_source_dir.append(str(cmake_file.relative_to(root)))
    c.check("X2-e3: subdirectories use PROJECT_SOURCE_DIR, not CMAKE_SOURCE_DIR",
            not stray_source_dir, ", ".join(stray_source_dir))

    c.check("X2-e3: StaticRuntime.cmake defines the two shipped-PE policies",
            "function(rospinyin_static_runtime" in static_rt and
            "function(rospinyin_reproducible_pe" in static_rt and
            "include(\"${PROJECT_SOURCE_DIR}/cmake/StaticRuntime.cmake\")"
            in root_cmake,
            "the include is what makes the functions visible to every target")

    # Every PE that runs on ReactOS asks for both policies by *call*, and none
    # of them restates the flags. A literal -static-libstdc++ in one of these
    # files is the drift itself, not a style issue: the flag it lacks is the
    # one the other files forgot last time.
    shipped = [
        ("ime/CMakeLists.txt", "rospinyin-ime"),
        ("tools/install-rospinyin/CMakeLists.txt", "install-rospinyin"),
        ("tools/rhash/CMakeLists.txt", "rhash"),
        ("tools/httpdl/CMakeLists.txt", "ros-wget"),
        ("tools/httpdl/CMakeLists.txt", "ros-curl"),
    ]
    missing_calls, restated = [], []
    for rel, target in shipped:
        body = strip_cmake_comments(read(root, rel))
        if re.search(rf"rospinyin_static_runtime\(\s*{re.escape(target)}\b",
                     body) is None:
            missing_calls.append(f"{rel}: static runtime")
        if re.search(rf"rospinyin_reproducible_pe\(\s*{re.escape(target)}\b",
                     body) is None:
            missing_calls.append(f"{rel}: reproducible PE")
        for literal in ("-static-libstdc++", "-static-libgcc",
                        "--no-insert-timestamp"):
            if literal in body:
                restated.append(f"{rel}: {literal}")
    c.check("X2-e3: every shipped PE asks for both policies by call",
            not missing_calls, ", ".join(missing_calls))
    c.check("X2-e3: no build file restates the flags instead of calling",
            not restated, ", ".join(restated))

    # Presets are what CI and humans share. Without them the same five
    # configurations live in a workflow file and in someone's shell history,
    # and they diverge silently (measured before X2-e3: build-win had tests OFF
    # while build-win-trace-en had them ON).
    presets = json.loads(read(root, "CMakePresets.json"))
    preset_names = {p["name"] for p in presets["configurePresets"]}
    required = {"linux-ci", "win32-mingw", "win32-trace",
                "win64-mingw", "win64-cross"}
    ci_yml = read(root, ".github/workflows/ci.yml")
    c.check("X2-e3: presets exist and CI configures through them",
            required <= preset_names and
            "cmake --preset linux-ci" in ci_yml and
            "cmake --preset win32-mingw" in ci_yml and
            "cmake --preset win64-mingw" in ci_yml and
            "windows-x64-build" in ci_yml and
            required <= {p["name"] for p in presets.get("buildPresets", [])},
            f"missing presets: {sorted(required - preset_names)}")

    # A-P2-11: the Win32 UI files used to guess SDK constants in production.
    # The real <windows.h> always supplied them, so every #ifndef block was a
    # no-op in a shipped PE and only existed to make the host syntax stub happy.
    # That is the stub's job, not the product's: move the values there.
    ui_tus = [
        "framework/platform/win32/ui/ui_window.cpp",
        "framework/platform/win32/ui/ime_ui.cpp",
        "framework/platform/win32/ui/candidate_window.cpp",
        "framework/platform/win32/ui/composition_window.cpp",
        "framework/platform/win32/ui/toolbar.cpp",
    ]
    # Match the *shape* (a constant guarded by its own definition), not a word
    # like "SWP_", and cover both common spellings of the guard.
    sdk_patch = re.compile(
        r"#\s*ifndef\s+([A-Z][A-Z0-9_]*)\s*\n\s*#\s*define\s+\1\b"
        r"|#\s*if\s+!defined\s*\(\s*([A-Z][A-Z0-9_]*)\s*\)"
        r"\s*\n\s*#\s*define\s+\2\b")
    patched = [rel for rel in ui_tus
               if sdk_patch.search(strip_cpp_comments(read(root, rel)))]
    c.check("X2-e4: no UI production TU re-defines an SDK constant",
            not patched, ", ".join(patched))

    # The stub must supply every SDK identifier the UI code references. Types
    # are declared with using/struct, constants with #define; both are part of
    # the stub surface. Project-owned prefixes are exempt, and the exemptions
    # are explicit rather than "any uppercase word".
    stub_code = strip_cpp_comments(read(root, "tools/syntax_stub/windows.h"))
    # <imm.h> is a second host-only stub header in the same directory (DEF-030
    # added IMECHARPOSITION / IMR_QUERYCHARPOSITION there): include its surface
    # so SDK identifiers declared by the right header are not reported missing.
    stub_code += "\n" + strip_cpp_comments(
        read(root, "tools/syntax_stub/imm.h"))
    stub_surface = set(re.findall(r"^#\s*define\s+([A-Z][A-Z0-9_]*)",
                                  stub_code, re.M))
    stub_surface |= set(re.findall(
        r"^(?:using|struct|class|enum)\s+([A-Z][A-Z0-9_]*)", stub_code, re.M))
    used_ids = set()
    for rel in ui_tus:
        used_ids |= set(re.findall(
            r"\b([A-Z][A-Z0-9_]{2,})\b",
            strip_cpp_comments(read(root, rel))))
    exempt_prefixes = ("ROSPINYIN_", "IMFW_", "SPDX_")
    missing_ids = {name for name in used_ids - stub_surface
                   if not name.startswith(exempt_prefixes)}
    c.check("X2-e4: syntax_stub declares every SDK identifier the UI uses",
            not missing_ids, ", ".join(sorted(missing_ids)))

    # Text assertions alone cannot prove the stub is actually used; the CI
    # syntax step is the compiler-backed half of this contract.
    c.check("X2-e4: CI syntax-checks every UI TU against the stub",
            "-Itools/syntax_stub" in ci_yml and
            all(rel in ci_yml for rel in ui_tus),
            "the stub is only honest if the compiler checks it against the UI TUs")

    # A-P1-7 (version part): PROJECT_VERSION used to be 0.0.1 while the .ime
    # resource said 0,0,2. Nothing consumed the CMake value, so the drift was
    # invisible until a tag was cut. There is one owner now, and three ways to
    # notice if anything tries to become a second one.
    version_h = read(root, "ime/version.h")
    nums = {}
    for part in ("MAJOR", "MINOR", "PATCH"):
        m = re.search(r"#\s*define\s+ROSPINYIN_VERSION_" + part + r"\s+(\d+)",
                      version_h)
        nums[part] = m.group(1) if m else None
    string_m = re.search(
        r'#\s*define\s+ROSPINYIN_VERSION_STRING\s+"([^"]+)"', version_h)
    version_string = string_m.group(1) if string_m else ""
    # This check reads the raw file on purpose: strip_cmake_comments() treats
    # the '#' inside our regex strings as a comment and would erase the very
    # evidence we are looking for. The project-literal pattern is specific
    # enough that an explanatory comment cannot satisfy it.
    root_cmake_raw = read(root, "CMakeLists.txt")
    derived_ok = (
        "file(READ" in root_cmake_raw and
        "ime/version.h" in root_cmake_raw and
        "ROSPINYIN_VERSION_${_rpy_part}" in root_cmake_raw and
        "foreach(_rpy_part MAJOR MINOR PATCH)" in root_cmake_raw and
        "VERSION ${ROSPINYIN_PROJECT_VERSION}" in root_cmake_raw and
        re.search(r"\bproject\s*\([^)]*\bVERSION\s+[0-9]", root_cmake_raw) is None and
        all(v is not None for v in nums.values()) and
        re.fullmatch(r"pipa-(?:alpha|beta|v)" + ".".join(re.escape(nums[p] or "")
                                                        for p in ("MAJOR", "MINOR", "PATCH")),
                     version_string) is not None
    )
    c.check("X2-e5: CMake version is derived from ime/version.h",
            derived_ok,
            "a literal project(VERSION) quietly names artifacts after a "
            "version the binary does not carry")

    # Only prose/history and the two release gates may quote a release tag.
    # Match the two harmful shapes: a tag literal and a bare FILEVERSION tuple.
    release_literal = re.compile(
        r"\b(?:alpha|beta)\d+\.\d+\.\d+\b|"
        r"\b(?:pipa|rubus)-(?:alpha|beta|v)\d+\.\d+\.\d+\b")
    comma4 = re.compile(r"(?<![\d.])\d,\d,\d,\d(?![\d.])")
    version_exempt = {
        "ime/version.h", "tools/check_release_version.py",
        "tools/make_release.py",
    }
    code_suffixes = {".c", ".cpp", ".h", ".hpp", ".rc", ".def", ".cmake",
                     ".py", ".yml", ".yaml", ".json", ".txt"}
    # .devloop holds the dev-loop working data (JSON reports, confirmations,
    # board HTML). It is neither code nor a build file -- the only reason it
    # matched here is that stage reports quote version literals verbatim.
    skip_dirs = {".git", "vendor", "xingma", "docs", ".devloop"}
    version_hits = []
    for path in sorted(root.rglob("*")):
        rel = path.relative_to(root).as_posix()
        if not path.is_file() or rel in version_exempt:
            continue
        if any(part in skip_dirs or part.startswith("build")
               for part in path.relative_to(root).parts):
            continue
        if path.suffix not in code_suffixes and path.name != "CMakeLists.txt":
            continue
        body = path.read_text(encoding="utf-8")
        body = re.sub(r"/\*.*?\*/", "", body, flags=re.S)
        body = re.sub(r"(?<![:\w])//[^\n]*", "", body)
        body = re.sub(r"#[^\n]*", "", body)
        for lineno, line in enumerate(body.splitlines(), 1):
            if release_literal.search(line) or comma4.search(line):
                version_hits.append(f"{rel}:{lineno}")
    c.check("X2-e5: no second release-version literal in code or build files",
            not version_hits, ", ".join(version_hits[:8]))

    rc_text = read(root, "ime/rospinyin_res.rc")
    c.check("X2-e5: version resource expands macros, not literals",
            "#include \"version.h\"" in rc_text and
            re.search(r"FILEVERSION\s+ROSPINYIN_VERSION_COMMA", rc_text) and
            re.search(r"FILEVERSION\s+\d", rc_text) is None,
            "the .ime must carry the same version.h truth, not a copy")

    # ---- 2026-12-06 S0 decisions: shared UI must not carry a product name --
    scheme_core = strip_cpp_comments(read(root, "framework/include/imfw/scheme.hpp"))
    ui_bridge = strip_cpp_comments(read(root,
        "framework/platform/win32/ui/ime_ui.cpp"))
    dlg = strip_cpp_comments(read(root,
        "framework/platform/win32/ui/settings_dialog.cpp"))
    dlg_bridge = strip_cpp_comments(read(root,
        "framework/platform/win32/ui/settings_dialog_win.cpp"))
    toolbar_state = strip_cpp_comments(read(root,
        "framework/platform/win32/ui/toolbar_state.hpp"))
    shape_scheme = strip_cpp_comments(read(root, "xingma/src/shape_scheme.cpp"))
    shape_cmake = strip_cmake_comments(read(root, "xingma/CMakeLists.txt"))
    settings_core = strip_cpp_comments(read(root,
        "framework/include/imfw/settings_store.hpp"))
    for method in ("soft_keyboard_class", "settings_dialog_class"):
        c.check("S0-A: core Scheme has no mandatory " + method,
                re.search(r"virtual\s+const\s+wchar_t\*\s+" + method +
                          r"\s*\(\)\s*const\s*\{\s*return\s+nullptr;\s*\}",
                          scheme_core) is not None,
                "a second frontend has no such window; default must be nullptr")
    c.check("S0-B: Win32 UI takes soft-key class from the Scheme",
            "soft_key_class()" in ui_bridge and
            "L\"RosPinyinSoftKey\"" not in ui_bridge and
            "scheme.settings_dialog_class()" in dlg_bridge and
            "L\"RosPinyinSettingsDlg\"" not in dlg and
            "L\"RosPinyin 设置\"" not in dlg,
            "no product window class or caption may be compiled into the UI")
    c.check("S0-C: shape product owns its UI identity and capabilities",
            "RosXingMaSoftKey" in shape_scheme and
            "RosXingMaSettingsDlg" in shape_scheme and
            "RosXingMa 设置" in shape_scheme and
            "return {false, true}" in shape_scheme and
            "sentence_available" in toolbar_state,
            "S0 decisions (hidden Sentence, per-product classes) must hold")
    c.check("S0-D: rubus assembles the full shared UI and settings policy",
            all(name in shape_cmake for name in (
                "settings.cpp", "settings_store.cpp", "settings_ui.cpp",
                "port_win32.cpp", "toolbar_window.cpp", "soft_keyboard.cpp",
                "settings_dialog.cpp", "settings_dialog_win.cpp",
                "IMFW_HAS_WIN32_UI")),
            "missing TU means a link failure or a silently smaller .ime")
    c.check("S0-E: one framework SettingsStore, two product backends",
            "class SettingsStore" in settings_core and
            "imfw::load_settings(store())" in read(root,
                "pinyin/src/settings_store.cpp") and
            "imfw::load_settings(store())" in read(root,
                "xingma/src/settings_store.cpp"),
            "settings policy must not be duplicated per product")

    # ---- 2026-12-09 LiberNT T0 repair: COM/HKCU registration contract ----
    tip_register = strip_cpp_comments(read(root, "tip/tsf_register.cpp"))
    tip_server = strip_cpp_comments(read(root, "tip/tsf_server.cpp"))
    tip_internal = strip_cpp_comments(read(root, "tip/tip_internal.hpp"))
    c.check("T0-R1: TIP registers COM InprocServer32 with its own DLL path",
            "HKEY_CLASSES_ROOT" in tip_register and
            "InprocServer32" in tip_register and
            "ThreadingModel" in tip_register and
            "GetModuleFileNameW(g_dll_module" in tip_register and
            "g_dll_module" in tip_internal and
            "DLL_PROCESS_ATTACH" in tip_server,
            "regsvr32 must write a COM server entry pointing at rospinyin-tip.dll")
    c.check("T0-R2: TIP writes and removes the user-side Enable bit",
            "HKEY_CURRENT_USER" in tip_register and
            "L\"Enable\"" in tip_register and
            "REG_DWORD" in tip_register and
            "RegDeleteValueW" in tip_register,
            "HKLM alone is not the user-side TSF enable state")
    c.check("T0-R3: missing InstallLayoutOrTip falls back to SortOrder only",
            "ERROR_PROC_NOT_FOUND" in tip_register and
            "SortOrder\\\\AssemblyItem" in tip_register and
            "L\"CLSID\"" in tip_register and
            "L\"Profile\"" in tip_register and
            "L\"KeyboardLayout\"" in tip_register and
            "Assemblies" not in tip_register,
            "fallback must be narrow: no default TIP, no swallowed generic errors")
    c.check("T0-R4: TIP unregistration removes COM and HKCU entries",
            "delete_key_tree(HKEY_CLASSES_ROOT" in tip_register and
            "unregister_user_enable" in tip_register and
            "RegDeleteKeyW" in tip_register,
            "unregister must be symmetric with register")

    # ---- 2026-12-10 IID_IClassFactory: the COM instantiation precondition ----
    # The system and cicCreateInprocInstance always ask for IID_IClassFactory
    # {00000001-0000-0000-C000-000000000046}. A one-byte typo in the pinned
    # constant makes DllGetClassObject return E_NOINTERFACE forever, so no
    # activation path can ever reach TextService::Activate. Pin it field by
    # field, and keep DllGetClassObject strict (T0-R7): the fix is the value,
    # never a relaxed factory that swallows the request.
    tip_guids = strip_cpp_comments(read(root, "tip/guids.hpp"))

    def _guid_fields(src: str, name: str):
        m = re.search(re.escape(name) + r"\s*=\s*\{(.*?)\};", src, re.S)
        if not m:
            return []
        return [int(x, 16) for x in re.findall(r"0x[0-9a-fA-F]+", m.group(1))]

    published_icf = [0x00000001, 0x0000, 0x0000,
                     0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46]
    c.check("T0-R5: IID_IClassFactory is the published COM value",
            _guid_fields(tip_guids, "kIidIClassFactory") == published_icf,
            "must be 00000001-0000-0000-C000-000000000046 (unknwn.h:316); a typo "
            "here makes DllGetClassObject return E_NOINTERFACE forever")
    c.check("T0-R5b: the pinned IID carries a compile-time guard",
            "static_assert(kIidIClassFactory.Data1 == 0x00000001" in tip_guids,
            "the build must fail if the value drifts back")
    # AC1 要求 tip/ 与 ime/ 都不留错值：IME 侧同源共用 guids.hpp 的发布值，
    # 只扫 tip/ 会漏掉「在 ime/ 里重新硬编码一份」这条回退路径。
    stale = [d + "/" + p.name for d in ("tip", "ime")
             for p in sorted(list((root / d).glob("*.hpp")) +
                             list((root / d).glob("*.cpp")) +
                             list((root / d).glob("*.h")))
             if "0x00000101" in strip_cpp_comments(
                 p.read_text(encoding="utf-8"))]
    c.check("T0-R6: no source keeps the wrong IClassFactory value",
            not stale,
            "0x00000101 must not survive under tip/ or ime/ (" +
            ", ".join(stale) + ")")
    c.check("T0-R7: class factory contract stays strict (never ignores riid)",
            "same_guid(riid, kIidIClassFactory)" in tip_server and
            "factory->QueryInterface(riid, ppv)" in tip_server and
            "(void)riid" not in tip_server,
            "the fix must be the constant, not a permissive DllGetClassObject")

    # ---- 2026-12-10 T0.4: unregister must leave no residue ----
    # Measured on 6084: unregister removed HKLM TIP and the HKCU profile but
    # left the empty HKCR CLSID key and the per-user SortOrder entry, because
    # (a) it deleted only InprocServer32, (b) the SortOrder scan always read
    # index 0 and could never advance past a non-matching sibling, and (c) the
    # fallback only ran for ERROR_PROC_NOT_FOUND while LiberNT answers
    # ACCESS_DENIED. All three are pinned here.
    c.check("T0-R8: unregister removes the whole CLSID key, not just InprocServer32",
            "kClsidRootPath" in tip_register and
            "delete_key_tree(HKEY_CLASSES_ROOT, kClsidRootPath)" in tip_register,
            "register creates the {A45DA680-...} parent implicitly; leaving it "
            "behind keeps T0.4 red forever")
    c.check("T0-R9: SortOrder cleanup advances safely and always runs",
            "const HRESULT sort_hr = uninstall_sort_order_fallback()" in tip_register and
            "if (FAILED(sort_hr)) return sort_hr" in tip_register and
            "++index" in tip_register and
            "RegEnumKeyExW(parent.get(), 0," not in tip_register,
            "the fallback must run unconditionally (the platform export can "
            "answer TRUE without cleaning up); a fixed index 0 loops forever "
            "on a non-matching sibling")

    # ---- 2026-12-10 commit 链：实测崩溃点与接口契约 ----
    # 探针 DLL 在 Win11 记事本里逐调用写日志：Activate / AdviseKeyEventSink /
    # OnKeyDown / DoEditSession / QI ITfInsertAtSelection 全部 S_OK，紧接着
    # InsertTextAtSelection 没有任何返回行，进程以 0xc0000005 终止、故障模块
    # textinputframework.dll（EventID 1000, pid 与日志一致）。原因是 T0 把
    # ITfRange::SetText 的标志 TF_IAF_APPEND(0x1) 当成 InsertTextAtSelection 的
    # dwFlags 传入，而在后者里 0x1 是 TF_IAS_NOQUERY「不要返回 range」，与
    # 非空 ppRange 组合违反文档契约。修复只认 TF_IAS_*，并把该错常量从源码里删掉。
    tip_edit_session = strip_cpp_comments(read(root, "tip/tsf_edit_session.cpp"))
    c.check("T0-R10: InsertTextAtSelection uses the TF_IAS_* flag space",
            "InsertTextAtSelection(ec, 0," in tip_edit_session and
            "TF_IAF_" not in tip_edit_session,
            "dwFlags of ITfInsertAtSelection is TF_IAS_*; TF_IAF_APPEND belongs "
            "to ITfRange::SetText and 0x1 means TF_IAS_NOQUERY here")
    stale_iaf = [d + "/" + p.name for d in ("tip", "ime")
                 for p in sorted(list((root / d).glob("*.hpp")) +
                                 list((root / d).glob("*.cpp")) +
                                 list((root / d).glob("*.h")))
                 if "TF_IAF_APPEND" in strip_cpp_comments(
                     p.read_text(encoding="utf-8")).replace(
                         "TF_IAF_APPEND (0x1)", "")]
    c.check("T0-R10b: no source keeps a TF_IAF_APPEND definition or use",
            not stale_iaf,
            "the wrong constant must not be re-introduced (" +
            ", ".join(stale_iaf) + ")")
    c.check("T0-R11: the edit session answers IID_ITfEditSession",
            "kIidITfEditSession" in tip_guids and
            "same_guid(riid, kIidITfEditSession)" in tip_edit_session and
            _guid_fields(tip_guids, "kIidITfEditSession") ==
            [0xAA80E803, 0x2021, 0x11D2,
             0x93, 0xE0, 0x00, 0x60, 0xB0, 0x67, 0xB8, 0x6E],
            "a host that QIs for ITfEditSession before DoEditSession got "
            "E_NOINTERFACE while T0 only answered IUnknown")

    # ---- 2026-12-11 T0 诊断宿主：K13 的可执行版本 ----
    # The owner's boundary for this round is "a real text box, real typing"
    # (K13). A comment promising that is worth nothing: a host that reports its
    # own fake ITextStoreACP, or that pushes WM_KEYDOWN with PostMessage, would
    # pass its own assertions while proving nothing about the input queue. These
    # checks make the promise executable.
    harness_files = ["tools/tip-harness/main.cpp",
                     "tools/tip-harness/harness_log.cpp",
                     "tools/tip-harness/imm32_watch.cpp",
                     "tools/tip-harness/tsf_probe.cpp"]
    harness_missing = [f for f in harness_files if not (root / f).is_file()]
    c.check("H1: the T0 harness sources are present",
            not harness_missing,
            "missing " + ", ".join(harness_missing))
    harness_src = {f: strip_cpp_comments(read(root, f))
                   for f in harness_files if (root / f).is_file()}
    all_harness = "\n".join(harness_src.values())

    # Typing must go through SendInput: it is the same path a keyboard takes.
    # PostMessage(WM_KEYDOWN) bypasses the input queue entirely, so a host using
    # it could "pass" with the input queue broken - exactly the wrong answer.
    post_msg = [f for f, s in harness_src.items()
                if re.search(r"\bPostMessage[AW]?\s*\(", s)]
    c.check("H2: keys are injected with SendInput only",
            "SendInput(" in harness_src.get("tools/tip-harness/main.cpp", "")
            and not post_msg,
            "SendInput missing from main.cpp or PostMessage used in " +
            (", ".join(post_msg) or "-"))

    # A self-implemented text store would let the harness talk to itself.
    stor = [f for f, s in harness_src.items() if "ITextStoreACP" in s]
    c.check("H3: no home-made ITextStoreACP anywhere in the harness",
            not stor,
            "K13 forbids a fake document; found in " + (", ".join(stor) or "-"))

    # The characters must land in a user32 EDIT control and be read back the
    # same way an application would read them.
    main_src = harness_src.get("tools/tip-harness/main.cpp", "")
    c.check("H4: characters land in a real EDIT control and are read back",
            'L"EDIT"' in main_src and "GetWindowTextW(" in main_src
            and "WS_CHILD" in main_src,
            "the host must create a user32 EDIT and assert on GetWindowTextW")

    # One log sink, one line format: a second writer would produce lines that
    # the JSON summary and verify_t0_iid.py cannot parse. Only harness_log.cpp
    # may name or open harness.log; the JSON summary is a different artifact and
    # stays with the code that owns the values.
    log_src = harness_src.get("tools/tip-harness/harness_log.cpp", "")
    extra_sink = [f for f, s in harness_src.items()
                  if f != "tools/tip-harness/harness_log.cpp"
                  and "harness.log" in s]
    c.check("H5: harness.log has a single writer",
            not extra_sink and 'L"harness.log"' in log_src,
            "harness.log referenced outside harness_log.cpp: " +
            (", ".join(extra_sink) or "none"))

    # Diagnostics must not mutate the guest: the harness is evidence collection,
    # and a tool that also edits the registry cannot be used to prove a config.
    writers = [f for f, s in harness_src.items()
               if re.search(r"\bReg(Set|Create|Delete)", s)]
    c.check("H6: the harness only reads the registry",
            not writers,
            "registry writes in " + (", ".join(writers) or "-"))

    # OFF by default, ON only for the two amd64 presets: a package build must
    # never grow a diagnostic exe by accident.
    root_cmake = strip_cmake_comments(read(root, "CMakeLists.txt"))
    c.check("H7: the harness switch defaults to OFF",
            re.search(r'option\(ROSPINYIN_BUILD_TIP_HARNESS[^\n]*OFF\)',
                      root_cmake) is not None
            and "add_subdirectory(tools/tip-harness)" in root_cmake,
            "declare the option OFF and add the subdirectory behind it")
    presets = json.loads(read(root, "CMakePresets.json"))
    on = [p["name"] for p in presets.get("configurePresets", [])
          if p.get("cacheVariables", {}).get("ROSPINYIN_BUILD_TIP_HARNESS")
          == "ON"]
    off = [p["name"] for p in presets.get("configurePresets", [])
           if p.get("cacheVariables", {}).get("ROSPINYIN_BUILD_TIP_HARNESS")
           == "OFF"]
    c.check("H8: only the win64 presets enable the harness",
            sorted(on) == ["win64-cross", "win64-mingw"] and not off,
            "ON=" + ",".join(sorted(on)) + " OFF=" + (",".join(off) or "-"))

    # H9-H13 pin the S6 fixes. They are shape checks on purpose: the behaviour
    # they protect (string bounds, truncation marker, struct size) only shows up
    # on a platform that can run the exe, and a test that cannot run is a test
    # that cannot fail. What can be checked here is that the fix is still where
    # it was put -- each of these went red on a deliberate mutation.
    comma_at = main_src.find('wcscat(g_keys, L",")')
    budget_at = main_src.find("need >= 512")
    c.check("H9: key-list capacity is checked before the comma is appended",
            0 <= budget_at < comma_at,
            "wcscat(g_keys, L\",\") must come after the 'need >= 512' test "
            "(budget=%d comma=%d)" % (budget_at, comma_at))

    wide_at = main_src.find("wide[0] = 0;")
    conv_at = main_src.find("MultiByteToWideChar", wide_at + 1)
    guard_at = main_src.find("wide_len <= 0")
    c.check("H10: a failed UTF-8 conversion is detected, not used",
            0 <= wide_at < conv_at < guard_at,
            "expect wide[0]=0 -> MultiByteToWideChar -> wide_len <= 0 branch "
            "(zero=%d conv=%d guard=%d)" % (wide_at, conv_at, guard_at))

    watch_src = harness_src.get("tools/tip-harness/imm32_watch.cpp", "")
    probe_pad = re.search(r"struct\s+ImeInfoExProbe\s*\{.*?\bBYTE\s+pad\s*\[", 
                          watch_src, re.S)
    probe_asserts = len(re.findall(
        r"static_assert\([^;]*?wsz_ime_file|static_assert\([^;]*?MAX_PATH",
        watch_src))
    c.check("H11: the IMEINFOEX probe is padded and size-checked",
            probe_pad is not None and probe_asserts >= 2,
            "ImmLoadLayout takes no length, so the probe needs trailing pad[] "
            "plus static_asserts on wsz_ime_file (pad=%s asserts=%d)"
            % ("yes" if probe_pad else "no", probe_asserts))

    # The marker must be reachable: loop and marker test cannot both require
    # "i + 1 < cap", or the marker is dead code (S5 P2-1).
    loop_two = "i + 2 < cap" in log_src
    marker = re.search(r"if\s*\(in\s*!=\s*nullptr\s*&&\s*\*in\s*!=\s*0\)\s*"
                       r"out\[i\+\+\]\s*=\s*'~'", log_src)
    c.check("H12: the truncation marker is reachable",
            loop_two and marker is not None,
            "sanitize() must keep two spare cells (i + 2 < cap) and then write "
            "'~' unconditionally when input remains (loop=%s marker=%s)"
            % ("ok" if loop_two else "i+1<cap", "yes" if marker else "dead"))

    open_fail = re.search(r"g_log\s*=\s*_wfopen\([^;]*?\);\s*"
                          r"if\s*\(g_log\s*==\s*nullptr\)\s*\{[^}]*?"
                          r"rp_h_fail\(\s*\"log_open\"", log_src, re.S)
    c.check("H13: a log that cannot be opened is recorded as a failure",
            open_fail is not None,
            "GUI subsystem has no stderr: a silent open failure ends with exit "
            "0 and a zero-byte log, so it must call rp_h_fail(\"log_open\")")

    # H14-H16 pin the three fixes S8 found by running the tool for real. The
    # harness had never been executed past --dump-env before, so each of these
    # was a step that only looked correct on paper.
    layout_parse = main_src.find('L"--layout"')
    layout_call = main_src.find("apply_layout();")
    watch_call = main_src.find("rp_h_watch_install(g_edit)")
    layout_log = main_src.find('"HKL", "LoadKeyboardLayout"')
    c.check("H14: the host switches the thread layout before ImmGetContext",
            -1 < layout_parse and -1 < layout_call < watch_call
            and -1 < layout_log,
            "the TIP registers under 0804 while the guest thread starts on 0409; "
            "LiberNT resolves the TIP from the thread layout, so --layout must be "
            "parsed and applied before rp_h_watch_install() (parse=%d call=%d "
            "watch=%d log=%d)" % (layout_parse, layout_call, watch_call, layout_log))

    deploy = read(root, "tools/tip-harness/run-on-guest.sh")
    # Comments explain *why* ftpput is gone; only executable lines count.
    deploy_cmd = "\n".join(line for line in deploy.splitlines()
                           if not line.lstrip().startswith("#"))
    injected = re.search(r'inject_type "([^"]*wget[^"]*)"', deploy_cmd)
    injected_text = injected.group(1) if injected else ""
    # Uppercase letters need Shift; QMP injection drops the Shift now and then,
    # and a single dropped Shift turned "RPTH.BAT" into "RPTH.BaT" -> 404.
    upper = sorted({ch for ch in injected_text if ch.isupper()})
    uses_dash_o = re.search(r"WGET\.EXE http://\S+ -O C:", deploy_cmd) is not None
    ftp_stdin = "ftp -n < C:" in deploy_cmd
    c.check("H15: the deploy script survives QMP typing and needs no ftpput",
            bool(injected_text) and not upper and uses_dash_o and ftp_stdin
            and "ftpput" not in deploy_cmd,
            "injected text must be lowercase only (found %s), wget needs -O "
            "(dash-O=%s), and the upload must go through `ftp -n < script` "
            "(stdin=%s, ftpput-free=%s)"
            % ("".join(upper) or "none", uses_dash_o, ftp_stdin,
               "ftpput" not in deploy_cmd))

    ftp_src = read(root, "m0/vm/ftp_receive.py")
    c.check("H16: the FTP receiver advertises the address the guest can dial",
            'masquerade_address = "10.0.2.2"' in ftp_src,
            "SLIRP hostfwd makes the control connection look local, so pyftpdlib "
            "would answer PASV with 127.0.0.1 and the guest dials itself")

    # P5 (X2 mechanism M3): interface status tags. The table in
    # docs/plan/INTERFACE-STATUS.md is the single source of truth - the headers
    # must agree with it, and a draft contract must never reach a .def export.
    # Table-first (not header-first) on purpose: deleting a row is the cheapest
    # way to make a tag-check vacuous, so the row count is asserted too.
    status_doc = read(root, "docs/plan/INTERFACE-STATUS.md")
    rows = re.findall(r"^\|\s*`([^`]+)`\s*\|\s*(freeze|candidate|draft)\s*\|",
                      status_doc, re.M)
    c.check("P5: the interface-status table covers the contracts",
            len(rows) >= 18,
            "found %d rows; fewer than 18 means rows were deleted to go green"
            % len(rows))

    untagged = []
    for rel, status in rows:
        if not (root / rel).is_file():
            untagged.append(rel + " (missing)")
        elif ("// status: " + status) not in read(root, rel):
            untagged.append("%s (want %s)" % (rel, status))
    c.check("P5: every listed header carries the status the table claims",
            not untagged, "; ".join(untagged[:4]))

    exports: set[str] = set()
    for rel in ("ime/rospinyin.def", "xingma/ime/rosxingma.def",
                "tip/rospinyin-tip.def"):
        exports |= def_symbols(read(root, rel))
    leaked = []
    for rel, status in rows:
        if status != "draft" or not (root / rel).is_file():
            continue
        header = strip_cpp_comments(read(root, rel))
        for sym in exports:
            if re.search(r"\b" + re.escape(sym) + r"\b", header):
                leaked.append("%s <- %s" % (sym, rel))
    c.check("P5: no draft contract symbol reaches a .def export",
            not leaked, "; ".join(leaked[:4]))

    pinned = dict(rows).get("framework/include/imfw/dat_format.hpp")
    c.check("P5: dat_format stays freeze (the binary-pinned contract)",
            pinned == "freeze", "found %r" % pinned)

    # DEF-020 A (round 20): per-process foreground watchdog. These are the
    # static half of AC1/AC2; the dynamic half is the clone/Win11 evidence in
    # S6. Literal checks stay here so a "fix" that merely deletes the tray
    # icon cannot turn the counter green.
    tray_a = strip_cpp_comments(read(root, "tip/tsf_tray.cpp"))
    bar_a = strip_cpp_comments(read(root, "tip/tsf_toolbar.cpp"))
    tip_hdr_a = strip_cpp_comments(read(root, "tip/tip_internal.hpp"))
    ui_hdr_a = strip_cpp_comments(read(root, "framework/platform/win32/imm32/ime_ui.h"))
    c.check("DEF020-A1: one foreground predicate, TSF focus + Win32 cross-check",
            "bool tip_has_foreground_focus" in tray_a
            and "has_focus_document()" in tray_a
            and "GetWindowThreadProcessId" in tray_a
            and "tip_has_foreground_focus(TextService* service)" in tip_hdr_a,
            "a single predicate must be shared by the tray and the toolbar; "
            "Win32 foreground alone is not enough (S1 implementation constraint)")
    c.check("DEF020-A2: watchdog timer survives hidden icons and reconciles all hosts",
            "WM_TIMER" in tray_a and "kTrayWatchdogId" in tray_a
            and "toolbar_watchdog_tick();" in tray_a
            and "void toolbar_watchdog_tick()" in bar_a
            and "tray_watchdog_start();" in bar_a
            and "if (g_focus_slots.empty()) tray_watchdog_stop();" in bar_a,
            "the timer must stay armed while every host is non-foreground, "
            "otherwise a lost OnSetFocus(FALSE) can never recover")
    c.check("DEF020-A3: losing focus cascades toolbar, candidates and tray",
            "void hide_ui(TextService* service)" in bar_a
            and "UiToolbarHide(ui_handle(service));" in bar_a
            and "UiHide(ui_handle(service));" in bar_a
            and "tray_hide(service);" in bar_a
            and "slot->shown = false;" in bar_a,
            "reuse the existing UiToolbarHide/UiHide instead of adding a "
            "shared-layer entry; no toolbar/candidate orphan after focus loss")
    c.check("DEF020-A4: TaskbarCreated re-adds only through reconciliation",
            "g_taskbar_created" in tray_a
            and "g_tray_added = false;" in tray_a
            and "toolbar_watchdog_tick();" in tray_a
            and not re.search(r"if \(g_tray_owner != nullptr\)\s*tray_add\(\)", tray_a),
            "a stale host must not resurrect its rose when explorer restarts")
    c.check("DEF020-A5: tray message semantics are not versioned",
            "NIM_SETVERSION" not in tray_a and "NOTIFYICON_VERSION_4" not in tray_a,
            "VERSION_4 changes lParam to event ids and breaks tray_proc's "
            "WM_LBUTTONUP/WM_RBUTTONUP dispatch")
    c.check("DEF020-A6: share-layer API surface unchanged by A",
            "UiToolbarForeground" not in ui_hdr_a
            and "UiToolbarWatchdog" not in ui_hdr_a
            and "UiTrayHide" not in ui_hdr_a,
            "A lives entirely in tip/; the IMM32 bridge header gains no entry")
    register_a = strip_cpp_comments(read(root, "tip/tsf_register.cpp"))
    c.check("DEF020-A7: TIP registration publishes its own icon path",
            "HRESULT own_dll_path(std::wstring& out)" in register_a
            and "L\"IconFile\"" in register_a
            and "L\"IconIndex\"" in register_a
            and "icon_file.c_str(), static_cast<ULONG>(icon_file.size()), 0" in register_a,
            "Win11 shows the IME brand icon only when LanguageProfile has "
            "IconFile/IconIndex; an empty string leaves only the language label")
    key_sink_a = strip_cpp_comments(read(root, "tip/tsf_key_sink.cpp"))
    c.check("DEF020-A8: same-process TSF hosts accept the live TIP thread",
            "if (thread == GetCurrentThreadId()) return true;" in tray_a
            and "if (foreground_pid != GetCurrentProcessId()) return false;" in tray_a
            and "return service->has_input_focus();" in tray_a,
            "Win11 Notepad runs its window and its TIP on different threads of "
            "one process; a thread-equality-only test hides the toolbar on "
            "every key (DEF-024). The process gate still rejects other apps")
    c.check("DEF020-A9: input-focus signal survives a null GetFocus document",
            "void set_tsf_foreground(bool on)" in tip_hdr_a
            and "m_tsf_foreground" in tip_hdr_a
            and "bool has_input_focus() const" in tip_hdr_a
            and "set_tsf_foreground(foreground);" in key_sink_a
            and "if (pic != nullptr) m_tsf_foreground = true;" in bar_a
            and "m_tsf_foreground = false;" in strip_cpp_comments(
                read(root, "tip/tsf_text_service.cpp")),
            "GetFocus() stays null after Win+D/Alt+Tab on Win11 Notepad while "
            "the same TIP thread keeps receiving keys; OnSetFocus and key "
            "contexts must keep the live thread visible")
    c.check("DEF020-A10: shell surfaces never keep the toolbar/tray alive",
            "bool is_shell_surface(HWND hwnd)" in tray_a
            and "L\"Progman\"" in tray_a
            and "L\"WorkerW\"" in tray_a
            and "L\"Shell_TrayWnd\"" in tray_a
            and "L\"Shell_SecondaryTrayWnd\"" in tray_a
            and "if (is_shell_surface(foreground)) return false;" in tray_a,
            "Win+D puts Progman in front on explorer's own TIP thread; that "
            "thread still reports a TSF focus document, so the desktop and "
            "taskbar classes must be rejected before the focus checks")


    # 2026-12-15 cleanup round:
    #   DEF-025 — settings_dialog's child controls were overpainted on LiberNT
    #   because WM_ERASEBKGND ignores WS_CLIPCHILDREN; the dialog now excludes
    #   every child rectangle before filling grey.
    #   DEF-026 — the bundled RoseSymbol font's U6 merge kept NotoSansMath
    #   win metrics (3105/2550), shrinking every key face to ~1/3; the pin is
    #   now the metric-remediated subset and the script carries the exact
    #   deterministic transform.
    #   Installer font integration — /tsf and /tsfdefault install the bundled
    #   font (the CLI has no GUI shell), /tsfu removes only an owned copy.
    dlg_clean = strip_cpp_comments(
        read(root, "framework/platform/win32/ui/settings_dialog.cpp"))
    c.check("DEF025-B1: settings dialog erase excludes child windows",
            "case WM_ERASEBKGND:" in dlg_clean
            and "ExcludeClipRect(dc, r.left, r.top, r.right, r.bottom)" in dlg_clean
            and "GetWindow(dlg, GW_CHILD)" in dlg_clean
            and "FillRect(dc, &cr, bg)" in dlg_clean
            and "RestoreDC(dc, saved)" in dlg_clean,
            "LiberNT ignores WS_CLIPCHILDREN on hand-built dialogs; the parent "
            "erase must not paint over already-drawn child controls")
    c.check("DEF025-B2: settings dialog ships without temporary tracing",
            "RP_DLG_TRACE" not in dlg_clean
            and "DLGTRACE" not in dlg_clean
            and "child_trace_proc" not in dlg_clean
            and "CreateFileW" not in dlg_clean
            and "WriteFile" not in dlg_clean
            and "GWLP_WNDPROC" not in dlg_clean,
            "the DLGTRACE instrumentation must not reach the product DLL")
    c.check("DEF025-B3: WM_PAINT does not re-fill over children",
            "case WM_PAINT:" in dlg_clean
            and "BeginPaint(dlg, &ps);" in dlg_clean
            and "EndPaint(dlg, &ps);" in dlg_clean
            and "FillRect" not in dlg_clean.split("case WM_PAINT:", 1)[1].split(
                "case ", 1)[0],
            "child paints interleave with the dialog's; the parent paint path "
            "must leave child rectangles alone")
    c.check("DEF026-B1: RoseSymbol pin is the metric-remediated subset",
            "3c5047061e82dfceb0c6f6a7822bcc1495944c11cf8d5b82e0a22bb462041756"
            in font_meta
            and "3c5047061e82dfceb0c6f6a7822bcc1495944c11cf8d5b82e0a22bb462041756"
            in font_gen
            and "3c5047061e82dfceb0c6f6a7822bcc1495944c11cf8d5b82e0a22bb462041756"
            in font_script
            and "bbb6c119c58c2a9452574eaa11e78a486c4c4899e7e64ae2f0eb210a60121618"
            in font_script,
            "the legacy U6 product must be transformed deterministically; an "
            "untouched pin reintroduces the tiny key-face glyphs")
    c.check("DEF026-B2: vertical metrics fix is deterministic and complete",
            "def fix_vertical_metrics(data: bytes)" in font_script
            and "def remediate(data: bytes)" in font_script
            and "recalcTimestamp=False" in font_script
            and "hhea.ascent = 1069" in font_script
            and "hhea.descent = -293" in font_script
            and "os2.sTypoAscender = 1069" in font_script
            and "os2.sTypoDescender = -293" in font_script
            and "os2.usWinAscent = 1069" in font_script
            and "os2.usWinDescent = 293" in font_script
            and "data = remediate(load_font_bytes())" in font_script,
            "all four win/typo/hhea metric groups must be pinned; one missing "
            "group leaves GDI scaling glyphs on its own win box")
    c.check("DEF026-B3: docs record the metric remediation",
            "1069" in read(root, "docs/font/ROSE-SYMBOL-FONT.md")
            and "3c504706" in read(root, "docs/font/ROSE-SYMBOL-FONT.md")
            and "usWinAscent" in read(root, "docs/font/ROSE-SYMBOL-FONT.md"),
            "the font doc must explain why the byte stream changed")
    code_iro = strip_cpp_comments(
        read(root, "tools/install-rospinyin/install.cpp"))
    install_tip_body = function_body(code_iro, r"int install_tip\(bool make_default\)") or ""
    uninstall_tip_body = function_body(code_iro, r"int uninstall_tip\(\)") or ""
    inquire_body = function_body(code_iro, r"bool msctfime_inquire_unicode\(\)") or ""
    bridge_body = function_body(code_iro, r"int ensure_bridge_component\(\)") or ""
    locale_body = function_body(code_iro, r"int ensure_user_locale\(\)") or ""
    restore_locale_body = function_body(code_iro, r"int restore_user_locale\(\)") or ""
    c.check("TIPFONT-B1: /tsf and /tsfdefault install the bundled font",
            "install_tip_font();" in install_tip_body
            and "rose::install(rose::kPinyinInstallKey" in code_iro
            and "already present" in code_iro
            and "(ROSESYM.TTF); reboot" in code_iro,
            "the CLI TIP path has no GUI shell to install RoseSymbol; the "
            "installer itself must deliver it")
    c.check("TIPFONT-B2: /tsfu samples ownership before deleting the key",
            "rose::owned(" in uninstall_tip_body
            and "delete_tip_state();" in uninstall_tip_body
            and uninstall_tip_body.index("rose::owned(")
            < uninstall_tip_body.index("delete_tip_state();")
            and "remove_tip_font(rose_owned);" in uninstall_tip_body,
            "the marker lives in the install key; sampling after deletion "
            "would classify our font as System and leave it behind (DEF-011)")
    c.check("DEF015-B1: installer probes msctfime dynamically, no byte signature",
            "LoadLibraryW(path)" in inquire_body
            and "GetProcAddress(mod, \"CtfImeInquireExW\")" in inquire_body
            and "IME_PROP_UNICODE" in inquire_body
            and "SUCCEEDED(hr)" in inquire_body
            and "FreeLibrary(mod)" in inquire_body
            and "msctfime_inquire_unicode()" in bridge_body
            and "0x000B000A" not in code_iro
            and "0x0003000A" not in code_iro,
            "the Dec image's rebuilt msctfime.ime already carries the bit; "
            "only older images need rpmsctf.ime")
    c.check("DEF016-B1: locale ensure/restore is backed up and marker-gated",
            "kLocaleBackupValue" in locale_body
            and "kLocaleWrittenValue" in locale_body
            and "write_sz_value(HKEY_CURRENT_USER, kInternationalKey, L\"Locale\"" in locale_body
            and "restore_user_locale();" in uninstall_tip_body
            and "kLocaleWrittenValue" in restore_locale_body
            and "kInternationalKey, L\"Locale\", backup" in restore_locale_body,
            "/tsf must remember and /tsfu must restore the user locale")
    # T6: the dual-frontend mutex decision table is pure logic, host-pinned,
    # and both installer gates must consume it (a hand-rolled gate would let
    # the two directions drift apart again).
    mutex_h = read(root, "tools/install-rospinyin/install_mutex.hpp")
    c.check("T6-B1: mutex decision table is pure and both-direction",
            "struct PackageState" in mutex_h
            and "inline bool should_install_imm" in mutex_h
            and "inline bool should_install_tip" in mutex_h
            and "return !state.tip_installed" in mutex_h
            and "return !state.imm_installed" in mutex_h,
            "the refusal must live in one host-testable table, not two call sites")
    code_iro2 = strip_cpp_comments(read(root, "tools/install-rospinyin/install.cpp"))
    c.check("T6-B2: both installer gates consume the decision table",
            "should_install_imm(tip_state)" in code_iro2
            and "should_install_tip(imm_state)" in code_iro2
            and '#include "install_mutex.hpp"' in read(root,
                "tools/install-rospinyin/install.cpp"),
            "/step1 and /tsf must ask the same table, not their own ifs")
    tsf_h = read(root, "tests/tsf_host_test.cpp")
    cmake_t = read(root, "tests/CMakeLists.txt")
    c.check("T6-B3: host test exists and is registered",
            "should_install_imm(PackageState{false, true})" in tsf_h
            and "should_install_tip(PackageState{true, false})" in tsf_h
            and "rospinyin-tsf-host" in cmake_t,
            "the dual-frontend table must run on the host suite")
    c.check("TIPFONT-B4: /tsfu schedules a locked TIP file for reboot deletion",
            "MoveFileExW(dst, nullptr, MOVEFILE_DELAY_UNTIL_REBOOT)" in uninstall_tip_body,
            "a DLL still mapped by explorer cannot be deleted now; without "
            "MOVEFILE_DELAY_UNTIL_REBOOT the promised reboot cleanup never "
            "happens and the file stays in System32 after /tsfu")
    c.check("TIPFONT-B3: locked owned font upgrades via pending reboot move",
            "L\"ROSESYM.NEW\"" in font_win
            and "before == imfw::rose_symbol::FontState::Owned" in font_win
            and "MOVEFILE_REPLACE_EXISTING |" in font_win
            and "MOVEFILE_DELAY_UNTIL_REBOOT" in font_win
            and "MoveFileExW(staged.c_str(), path," in font_win,
            "a font mapped by GDI cannot be overwritten; stage a sibling and "
            "move it over ROSESYM.TTF on the reboot the install already asks "
            "for, or upgraded users keep the legacy tiny-metric font")
    c.check("DEF015-B2: /tsfu restores the bridge component too",
            "restore_bridge_component();" in uninstall_tip_body
            and "ensure_bridge_component();" in install_tip_body
            and "kBridgeBackupValue" in (function_body(
                code_iro, r"int restore_bridge_component\(\)") or "")
            and "kBridgeWrittenValue" in (function_body(
                code_iro, r"int restore_bridge_component\(\)") or ""),
            "a deployed rpmsctf.ime bridge must be restored on /tsfu")

    # U1/M6-F2: independent U-mode component-pinyin data + guarded state machine.
    gen = read(root, "tools/umode/build_umode_dat.py")
    guard = read(root, "pinyin/include/rospinyin/umode_guard.hpp")
    umode_hdr = read(root, "pinyin/include/rospinyin/umode_index.hpp")
    umode_src = read(root, "pinyin/src/umode_index.cpp")
    session_h = read(root, "pinyin/include/rospinyin/pinyin_session.hpp")
    session_cpp = strip_cpp_comments(read(root, "pinyin/src/pinyin_session.cpp"))
    notice = read(root, "NOTICE.txt")
    c.check("UMODE-B1: independent RPU1 dat, DAT-FORMAT-V2 untouched",
            'MAGIC = b"RPU1"' in gen
            and "kUmodeSize" in guard and "kUmodeSha256" in guard
            and "kMagic[8] = {'R', 'O', 'S', 'P', 'Y', 'D', 'A', 'T'}" in
                read(root, "framework/include/imfw/dat_format.hpp")
            and "status: freeze" in
                read(root, "framework/include/imfw/dat_format.hpp"),
            "U-mode data must use its own magic and size+SHA-256 pin, never "
            "extend the frozen DAT-FORMAT-V2 header")
    c.check("UMODE-B2: permitted data licences only, NOTICE attribution",
            "kfcd/chaizi" in notice and "CC BY 3.0" in notice
            and "yi-bai/ids" in notice and "MIT License" in notice
            and "CC BY-NC-ND" in notice and "GPLv2+" in notice,
            "only CC BY 3.0 / MIT data enters the build; excluded licences "
            "are documented, not silently copied")
    c.check("UMODE-B3: lazy load, pending fallback, no M5 learning",
            "load_umode_index()" in umode_hdr
            and "verify_guard" in umode_src
            and "u_pending_" in session_h and "u_mode_active_" in session_h
            and "umode_load_done_" in session_h
            and "class Sha256" in umode_src
            and "if (u_mode_active_) {" in session_cpp
            and "clear_u_mode();" in session_cpp
            and session_cpp.count("learn_commit(text, consumed);") == 1
            and session_cpp.find("if (u_mode_active_) {") <
                session_cpp.find("learn_commit(text, consumed);"),
            "U-mode must load lazily, replay non-U prefixes, and skip "
            "learn_commit on U commits")
    c.check("UMODE-B4: host test and settings toggle are wired",
            "rospinyin-umode" in cmake_t
            and "AC4 U commit does not learn" in read(root, "tests/umode_test.cpp")
            and "u_mode_enabled" in read(root, "framework/include/imfw/settings.hpp")
            and "u 模式笔画" not in read(root, "pinyin/src/scheme.cpp"),
            "AC1-AC6 host coverage, a real settings toggle, and removal of "
            "the deferred placeholder must ship together")
    c.check("UMODE-B5: release build links the real loader, not the weak stub",
            re.search(r"#if\s+!defined\(ROSPINYIN_REQUIRE_SYSTEM_TABLE\)"
                      r"(?:(?!#endif).)*?load_umode_index",
                      umode_src, re.S) is not None
            and "host/umode_source_win.cpp" in read(root, "pinyin/CMakeLists.txt")
            and "host/umode_source_haiku.cpp" in read(root, "pinyin/CMakeLists.txt"),
            "the weak load_umode_index() stub must compile out under "
            "ROSPINYIN_REQUIRE_SYSTEM_TABLE (WIN32/Haiku release); otherwise "
            "the strong loader object is never pulled from the static archive "
            "and U-mode silently disables itself")
    # P1: the 5th payload has to travel the whole chain — header -> GUI + CLI
    # -> both release zips -> guard gate — and nothing may quietly drop a leg.
    gui_rc_p1 = read(root, "tools/install-rospinyin/gui_res.rc")
    gui_cpp_p1 = read(root, "tools/install-rospinyin/gui.cpp")
    inst_p1 = strip_cpp_comments(read(root, "tools/install-rospinyin/install.cpp"))
    hdr_p1 = read(root, "tools/install-rospinyin/payload_base64.hpp")
    ci_p1 = read(root, ".github/workflows/ci.yml")
    gp_p1 = read(root, "tools/check_gui_payload.py")
    extract_p1 = read(root, "tools/umode/extract_umode_dat.py")
    c.check("UMODE-B6: 5th payload chain (header, GUI, CLI, CI zips, guard gate)",
            "ROSPINYIN_IDR_UMODE_PAYLOAD 115" in hdr_p1
            and "ROSPINYIN_IDR_UMODE_PAYLOAD RCDATA" in gui_rc_p1
            and "ROSPINYIN_UMODE_PAYLOAD_RC_BYTES" in gui_rc_p1
            and "kUmodeFileName" in gui_cpp_p1
            and "ROSPINYIN_IDR_UMODE_PAYLOAD" in gui_cpp_p1
            and "kUmodeFileName" in inst_p1
            and "kUmodeSha256" in inst_p1
            and "ROSPINYIN_UMODE_PAYLOAD_BYTES" in extract_p1
            and "kUmodeSha256" in extract_p1 and "kUmodeSize" in extract_p1
            and extract_p1.count("umode_guard.hpp") >= 1
            and "tools/umode/extract_umode_dat.py --output ros-cli/rospinyin-umode.dat" in ci_p1
            and "tools/umode/extract_umode_dat.py --output libernt/rospinyin-umode.dat" in ci_p1
            and "test -s ros-cli/rospinyin-umode.dat" in ci_p1
            and "test -s libernt/rospinyin-umode.dat" in ci_p1
            and "embedded_umode_bytes" in gp_p1 and "guard_umode_pin" in gp_p1
            and "kUmodeSha256" in gp_p1,
            "the U-mode index must travel header -> GUI/CLI -> both release "
            "zips and be pinned by check_gui_payload")
    # P1: O1/O3/O4/O5/O6/O8 stay closed — each item has an explicit anchor so
    # a later edit cannot silently reopen it.
    c.check("UMODE-B7: P1 observations O1/O3/O4/O5/O6/O8 closed with gates",
            "u_pending_raw_" not in session_h
            and "u_pending_raw_" not in session_cpp
            and "<rospinyin/umode_guard.hpp>" in read(root, "pinyin/src/umode_index.cpp")
            and "<rospinyin/umode_guard.hpp>" in session_cpp
            and "<rospinyin/umode_guard.hpp>" in read(root, "pinyin/host/umode_source_win.cpp")
            and "<rospinyin/umode_guard.hpp>" in read(root, "pinyin/host/umode_source_haiku.cpp")
            and not (root / "tools/umode/umode_guard.hpp").exists()
            and "${CMAKE_CURRENT_SOURCE_DIR}/.." not in read(root, "pinyin/CMakeLists.txt")
            and "umode::kUmodeMaxKeyBytes" in session_cpp
            and "umode::kUmodeMaxComponents" in session_cpp
            and "kUmodeMaxComponents = 4" in guard
            and "kUmodeMaxKeyBytes = 24" in guard
            and "ID_DEF_U_MODE" not in read(root, "framework/platform/win32/ui/settings_dialog.cpp")
            and "ID_DEF_V_MODE" in read(root, "framework/platform/win32/ui/settings_dialog.cpp")
            and "ID_DEF_FUZZY" in read(root, "framework/platform/win32/ui/settings_dialog.cpp")
            and "O6 u' leaves an empty composition" in read(root, "tests/umode_test.cpp")
            and "// status: candidate" in umode_hdr
            and "umode_index.hpp" in read(root, "docs/plan/INTERFACE-STATUS.md"),
            "P1 observations must stay closed (dead field, guard location, "
            "segmenter caps, deferred enum, pending quote, status row)")

    return c.summary()


def main() -> int:
    parser = argparse.ArgumentParser(description="M1 contract checker")
    parser.add_argument("--root", type=Path,
                        default=Path(__file__).resolve().parent.parent,
                        help="repository root (defaults to the parent of tools/)")
    args = parser.parse_args()
    return run(args.root.resolve())


if __name__ == "__main__":
    sys.exit(main())
