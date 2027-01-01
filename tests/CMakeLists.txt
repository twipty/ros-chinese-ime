# RosPinyin - Simplified Chinese pinyin IME for ReactOS
# SPDX-License-Identifier: MIT
# See LICENSE and NOTICE.txt at the repository root.

add_executable(rospinyin-smoke smoke_test.cpp)
target_link_libraries(rospinyin-smoke PRIVATE rospinyin-engine)
add_test(NAME smoke COMMAND rospinyin-smoke)

# WBS 2.4 host-side counterpart: passthrough semantics + 50 switch cycles.
# The passthrough session and build id are framework-owned (imfw-engine).
add_executable(rospinyin-session session_test.cpp)
target_link_libraries(rospinyin-session PRIVATE rospinyin-engine)
add_test(NAME session COMMAND rospinyin-session)

# M2: shared pinyin normalization (tone digits + u-umlaut -> v key).
add_executable(rospinyin-pinyin pinyin_test.cpp)
target_link_libraries(rospinyin-pinyin PRIVATE rospinyin-engine)
add_test(NAME pinyin COMMAND rospinyin-pinyin)

# M2 engine skeleton: segmentation, v-key candidates, commit paths.
add_executable(rospinyin-pinyin-session pinyin_session_test.cpp)
target_link_libraries(rospinyin-pinyin-session PRIVATE rospinyin-engine)
add_test(NAME pinyin-session COMMAND rospinyin-pinyin-session)

# M2 UI logic: 9-candidate paging and digit selection (framework-owned).
add_executable(rospinyin-candidate-pager candidate_pager_test.cpp)
target_link_libraries(rospinyin-candidate-pager PRIVATE imfw-engine)
add_test(NAME candidate-pager COMMAND rospinyin-candidate-pager)

# Missing-.dat abnormal state (decision 2026-11-19): the empty-table
# contract. Pins that a release build without the built-in table (and with a
# missing/unreadable .dat) keeps the session alive: letters accumulate,
# candidates stay empty, Backspace/Esc exit, nothing crashes. Runs in BOTH
# configurations: the empty table is built by hand, so the test means the
# same thing whether or not kBuiltin is compiled in.
add_executable(rospinyin-builtin-gate builtin_gate_test.cpp)
target_link_libraries(rospinyin-builtin-gate PRIVATE rospinyin-engine)
add_test(NAME builtin-gate COMMAND rospinyin-builtin-gate)

# M2.5 framework extraction: the Scheme plugin contract (reuse seam).
add_executable(rospinyin-scheme scheme_test.cpp)
target_link_libraries(rospinyin-scheme PRIVATE rospinyin-engine)
add_test(NAME pinyin-scheme COMMAND rospinyin-scheme)

# X2-a0: the scheme *injection* seam. No pinyin, no Windows: a fake scheme goes
# in through SchemeRegistry::install() and the framework is not edited to allow
# it. This is the 30-line test that proves the plugin seam is a seam.
add_executable(rospinyin-scheme-registry scheme_registry_test.cpp)
target_link_libraries(rospinyin-scheme-registry PRIVATE imfw-engine)
add_test(NAME scheme-registry COMMAND rospinyin-scheme-registry)

# X2-a0: the seam's second consumer. samples/toy-scheme is what a new input
# method looks like, so it is exercised on the host instead of being a folder
# nobody links. Links imfw-engine only — no pinyin, no data.
add_executable(rospinyin-toy-scheme toy_scheme_test.cpp ../samples/toy-scheme/toy_scheme.cpp)
target_include_directories(rospinyin-toy-scheme PRIVATE
    "${PROJECT_SOURCE_DIR}/samples/toy-scheme")
target_link_libraries(rospinyin-toy-scheme PRIVATE imfw-engine)
add_test(NAME toy-scheme COMMAND rospinyin-toy-scheme)

# P11: word-band evaluation tool. Not a test -- it needs the shipped .dat files
# and a sample list, and it reports a number instead of passing/failing (the
# only assertion is the optional --fail-under, used once a baseline exists).
# Kept in the host build so the reported number comes from the real session.
add_executable(rospinyin-lexeval ../tools/lexeval/lexeval.cpp)
target_link_libraries(rospinyin-lexeval PRIVATE rospinyin-engine)

# X2-a: the key policy, compiled without <windows.h>. Before this target the
# IME's busiest branch (which key means what) had no host-side coverage at all;
# the fake engine/host here are also the base X2-b extends.
add_executable(rospinyin-host-key host_key_test.cpp)
target_link_libraries(rospinyin-host-key PRIVATE imfw-engine)
add_test(NAME host-key COMMAND rospinyin-host-key)

# X2-c: the routing decision alone. One key in, one Intent out — no engine, no
# host, so every branch is asked directly instead of being inferred from a
# smoke test's call log. This is what "M1 Intent 中间语言" buys: a vocabulary a
# second frontend can consume without inheriting ours.
add_executable(rospinyin-key-route key_route_test.cpp)
target_link_libraries(rospinyin-key-route PRIVATE imfw-engine)
add_test(NAME key-route COMMAND rospinyin-key-route)

# M3: the shared ASCII -> fullwidth Chinese punctuation table. One table in the
# framework, reused by every Chinese scheme (pinyin now, shape IME later).
add_executable(rospinyin-punctuation punctuation_test.cpp)
target_link_libraries(rospinyin-punctuation PRIVATE imfw-engine)
add_test(NAME punctuation COMMAND rospinyin-punctuation)

# M3 shift fix: the vk -> char table as a Windows-free pure function. Without
# this target the shift half of every punctuation key is untestable on Linux.
add_executable(rospinyin-key-char key_char_test.cpp)
# A0-3: the VK table is a Win32 platform header now; it stays OS-header-free
# so this host test can still exercise it without any Windows SDK.
target_include_directories(rospinyin-key-char PRIVATE
    "${PROJECT_SOURCE_DIR}/framework/platform/win32/imm32")
target_link_libraries(rospinyin-key-char PRIVATE imfw-engine)
add_test(NAME key-char COMMAND rospinyin-key-char)

# X2-b: the same layers, but asserting the *sequence* instead of single
# decisions. One fixed key run (zhongguo -> 2 -> Backspace x2 -> Esc -> lone
# Shift), one exact host-call log. This is the net X2-c/X2-d must not move:
# both promise "the call sequence is unchanged", which is otherwise only
# checkable by reading a diff.
add_executable(rospinyin-host-smoke host_smoke_test.cpp)
target_link_libraries(rospinyin-host-smoke PRIVATE imfw-engine)
add_test(NAME host-smoke COMMAND rospinyin-host-smoke)

# 状态指示器: the toolbar caption carries fOpen ("拼:开" / "拼:关"). The window
# needs GDI and cannot be tested here; the caption is composed in
# imfw/toolbar_text.cpp and is exactly what this pins.
add_executable(rospinyin-toolbar-text toolbar_text_test.cpp)
target_link_libraries(rospinyin-toolbar-text PRIVATE rospinyin-engine)
add_test(NAME toolbar-text COMMAND rospinyin-toolbar-text)

# M6/P9 S2 rework: the icon toolbar state is a Win32 UI-layer contract. A0-3
# pattern: the header stays OS-free, so the host pins it via an explicit path
# without pulling any GDI type into the test.
add_executable(rospinyin-toolbar-state toolbar_state_test.cpp)
target_include_directories(rospinyin-toolbar-state PRIVATE
    "${PROJECT_SOURCE_DIR}/framework/platform/win32/ui")
target_link_libraries(rospinyin-toolbar-state PRIVATE imfw-engine)
add_test(NAME toolbar-state COMMAND rospinyin-toolbar-state)

# M5 S2: whole-sentence lattice/Viterbi decoding + self-learning lexicon.
# Pure logic, no Windows headers; covers AC1/AC2/AC3/AC4/AC7/AC9.
add_executable(rospinyin-sentence-decode sentence_decode_test.cpp)
target_link_libraries(rospinyin-sentence-decode PRIVATE rospinyin-engine)
add_test(NAME sentence-decode COMMAND rospinyin-sentence-decode)

# M5 S2 session wiring: sentence candidate promotion + self-learning threshold.
add_executable(rospinyin-session-m5 session_m5_test.cpp)
target_link_libraries(rospinyin-session-m5 PRIVATE rospinyin-engine)
add_test(NAME session-m5 COMMAND rospinyin-session-m5)

# M5 S2 persistence seam: default-on switch, save/load round-trip, damage reuse.
add_executable(rospinyin-user-data user_data_test.cpp)
target_link_libraries(rospinyin-user-data PRIVATE rospinyin-engine)
add_test(NAME user-data COMMAND rospinyin-user-data)

# M6 S2: unified Settings value object + persistence seam. Windows-free pure
# logic (defaults, serialize/deserialize, field-level fallback, in-memory seam)
# so the settings dialog's data contract is fully host-tested.
add_executable(rospinyin-settings settings_test.cpp)
target_link_libraries(rospinyin-settings PRIVATE rospinyin-engine)
add_test(NAME settings COMMAND rospinyin-settings)

# M6/P9 S2: soft-keyboard symbol pages belong to the Win32 UI layer (the one
# consumer), but the table itself is OS-header-free. A0-3 pattern: the host
# pins the page set/contents through an explicit include path, no library link.
add_executable(rospinyin-soft-key-data soft_keyboard_data_test.cpp)
target_include_directories(rospinyin-soft-key-data PRIVATE
    "${PROJECT_SOURCE_DIR}/framework/platform/win32/ui")
target_link_libraries(rospinyin-soft-key-data PRIVATE imfw-engine)
add_test(NAME soft-key-data COMMAND rospinyin-soft-key-data)

# M6 S2 R3: full/halfwidth is a character-width control independent of the
# Chinese-vs-English punctuation gate. Header-only conversion + session
# derivation, pinned on the host without any Windows header.
add_executable(rospinyin-character-width character_width_test.cpp)
target_link_libraries(rospinyin-character-width PRIVATE imfw-engine)
add_test(NAME character-width COMMAND rospinyin-character-width)

# DEF-012: the soft keyboard's pressed-key mirror. The state machine is in
# framework/include (OS-free); the VK -> slot resolution lives in the UI dir's
# OS-free table, reached here the same way soft-key-data reaches it (A0-3).
# Both halves of the fix are host-decidable; the window itself is not.
add_executable(rospinyin-soft-key-press soft_key_press_test.cpp)
target_include_directories(rospinyin-soft-key-press PRIVATE
    "${PROJECT_SOURCE_DIR}/framework/platform/win32/ui")
target_link_libraries(rospinyin-soft-key-press PRIVATE imfw-engine)
add_test(NAME soft-key-press COMMAND rospinyin-soft-key-press)

# A3-2/P9 S2: the narrow UI backend interface, host-implementable with a
# recording fake (proves no OS type leaked into core).
add_executable(rospinyin-ui-backend ui_backend_test.cpp)
target_link_libraries(rospinyin-ui-backend PRIVATE imfw-engine)
add_test(NAME ui-backend COMMAND rospinyin-ui-backend)

# G1 regression: multi-codepoint commits (WM_IME_CHAR per UTF-16 unit).
add_executable(rospinyin-emit-text emit_text_test.cpp)
target_link_libraries(rospinyin-emit-text PRIVATE imfw-engine)
add_test(NAME emit-text COMMAND rospinyin-emit-text)

# G4 connected conclusion: UTF-8 compositions with byte-wise fallback.
add_executable(rospinyin-utf8 utf8_test.cpp)
target_link_libraries(rospinyin-utf8 PRIVATE imfw-engine)
add_test(NAME utf8 COMMAND rospinyin-utf8)

# Generic CodeTable utility: synthetic dat parsing, candidate ordering and
# corruption rejection (framework/src/code_table.cpp, pinyin-agnostic).
add_executable(rospinyin-code-table code_table_test.cpp)
target_link_libraries(rospinyin-code-table PRIVATE imfw-engine)
add_test(NAME code-table COMMAND rospinyin-code-table)

# GUI 安装器的平台白名单 / step1..4 编排 / payload 校验，全部为 Windows-free
# 纯逻辑。它们是路线 C 与 Windows 误装闸门在 Linux CI 上唯一可直接验的部分。
add_executable(rospinyin-installer-logic installer_logic_test.cpp)
target_include_directories(rospinyin-installer-logic PRIVATE
    "${PROJECT_SOURCE_DIR}/tools/install-rospinyin"
    # installer_logic_test.cpp includes <imfw/rose_symbol_font.hpp>; without
    # this the target never compiled on the host, so its assertions were dead.
    "${PROJECT_SOURCE_DIR}/framework/include"
    # P1: the UMODE payload is checked against rospinyin/umode_guard.hpp.
    "${PROJECT_SOURCE_DIR}/pinyin/include")
add_test(NAME installer-logic COMMAND rospinyin-installer-logic)

# M4 S2 / AC2: the word-list rejection guard is a Windows-free pure function.
# It lives in the pinyin public include tree so the host can decide all four
# failure states (missing / truncated / corrupt / hash mismatch) directly.
add_executable(rospinyin-lexicon-guard lexicon_guard_test.cpp)
target_include_directories(rospinyin-lexicon-guard PRIVATE
    "${PROJECT_SOURCE_DIR}/pinyin/include")
add_test(NAME lexicon-guard COMMAND rospinyin-lexicon-guard)

# P1 verification stage: pure codepoint -> WenJin plane mapping, shared by the
# guest GDI probe tool. No <windows.h>; host-testable.
add_executable(rospinyin-glyph-probe-logic glyph_probe_logic_test.cpp)
target_include_directories(rospinyin-glyph-probe-logic PRIVATE
    "${PROJECT_SOURCE_DIR}/tools/glyph-probe"
    "${PROJECT_SOURCE_DIR}/framework/include")
add_test(NAME glyph-probe-logic COMMAND rospinyin-glyph-probe-logic)

# P1 implementation stage: UTF-16 text -> per-plane runs. Windows-free; the
# Win32 UI consumes the same head but cannot be host-tested.
add_executable(rospinyin-glyph-plane glyph_plane_test.cpp)
target_link_libraries(rospinyin-glyph-plane PRIVATE imfw-engine)
add_test(NAME glyph-plane COMMAND rospinyin-glyph-plane)

# Static M1 contract checks (exports, version resource, M0 red lines).
find_program(ROSPINYIN_PYTHON NAMES python3 python QUIET)
if(ROSPINYIN_PYTHON)
    add_test(NAME m1-contract
             COMMAND "${ROSPINYIN_PYTHON}"
                     "${PROJECT_SOURCE_DIR}/tools/check_m1.py"
                     --root "${PROJECT_SOURCE_DIR}")
else()
    message(STATUS "Python3 not found; M1 contract check skipped")
endif()

# M2: end-to-end mkdat test on checked-in fixtures (no network needed).
if(TARGET mkdat AND ROSPINYIN_PYTHON)
    add_test(NAME mkdat-e2e
             COMMAND "${ROSPINYIN_PYTHON}"
                     "${PROJECT_SOURCE_DIR}/tests/check_mkdat.py"
                     --mkdat $<TARGET_FILE:mkdat>
                     --root "${PROJECT_SOURCE_DIR}")
else()
    message(STATUS "mkdat or Python3 unavailable; mkdat-e2e skipped")
endif()

# On a Windows build host the core's edit_settings() stub is compiled out
# (IMFW_HAS_WIN32_UI), and the real implementation lives in the Win32 UI
# library. The host suite deliberately links no Win32 UI, so give every host
# executable a no-dialog stub. On Linux the core already provides one and
# this target is not created.
if(WIN32)
    add_library(imfw-host-settings-stub STATIC settings_ui_stub.cpp)
    target_include_directories(imfw-host-settings-stub PUBLIC
        "${PROJECT_SOURCE_DIR}/framework/include"
        "${PROJECT_SOURCE_DIR}/pinyin/include")
    target_compile_features(imfw-host-settings-stub PUBLIC cxx_std_17)
    get_property(_host_test_targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
    foreach(_target IN LISTS _host_test_targets)
        if(_target MATCHES "^rospinyin-")
            target_link_libraries(${_target} PRIVATE imfw-host-settings-stub)
        endif()
    endforeach()
endif()

# X3-b (P1): per-session UI context isolation. Win32-only because it includes
# <windows.h> and links the real UI layer (so it must not exist on the Linux CI,
# which runs the rest of the suite). Deliberately added AFTER the host-settings
# stub loop above: that loop walks a configure-time snapshot of the targets, and
# this one needs the real edit_settings() from the UI library, not the stub.
if(WIN32)
    add_executable(rospinyin-ui-context ui_context_test.cpp)
    target_link_libraries(rospinyin-ui-context PRIVATE imfw-win32-ui)
    add_test(NAME ui-context COMMAND rospinyin-ui-context)
endif()

# T6 (LiberNT): dual-frontend mutex decision table (IMM32 vs TSF/TIP on the
# single 00000804 layout). Pure logic from tools/install-rospinyin/
# install_mutex.hpp, so it runs on the Linux host suite too -- the COM-based
# hosts themselves cannot be instantiated there, and their session isolation
# and residue freedom are pinned live on LiberNT (T2 evidence).
add_executable(rospinyin-tsf-host tsf_host_test.cpp)
target_include_directories(rospinyin-tsf-host PRIVATE
    "${PROJECT_SOURCE_DIR}/tools/install-rospinyin")
add_test(NAME tsf-host COMMAND rospinyin-tsf-host)

# U1/M6-F2: U-mode component-pinyin index, state machine and M5 isolation.
# The generated dat lives in m0/share/ (git-excluded build output); the test
# checks size+SHA-256 guard and real probes when that file is present.
add_executable(rospinyin-umode umode_test.cpp)
target_link_libraries(rospinyin-umode PRIVATE rospinyin-engine)
target_compile_definitions(rospinyin-umode PRIVATE
    ROSPINYIN_U_MODE_DAT_PATH="${PROJECT_SOURCE_DIR}/m0/share/rospinyin-umode.dat")
if(TARGET imfw-host-settings-stub)
    target_link_libraries(rospinyin-umode PRIVATE imfw-host-settings-stub)
endif()
add_test(NAME umode COMMAND rospinyin-umode)
