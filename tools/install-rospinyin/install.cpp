// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// install-rospinyin.exe — WBS 2.3.2, rewritten from scratch against the M0
// red lines. The reference installer wrote every registry key in one shot
// and preloaded the IME; on ReactOS 0.4.16 that produced STOP 0x000000F4.
//
// RED LINE (M0): this tool NEVER writes HKCU\Keyboard Layout\<preload list>
// and NEVER makes RosPinyin the default layout. It only appends a selectable
// keyboard layout. tools/check_m1.py enforces this by scanning this file
// with comments stripped.
//
// RED LINE (M0): registration is split into steps so a single key at a time
// can be added and reboot-verified on ReactOS:
//   /step1  copy rospinyin.ime + rospinyin.dat into system32   (no registration)
//           P2: also installs the bundled soft-keyboard font (ROSESYM.TTF)
//   /step2  ImmInstallIMEW -> dynamic HKL, save it    (system writes its key)
//           P2: closes an already-loaded RosPinyin layout first (M4 §9.1,
//           automated -- no reboot needed)
//   /step3  write "Layout Text"                      (one value)
//   /step4  write "Layout Display Name"              (one value)
//   /step5  create the start-menu settings shortcut  (M6, no registry write)
//   /settings  open the IME settings dialog via ImeConfigure
//   /i      run step1..step5 in sequence (Windows reference machine ONLY)
//   /status print the recorded HKL, payload state and optional Droid font state
//   /u      uninstall (removes our own keys and files; leaves other layouts)
//   /fontinstall <DROID.TTF>  optional: install the nightly fallback font pack
//   /fontinstall <dir>        optional: install the WenJin 3-plane pack (P10)
//
// WBS 2.3.1 / D3: the HKL is whatever ImmInstallIMEW returns; 0xE0100804 is
// only a troubleshooting hint, never a hardcoded value.
//
// M2 update (P1-1): the payload is TWO files. rospinyin.dat is the code
// table the .ime maps at first key; an .ime without it shows an empty
// candidate window, and the old installer silently produced exactly that.
// Both files are copied, size-verified, and — because a running IME (or the
// shell's preload) keeps the image section mapped, which makes an in-place
// overwrite fail with ERROR_SHARING_VIOLATION — renamed aside and replaced.
//
// M4 update (2026-11-26): the payload is THREE files. rospinyin-lexicon.dat
// carries the word list; without it the IME loads but produces no phrases.
// All three are copied, size- and SHA-256-verified, and removed on /u.
//
// R3 update (2026-12-14): LiberNT does not reach an .ime through a layout
// (ROUTE.md §1-A), so the same repository now ships a second frontend,
// rospinyin-tip.dll, over the same engine and data. /tsf installs that package
// and /tsfu removes it. The two packages are mutually exclusive: one 0804 with
// both an IMM layout and a TIP profile makes the selection ambiguous, which is
// the R3 gate. /tsf never touches the default layout; /tsfdefault is the
// explicit "make Simplified Chinese the default" branch the owner approved as
// option 3 (ROUTE.md §9.3) and it backs up the old list before writing.

#include <windows.h>
#include <imm.h>
#include "droid_font.hpp"
#include "tip_guids.hpp"
// P10: the WenJin three-plane pack. Same shape as droid_font.hpp (OS-free
// table + pure decisions); a separate header because the two packs follow
// different ownership rules (see its file comment).
#include "wenjin_font.hpp"
// M4: SHA-256 for the install-time word-list check. payload_blob.hpp holds
// only the algorithm (no embedded payload bytes) so including it cannot bloat
// this CLI with the 27 MB generated macro. lexicon_guard.hpp is the single
// source of the pinned size/hash shared with the IME loader and CI.
#include "payload_blob.hpp"
// DEF-011 / R3: RoseSymbol cleanup needs metadata only, while /tsf now
// installs the bundled soft-keyboard font (the LiberNT TIP has no GUI shell
// in front of it to do that). Both headers stay header-only.
#include "rose_symbol_cleanup.hpp"
#include "rose_symbol_install.hpp"
// P2: probe and close an already-loaded RosPinyin layout before /step2
// (automated M4 §9.1 -- see the header comment for the win32k rationale).
#include "ime_prep.hpp"
#include "install_mutex.hpp"
#include <rospinyin/lexicon_guard.hpp>
#include <rospinyin/umode_guard.hpp>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

namespace {

constexpr wchar_t kImeFileName[]     = L"rospinyin.ime";
constexpr wchar_t kDatFileName[]     = L"rospinyin.dat";
constexpr wchar_t kLexiconFileName[] = L"rospinyin-lexicon.dat";
// P1: the U-mode component index. Same name as gui.cpp's kUmodeFileName and
// the file load_umode_index() reads from %SystemRoot%\System32.
constexpr wchar_t kUmodeFileName[]   = L"rospinyin-umode.dat";
constexpr wchar_t kLayoutText[]      = L"中文(简体) - RosPinyin";
constexpr wchar_t kKeyboardLayouts[] =
    L"SYSTEM\\CurrentControlSet\\Control\\Keyboard Layouts";
constexpr wchar_t kRegInstall[]      = L"SOFTWARE\\RosPinyin\\Install";
constexpr wchar_t kRegHklValue[]     = L"HKL";
constexpr wchar_t kLayoutDisplayName[] =
    L"@%SystemRoot%\\system32\\rospinyin.ime,-1024";

// R3: the TIP package. Same dat/lexicon names as the IMM package (one engine,
// one data format), plus the text-service DLL (tip_guids.hpp owns that name
// and the frozen identifiers).
// Per-user bookkeeping for the TIP branch only. Separate from kRegInstall:
// /u (the IMM uninstall) deletes that key wholesale, and it must never be able
// to take the TIP's Preload backup with it.
constexpr wchar_t kTipStateKey[] = L"SOFTWARE\\RosPinyin\\Tip";
constexpr wchar_t kPreloadKey[] = L"Keyboard Layout\\Preload";
constexpr wchar_t kPreloadBackupValue[] = L"PreloadBackup";
constexpr wchar_t kPreloadWrittenValue[] = L"PreloadWritten";
// The TSF layout id for Simplified Chinese, as stored in Preload ("00000804").
constexpr wchar_t kChineseLayoutId[] = L"00000804";
// LiberNT ships NO 00000804 keyboard layout at all -- its Keyboard Layouts key
// holds only the western and central-european ones (measured 2026-12-14). A
// clean machine therefore has no name to show for the TIP's language, and
// nothing for the shell to resolve when the language is selected. /tsf creates
// the minimal key when it is missing; /tsfu removes it again only when it was
// ours (kLayoutKeyCreatedValue), exactly like the optional font pack.
constexpr wchar_t kChineseLayoutKey[] =
    L"SYSTEM\\CurrentControlSet\\Control\\Keyboard Layouts\\00000804";
constexpr wchar_t kLayoutKeyCreatedValue[] = L"LayoutKeyCreated";
constexpr wchar_t kBaseLayoutFile[] = L"kbdus.dll";
// TSF registration lives under the merged HKCR view, never SOFTWARE\Classes
// (that prefix would create a nested, invisible key -- ROUTE.md §12).
constexpr wchar_t kTipClsidKey[] =
    L"CLSID\\{A45DA680-5DA9-4F56-BAB7-9477DCDB62A6}";

// Exit codes are part of the contract with m0/vm/*.sh: 0 = done, 2 = the
// payload could not be placed (reboot required), 3 = registry, 4 = the
// installed copy does not match the source (partial write).
enum : int {
    kOk = 0,
    kBadArgs = 64,
    kIoError = 1,
    kNeedsReboot = 2,
    kRegError = 3,
    kVerifyFailed = 4,
};

// R3: defined with the rest of the TIP branch further down; step1 needs only
// these two predicates for the mutual-exclusion gate.
bool tip_dll_present();
bool tip_registered();
void report_tip();

void log_error(const wchar_t* what, DWORD error) {
    std::fwprintf(stderr, L"[error] %ls (GetLastError=%lu)\n", what,
                  static_cast<unsigned long>(error));
}

bool system_path(const wchar_t* name, wchar_t* out, std::size_t cch) {
    UINT n = GetSystemDirectoryW(out, static_cast<UINT>(cch));
    if (n == 0 || n >= cch) {
        return false;
    }
    if (std::wcslen(out) + 1 + std::wcslen(name) >= cch) {
        return false;
    }
    std::wcscat(out, L"\\");
    std::wcscat(out, name);
    return true;
}

bool source_path(const wchar_t* name, wchar_t* out, std::size_t cch) {
    wchar_t exe[MAX_PATH]{};
    if (GetModuleFileNameW(nullptr, exe, MAX_PATH) == 0) {
        return false;
    }
    wchar_t* slash = std::wcsrchr(exe, L'\\');
    if (!slash) {
        return false;
    }
    slash[1] = L'\0';
    if (std::wcslen(exe) + std::wcslen(name) >= cch) {
        return false;
    }
    std::wcscpy(out, exe);
    std::wcscat(out, name);
    return true;
}

bool file_size(const wchar_t* path, unsigned long long* out) {
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (!GetFileAttributesExW(path, GetFileExInfoStandard, &data)) {
        return false;
    }
    *out = (static_cast<unsigned long long>(data.nFileSizeHigh) << 32) |
           data.nFileSizeLow;
    return true;
}

// A loaded .ime / mapped .dat cannot be overwritten in place: the section is
// still mapped by every process that has the IME selected, so CopyFileW
// returns ERROR_SHARING_VIOLATION (32) or ERROR_ACCESS_DENIED (5).
// What Windows does allow is moving the *name*: the mapped image keeps the
// old file alive, and the new copy takes the freed name. The stale file is
// left as <name>.old and removed on the next install or by /u.
bool move_aside(const wchar_t* dst) {
    wchar_t old[MAX_PATH]{};
    if (std::wcslen(dst) + 5 >= MAX_PATH) return false;
    std::wcscpy(old, dst);
    std::wcscat(old, L".old");
    DeleteFileW(old);  // best effort: an older .old may still be present
    return MoveFileExW(dst, old, MOVEFILE_REPLACE_EXISTING) != 0;
}

int copy_one(const wchar_t* name) {
    wchar_t src[MAX_PATH]{}, dst[MAX_PATH]{};
    if (!source_path(name, src, MAX_PATH)) {
        log_error(L"cannot resolve the source path", GetLastError());
        return kIoError;
    }
    if (!system_path(name, dst, MAX_PATH)) {
        log_error(L"cannot resolve the system path", GetLastError());
        return kIoError;
    }
    if (GetFileAttributesW(src) == INVALID_FILE_ATTRIBUTES) {
        std::fwprintf(stderr,
                      L"[error] %ls is missing next to this exe.\n"
                      L"        Build it first: cmake --build build-win-trace\n",
                      name);
        return kIoError;
    }

    if (CopyFileW(src, dst, FALSE)) {
        std::fwprintf(stdout, L"[step1] copied %ls\n", dst);
        return kOk;
    }

    const DWORD error = GetLastError();
    if (error != ERROR_SHARING_VIOLATION && error != ERROR_ACCESS_DENIED) {
        log_error(L"CopyFileW failed", error);
        return kIoError;
    }

    // In use: rename aside and retry once.
    if (!move_aside(dst)) {
        std::fwprintf(stderr,
                      L"[error] %ls is in use and cannot be renamed aside "
                      L"(err=%lu).\n"
                      L"        Reboot ReactOS, then run /step1 again.\n",
                      dst, static_cast<unsigned long>(GetLastError()));
        return kNeedsReboot;
    }
    if (!CopyFileW(src, dst, FALSE)) {
        log_error(L"CopyFileW after renaming the old file aside",
                  GetLastError());
        return kNeedsReboot;
    }
    std::fwprintf(stdout,
                  L"[step1] copied %ls (old file kept as %ls.old; the running "
                  L"IME still uses it until reboot)\n",
                  dst, dst);
    return kOk;
}

// M4: read a file into memory and return its SHA-256 as lowercase hex.
// Used for the install-time double check (source hash == installed hash ==
// pinned constant). A short read is a hard error, never a partial digest.
bool file_sha256(const wchar_t* path, std::string* out) {
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    const DWORD size = GetFileSize(file, nullptr);
    if (size == 0 || size == INVALID_FILE_SIZE) {
        CloseHandle(file);
        return false;
    }
    std::vector<std::uint8_t> bytes(size);
    DWORD read = 0;
    const BOOL ok = ReadFile(file, bytes.data(), size, &read, nullptr);
    CloseHandle(file);
    if (!ok || read != size) return false;
    *out = rospinyin::installer::sha256_hex(bytes.data(), bytes.size());
    return true;
}

int step1_copy_payload() {
    // R3: one 0804 cannot carry both an IMM layout and a TIP profile. This
    // check lives on the IMM side too, so a machine that already has the TIP
    // cannot be turned into the ambiguous state by /step1.
    // R3 decision table (host-pinned by tests/tsf_host_test.cpp): the state
    // is sampled here, the refusal lives in install_mutex.hpp.
    const rospinyin::installer::PackageState tip_state{false,
                                          tip_registered() || tip_dll_present()};
    if (!rospinyin::installer::should_install_imm(tip_state)) {
        std::fwprintf(stderr,
                      L"[error] the LiberNT TIP (rospinyin-tip.dll) is "
                      L"installed.\n"
                      L"        Run /tsfu first: the IMM and TIP packages are "
                      L"mutually exclusive.\n");
        return kRegError;
    }
    const int ime = copy_one(kImeFileName);
    if (ime != kOk) return ime;
    const int dat = copy_one(kDatFileName);
    if (dat != kOk) return dat;
    // M4: the word list is mandatory; a missing or unreadable source is a
    // hard install failure, never a "single-character-only" half install.
    const int lex = copy_one(kLexiconFileName);
    if (lex != kOk) return lex;
    // P1: so is the U-mode component index — a missing/unreadable source is
    // a hard failure instead of an install that silently has no U-mode data.
    const int umode = copy_one(kUmodeFileName);
    if (umode != kOk) return umode;

    // Size check: a truncated copy (disk full, killed process) is worse than
    // a failed one because the IME then loads and misparses the table.
    for (const wchar_t* name :
         {kImeFileName, kDatFileName, kLexiconFileName, kUmodeFileName}) {
        wchar_t src[MAX_PATH]{}, dst[MAX_PATH]{};
        unsigned long long a = 0, b = 0;
        if (!source_path(name, src, MAX_PATH) ||
            !system_path(name, dst, MAX_PATH) ||
            !file_size(src, &a) || !file_size(dst, &b)) {
            log_error(L"cannot stat the copied file", GetLastError());
            return kVerifyFailed;
        }
        if (a != b) {
            std::fwprintf(stderr,
                          L"[error] %ls: source %lu bytes, installed %lu "
                          L"bytes\n",
                          name, static_cast<unsigned long>(a),
                          static_cast<unsigned long>(b));
            return kVerifyFailed;
        }
        // M4: the word list must additionally match the pinned SHA-256 that
        // lexicon_guard uses at runtime. ime/dat are versioned independently
        // and are only checked source==installed.
        std::string src_sha, dst_sha;
        if (!file_sha256(src, &src_sha) || !file_sha256(dst, &dst_sha)) {
            log_error(L"cannot hash the copied file", GetLastError());
            return kVerifyFailed;
        }
        if (src_sha != dst_sha) {
            std::fwprintf(stderr,
                          L"[error] %ls: source/installed SHA-256 differ\n"
                          L"        src=%hs\n        dst=%hs\n",
                          name, src_sha.c_str(), dst_sha.c_str());
            return kVerifyFailed;
        }
        if (name == kLexiconFileName) {
            const char* pinned =
                rospinyin::lexicon::kPolicy.expected_sha256;
            if (a != rospinyin::lexicon::kPolicy.expected_size ||
                src_sha != pinned) {
                std::fwprintf(stderr,
                              L"[error] word list hash mismatch: got %hs, "
                              L"expected %hs (size %lu)\n",
                              src_sha.c_str(), pinned,
                              static_cast<unsigned long>(a));
                return kVerifyFailed;
            }
            std::fwprintf(stdout,
                          L"[step1] %ls verified (%lu bytes, SHA-256 OK)\n",
                          name, static_cast<unsigned long>(a));
            continue;
        }
        // P1: the U-mode index is pinned the same way against the size/SHA-256
        // shared with the IME's lazy loader (umode_guard.hpp).
        if (name == kUmodeFileName) {
            if (a != rospinyin::umode::kUmodeSize ||
                src_sha != rospinyin::umode::kUmodeSha256) {
                std::fwprintf(stderr,
                              L"[error] U-mode index hash mismatch: got %hs, "
                              L"expected %hs (size %lu)\n",
                              src_sha.c_str(),
                              rospinyin::umode::kUmodeSha256,
                              static_cast<unsigned long>(a));
                return kVerifyFailed;
            }
            std::fwprintf(stdout,
                          L"[step1] %ls verified (%lu bytes, SHA-256 OK)\n",
                          name, static_cast<unsigned long>(a));
            continue;
        }
        std::fwprintf(stdout, L"[step1] %ls verified (%lu bytes)\n", name,
                      static_cast<unsigned long>(a));
    }

    // P2: ship the soft-keyboard font with the payload batch. The bundled
    // RoseSymbol faces are what the on-screen keyboard renders its 1168 key
    // labels with; a CLI install that skipped them produced a blank soft
    // keyboard after an uninstall/reinstall cycle (owner report 2027-01-01).
    // Only a pre-existing System font is left untouched; a failed install is
    // a hard failure, same tier as a payload verification failure.
    {
        namespace rose = rospinyin::shared::rose;
        if (rose::state(rose::kPinyinInstallKey) ==
            imfw::rose_symbol::FontState::System) {
            std::fwprintf(stdout,
                          L"[step1] RoseSymbol soft-keyboard font already "
                          L"present; left untouched\n");
        } else {
            std::wstring rose_detail;
            if (!rose::install(rose::kPinyinInstallKey, &rose_detail)) {
                std::fwprintf(stderr,
                              L"[error] bundled RoseSymbol soft-keyboard "
                              L"font install failed: %ls\n",
                              rose_detail.empty() ? L"unknown error"
                                                  : rose_detail.c_str());
                return kVerifyFailed;
            }
            std::fwprintf(stdout,
                          L"[step1] bundled RoseSymbol soft-keyboard font "
                          L"installed (ROSESYM.TTF); reboot to render key "
                          L"faces\n");
        }
    }
    return kOk;
}

unsigned hkl_to_uint(HKL hkl) {
    return static_cast<unsigned>(reinterpret_cast<std::uintptr_t>(hkl));
}

HKL uint_to_hkl(unsigned value) {
    return reinterpret_cast<HKL>(static_cast<std::uintptr_t>(value));
}

bool save_hkl(HKL hkl) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kRegInstall, 0, nullptr, 0,
                        KEY_WRITE, nullptr, &key, nullptr) != ERROR_SUCCESS) {
        return false;
    }
    wchar_t text[16]{};
    std::swprintf(text, 16, L"%08X", hkl_to_uint(hkl));
    const DWORD cb = static_cast<DWORD>(
        (std::wcslen(text) + 1) * sizeof(wchar_t));
    const LSTATUS st = RegSetValueExW(key, kRegHklValue, 0, REG_SZ,
                                      reinterpret_cast<const BYTE*>(text), cb);
    RegCloseKey(key);
    return st == ERROR_SUCCESS;
}

bool load_hkl(HKL* out) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRegInstall, 0, KEY_READ, &key) !=
        ERROR_SUCCESS) {
        return false;
    }
    wchar_t text[16]{};
    DWORD cb = sizeof(text);
    DWORD type = 0;
    const LSTATUS st = RegQueryValueExW(key, kRegHklValue, nullptr, &type,
                                        reinterpret_cast<BYTE*>(text), &cb);
    RegCloseKey(key);
    if (st != ERROR_SUCCESS || type != REG_SZ) {
        return false;
    }
    text[15] = L'\0';
    *out = uint_to_hkl(static_cast<unsigned>(std::wcstoul(text, nullptr, 16)));
    return true;
}

bool open_layout_key(HKEY* out) {
    HKL hkl = nullptr;
    if (!load_hkl(&hkl) || !hkl) {
        return false;
    }
    wchar_t sub[MAX_PATH]{};
    std::swprintf(sub, MAX_PATH, L"%ls\\%08X", kKeyboardLayouts,
                  hkl_to_uint(hkl));
    return RegOpenKeyExW(HKEY_LOCAL_MACHINE, sub, 0, KEY_WRITE, out) ==
           ERROR_SUCCESS;
}

bool write_value(HKEY key, const wchar_t* name, const wchar_t* value,
                 DWORD type) {
    const DWORD cb = static_cast<DWORD>(
        (std::wcslen(value) + 1) * sizeof(wchar_t));
    return RegSetValueExW(key, name, 0, type,
                          reinterpret_cast<const BYTE*>(value), cb) ==
           ERROR_SUCCESS;
}

int step1_copy_file() { return step1_copy_payload(); }

int step2_install_layout() {
    // P2: an already-loaded RosPinyin layout makes ImmInstallIMEW fail with
    // error 3 -- its internal UnloadKeyboardLayout is refused exactly when
    // our layout is the session base layout (win32k kbdlayout.c, one guard;
    // verified on the 0.4.16-release tag). Close it first: activate+reorder
    // a plain English layout (moves the base aside), then unload ours. This
    // automates the M4 §9.1 manual dance and needs no reboot. The GUI
    // installer runs /step2 through the embedded CLI, so this hook covers
    // both entry points.
    {
        HKL loaded = nullptr;
        if (rospinyin::installer::find_layout_by_ime_file(
                    kImeFileName, &loaded)) {
            unsigned was = 0;
            if (!rospinyin::installer::rose_layout_close(loaded, &was)) {
                std::fwprintf(stderr,
                              L"[error] RosPinyin is loaded as keyboard "
                              L"layout %08X and could not be unloaded.\n"
                              L"        Switch to the English keyboard, "
                              L"reboot, and run /step2 again "
                              L"(M4 GUEST-VERIFY-STEPS §9.1).\n",
                              was);
                return kRegError;
            }
            std::fwprintf(stdout,
                          L"[prep] existing RosPinyin layout unloaded "
                          L"(was %08X)\n", was);
        }
    }
    wchar_t dst[MAX_PATH]{};
    if (!system_path(kImeFileName, dst, MAX_PATH)) {
        return kIoError;
    }
    const HKL hkl = ImmInstallIMEW(dst, kLayoutText);
    if (!hkl) {
        log_error(L"ImmInstallIMEW failed", GetLastError());
        return kRegError;
    }
    if (!save_hkl(hkl)) {
        log_error(L"cannot record the returned HKL", GetLastError());
        return kRegError;
    }
    std::fwprintf(stdout, L"[step2] ImmInstallIMEW returned HKL=%08X\n",
                  hkl_to_uint(hkl));
    return kOk;
}

int step3_layout_text() {
    HKEY key = nullptr;
    if (!open_layout_key(&key)) {
        log_error(L"cannot open our Keyboard Layouts key (run /step2 first)",
                  GetLastError());
        return kRegError;
    }
    const bool ok = write_value(key, L"Layout Text", kLayoutText, REG_SZ);
    RegCloseKey(key);
    if (!ok) {
        log_error(L"cannot write Layout Text", GetLastError());
        return kRegError;
    }
    std::fwprintf(stdout, L"[step3] wrote Layout Text\n");
    return kOk;
}

int step4_display_name() {
    HKEY key = nullptr;
    if (!open_layout_key(&key)) {
        log_error(L"cannot open our Keyboard Layouts key (run /step2 first)",
                  GetLastError());
        return kRegError;
    }
    const bool ok = write_value(key, L"Layout Display Name",
                                kLayoutDisplayName, REG_EXPAND_SZ);
    RegCloseKey(key);
    if (!ok) {
        log_error(L"cannot write Layout Display Name", GetLastError());
        return kRegError;
    }
    std::fwprintf(stdout, L"[step4] wrote Layout Display Name\n");
    return kOk;
}

void report_payload(const wchar_t* name) {
    wchar_t dst[MAX_PATH]{}, old[MAX_PATH]{};
    if (!system_path(name, dst, MAX_PATH)) {
        std::fwprintf(stdout, L"%-14ls : <path error>\n", name);
        return;
    }
    unsigned long long size = 0;
    if (file_size(dst, &size)) {
        // %lu, not %llu: this exe links msvcrt.dll (not MinGW's ANSI stdio),
        // and the "ll" length modifier is not portable across msvcrt builds.
        // A payload is never anywhere near 4 GiB, so the cast is lossless.
        std::fwprintf(stdout, L"%-14ls : present (%lu bytes)\n", name,
                      static_cast<unsigned long>(size));
    } else {
        std::fwprintf(stdout, L"%-14ls : MISSING\n", name);
    }
    std::wcscpy(old, dst);
    std::wcscat(old, L".old");
    if (GetFileAttributesW(old) != INVALID_FILE_ATTRIBUTES) {
        std::fwprintf(stdout,
                      L"stale payload  : %ls exists -> the running IME still "
                      L"uses it; reboot, then rerun /step1 to clean up\n",
                      old);
    }
}

// --- Optional Droid font pack (nightly 0.4.17-dev only) -----------------
// The font lives in %SystemRoot%\Fonts, not system32. A stable 0.4.16 guest
// already has it and must keep it: we only claim ownership after the user
// installs the separate package through /fontinstall.

bool droid_font_path(wchar_t* out, std::size_t cch) {
    UINT n = GetWindowsDirectoryW(out, static_cast<UINT>(cch));
    if (n == 0 || n >= cch) return false;
    static constexpr wchar_t suffix[] = L"\\Fonts\\";
    if (std::wcslen(out) + std::wcslen(suffix) +
            std::wcslen(rospinyin::installer::kDroidFontFile) >= cch) {
        return false;
    }
    std::wcscat(out, suffix);
    std::wcscat(out, rospinyin::installer::kDroidFontFile);
    return true;
}

bool droid_owned() {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRegInstall, 0, KEY_READ, &key) !=
        ERROR_SUCCESS) {
        return false;
    }
    DWORD value = 0, type = 0, size = sizeof(value);
    const bool owned =
        RegQueryValueExW(key, rospinyin::installer::kDroidOwnedValue, nullptr,
                         &type, reinterpret_cast<BYTE*>(&value), &size) ==
            ERROR_SUCCESS &&
        type == REG_DWORD && value == 1;
    RegCloseKey(key);
    return owned;
}

bool droid_registered() {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, rospinyin::installer::kFontsKey, 0,
                      KEY_READ, &key) != ERROR_SUCCESS) {
        return false;
    }
    wchar_t value[MAX_PATH]{};
    DWORD size = sizeof(value), type = 0;
    const bool registered =
        RegQueryValueExW(key, rospinyin::installer::kDroidFontValue, nullptr,
                         &type, reinterpret_cast<BYTE*>(value), &size) ==
        ERROR_SUCCESS;
    RegCloseKey(key);
    return registered;
}

rospinyin::installer::DroidFontState droid_state() {
    wchar_t path[MAX_PATH]{};
    if (!droid_font_path(path, MAX_PATH)) {
        return rospinyin::installer::DroidFontState::Missing;
    }
    if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) {
        return rospinyin::installer::DroidFontState::Missing;
    }
    return droid_owned() ? rospinyin::installer::DroidFontState::Owned
                         : rospinyin::installer::DroidFontState::System;
}

// --- Optional WenJin 3-plane font pack (P10) ------------------------------
// Three files, ALL-OR-NOTHING (S0 judge 2): every plane is verified before a
// single byte is written, so a bad pack cannot leave the guest half-covered --
// partial coverage renders some codepoints and tofu for the rest, which is
// worse than no pack at all.
//
// Ownership is a per-plane bitmask, not one flag (S0 Q4=A): a plane the user
// installed themselves has no bit and survives /u untouched, exactly like a
// system-owned DROID.TTF does.

bool wenjin_font_path(unsigned plane, wchar_t* out, std::size_t cch) {
    namespace font = rospinyin::installer;
    if (plane >= font::kWenjinPlaneCount) return false;
    UINT n = GetWindowsDirectoryW(out, static_cast<UINT>(cch));
    if (n == 0 || n >= cch) return false;
    static constexpr wchar_t suffix[] = L"\\Fonts\\";
    const wchar_t* file = font::kWenjinPlanes[plane].file;
    if (std::wcslen(out) + std::wcslen(suffix) + std::wcslen(file) >= cch) {
        return false;
    }
    std::wcscat(out, suffix);
    std::wcscat(out, file);
    return true;
}

unsigned wenjin_present_mask() {
    namespace font = rospinyin::installer;
    unsigned mask = 0;
    for (unsigned i = 0; i < font::kWenjinPlaneCount; ++i) {
        wchar_t path[MAX_PATH]{};
        if (!wenjin_font_path(i, path, MAX_PATH)) continue;
        if (GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES) {
            mask |= font::wenjin_bit(i);
        }
    }
    return mask;
}

unsigned wenjin_registered_mask() {
    namespace font = rospinyin::installer;
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, font::kFontsKey, 0, KEY_READ,
                      &key) != ERROR_SUCCESS) {
        return 0;
    }
    unsigned mask = 0;
    for (unsigned i = 0; i < font::kWenjinPlaneCount; ++i) {
        const std::wstring name = font::wenjin_reg_value_name(i);
        wchar_t value[MAX_PATH]{};
        DWORD size = sizeof(value), type = 0;
        if (RegQueryValueExW(key, name.c_str(), nullptr, &type,
                             reinterpret_cast<BYTE*>(value), &size) ==
            ERROR_SUCCESS) {
            mask |= font::wenjin_bit(i);
        }
    }
    RegCloseKey(key);
    return mask;
}

// Sample BEFORE the HKCU install key is deleted -- same trap DEF-011 hit with
// RoseSymbol: the marker lives inside the key /u removes first.
unsigned wenjin_owned_mask() {
    namespace font = rospinyin::installer;
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRegInstall, 0, KEY_READ, &key) !=
        ERROR_SUCCESS) {
        return 0;
    }
    DWORD value = 0, type = 0, size = sizeof(value);
    const bool ok =
        RegQueryValueExW(key, font::kWenjinOwnedValue, nullptr, &type,
                         reinterpret_cast<BYTE*>(&value), &size) ==
            ERROR_SUCCESS &&
        type == REG_DWORD;
    RegCloseKey(key);
    return ok ? (value & font::kWenjinAllMask) : 0;
}

bool wenjin_mark_owned(unsigned planes) {
    namespace font = rospinyin::installer;
    HKEY own = nullptr;
    LSTATUS st = RegCreateKeyExW(HKEY_CURRENT_USER, kRegInstall, 0, nullptr,
                                 REG_OPTION_NON_VOLATILE, KEY_READ | KEY_WRITE,
                                 nullptr, &own, nullptr);
    if (st != ERROR_SUCCESS) return false;
    DWORD existing = 0, type = 0, size = sizeof(existing);
    if (RegQueryValueExW(own, font::kWenjinOwnedValue, nullptr, &type,
                         reinterpret_cast<BYTE*>(&existing), &size) !=
            ERROR_SUCCESS ||
        type != REG_DWORD) {
        existing = 0;
    }
    const DWORD merged = (existing & font::kWenjinAllMask) |
                         (planes & font::kWenjinAllMask);
    st = RegSetValueExW(own, font::kWenjinOwnedValue, 0, REG_DWORD,
                        reinterpret_cast<const BYTE*>(&merged),
                        sizeof(merged));
    RegCloseKey(own);
    return st == ERROR_SUCCESS;
}

// Q3=A: full SHA-256 once, at install time only. /status never hashes -- the
// GUI asks for /status repeatedly and 58 MB of I/O per query is not a status
// line, it is a stall.
// One plane: readable, exact size, exact SHA-256. Named failure output is the
// point -- "3/3 缺一不可" is useless without saying which one.
bool wenjin_source_ok(const wchar_t* path, unsigned plane,
                      unsigned long long* size_out) {
    namespace font = rospinyin::installer;
    const font::WenjinPlane& ref = font::kWenjinPlanes[plane];
    unsigned long long size = 0;
    if (!file_size(path, &size)) {
        std::fwprintf(stderr,
                      L"[error] WenJin %ls not found: %ls\n", ref.tag, path);
        return false;
    }
    if (size != ref.size) {
        std::fwprintf(stderr,
                      L"[error] WenJin %ls size mismatch: got %llu, "
                      L"expected %llu; refusing to install\n",
                      ref.tag, size, ref.size);
        return false;
    }
    std::string sha;
    if (!file_sha256(path, &sha) || sha != ref.sha256) {
        std::fwprintf(stderr,
                      L"[error] WenJin %ls SHA-256 mismatch; "
                      L"refusing to install\n",
                      ref.tag);
        return false;
    }
    if (size_out) *size_out = size;
    return true;
}

int font_install_wenjin(const wchar_t* dir) {
    namespace font = rospinyin::installer;
    unsigned long long sizes[3]{};
    // Pass 1: verify the whole pack. Nothing is written until all three pass.
    for (unsigned i = 0; i < font::kWenjinPlaneCount; ++i) {
        std::wstring path = dir;
        path += L"\\";
        path += font::kWenjinPlanes[i].file;
        if (path.size() >= MAX_PATH ||
            !wenjin_source_ok(path.c_str(), i, &sizes[i])) {
            return kVerifyFailed;
        }
    }
    // Pass 2: copy + register, per plane. A copy failure here is an I/O error
    // on a verified pack -- reported, and what did land is recorded as owned
    // so /u can still clean it up.
    unsigned written = 0;
    for (unsigned i = 0; i < font::kWenjinPlaneCount; ++i) {
        const font::WenjinPlane& plane = font::kWenjinPlanes[i];
        std::wstring path = dir;
        path += L"\\";
        path += plane.file;
        wchar_t dst[MAX_PATH]{};
        if (!wenjin_font_path(i, dst, MAX_PATH)) {
            log_error(L"cannot resolve the Fonts directory", GetLastError());
            return kIoError;
        }
        if (!CopyFileW(path.c_str(), dst, FALSE)) {
            log_error(L"cannot copy a WenJin plane into the Fonts directory",
                      GetLastError());
            if (written) wenjin_mark_owned(written);
            return kIoError;
        }
        HKEY fonts = nullptr;
        LSTATUS st = RegOpenKeyExW(HKEY_LOCAL_MACHINE, font::kFontsKey, 0,
                                   KEY_WRITE, &fonts);
        if (st != ERROR_SUCCESS) {
            st = RegCreateKeyExW(HKEY_LOCAL_MACHINE, font::kFontsKey, 0,
                                 nullptr, REG_OPTION_NON_VOLATILE, KEY_WRITE,
                                 nullptr, &fonts, nullptr);
        }
        if (st != ERROR_SUCCESS) {
            log_error(L"cannot open the Fonts registry key", st);
            if (written) wenjin_mark_owned(written);
            return kRegError;
        }
        const std::wstring name = font::wenjin_reg_value_name(i);
        st = RegSetValueExW(fonts, name.c_str(), 0, REG_SZ,
                            reinterpret_cast<const BYTE*>(dst),
                            static_cast<DWORD>((std::wcslen(dst) + 1) *
                                               sizeof(wchar_t)));
        RegCloseKey(fonts);
        if (st != ERROR_SUCCESS) {
            log_error(L"cannot register a WenJin plane", st);
            if (written) wenjin_mark_owned(written);
            return kRegError;
        }
        written |= font::wenjin_bit(i);
        std::fwprintf(stdout, L"[fontinstall] WenJin %ls copied (%llu B)\n",
                      plane.tag, sizes[i]);
    }
    if (!wenjin_mark_owned(written)) {
        log_error(L"cannot record WenJin font-pack ownership", GetLastError());
        return kRegError;
    }
    std::fwprintf(stdout,
                  L"[fontinstall] installed WenJin font pack 3/3; "
                  L"reboot to render extended-plane glyphs in [全] mode\n");
    return kOk;
}

// --- FontLink: let the UI face fall back to DROID.TTF ---------------------
// Nightly ships the font file but no SystemLink entry, so Tahoma/Segoe UI
// never reaches it and Chinese renders as boxes even with the glyphs on disk
// (2026-12-14, found while taking R3 evidence). The write is additive: read
// each family's existing REG_MULTI_SZ, append our single "file,face" line only
// when absent, and write it back. A host that already chains other fallbacks
// keeps every line it had.
bool fontlink_read_family(HKEY key, const wchar_t* family,
                          std::vector<std::wstring>* lines, bool* existed) {
    lines->clear();
    *existed = false;
    DWORD type = 0;
    DWORD bytes = 0;
    LSTATUS st = RegQueryValueExW(key, family, nullptr, &type, nullptr, &bytes);
    if (st == ERROR_FILE_NOT_FOUND) {
        return true;  // absent is not an error: we start a new list
    }
    if (st != ERROR_SUCCESS) return false;
    if (type != REG_MULTI_SZ && type != REG_SZ) return false;
    *existed = true;
    if (bytes == 0) return true;
    // +2 guards against a value that came back without its trailing NUL.
    std::vector<wchar_t> buf(bytes / sizeof(wchar_t) + 2, L'\0');
    DWORD got = bytes;
    if (RegQueryValueExW(key, family, nullptr, &type,
                         reinterpret_cast<BYTE*>(buf.data()), &got) !=
        ERROR_SUCCESS) {
        return false;
    }
    for (std::size_t i = 0; i < buf.size();) {
        const std::size_t len = std::wcslen(buf.data() + i);
        if (len == 0) break;
        lines->push_back(std::wstring(buf.data() + i, len));
        i += len + 1;
    }
    return true;
}

// An empty list deletes the value: leaving a REG_MULTI_SZ of one NUL behind
// would make the family look configured while chaining nothing.
bool fontlink_write_family(HKEY key, const wchar_t* family,
                           const std::vector<std::wstring>& lines) {
    if (lines.empty()) {
        RegDeleteValueW(key, family);
        return true;
    }
    std::vector<wchar_t> buf;
    for (const std::wstring& line : lines) {
        buf.insert(buf.end(), line.begin(), line.end());
        buf.push_back(L'\0');
    }
    buf.push_back(L'\0');  // REG_MULTI_SZ terminator
    const DWORD bytes = static_cast<DWORD>(buf.size() * sizeof(wchar_t));
    return RegSetValueExW(key, family, 0, REG_MULTI_SZ,
                          reinterpret_cast<const BYTE*>(buf.data()),
                          bytes) == ERROR_SUCCESS;
}

bool fontlink_open(HKEY* out, REGSAM access) {
    LSTATUS st = RegOpenKeyExW(HKEY_LOCAL_MACHINE,
                               rospinyin::installer::kFontLinkKey, 0, access,
                               out);
    if (st != ERROR_SUCCESS) {
        st = RegCreateKeyExW(HKEY_LOCAL_MACHINE,
                             rospinyin::installer::kFontLinkKey, 0, nullptr,
                             REG_OPTION_NON_VOLATILE, access, nullptr, out,
                             nullptr);
    }
    return st == ERROR_SUCCESS;
}

// Families currently chaining our line. /status reports the count, and the
// zero case is the difference between "font installed" and "Chinese visible".
unsigned fontlink_linked() {
    namespace font = rospinyin::installer;
    HKEY key = nullptr;
    if (!fontlink_open(&key, KEY_READ)) return 0;
    unsigned linked = 0;
    for (std::size_t i = 0; i < font::kFontLinkFamilyCount; ++i) {
        std::vector<std::wstring> lines;
        bool existed = false;
        if (!fontlink_read_family(key, font::kFontLinkFamilies[i], &lines,
                                  &existed)) {
            continue;
        }
        if (std::find(lines.begin(), lines.end(), font::kDroidFontLinkLine) !=
            lines.end()) {
            ++linked;
        }
    }
    RegCloseKey(key);
    return linked;
}

int fontlink_apply() {
    namespace font = rospinyin::installer;
    wchar_t dst[MAX_PATH]{};
    if (!droid_font_path(dst, MAX_PATH) ||
        GetFileAttributesW(dst) == INVALID_FILE_ATTRIBUTES) {
        std::fwprintf(stderr,
                      L"[fontlink] DROID.TTF is not in the Fonts directory; "
                      L"no fallback written\n");
        return kIoError;
    }
    HKEY key = nullptr;
    if (!fontlink_open(&key, KEY_READ | KEY_WRITE)) {
        log_error(L"cannot open the FontLink SystemLink key", GetLastError());
        return kRegError;
    }
    unsigned linked = 0;
    for (std::size_t i = 0; i < font::kFontLinkFamilyCount; ++i) {
        const wchar_t* family = font::kFontLinkFamilies[i];
        std::vector<std::wstring> lines;
        bool existed = false;
        if (!fontlink_read_family(key, family, &lines, &existed)) continue;
        if (std::find(lines.begin(), lines.end(), font::kDroidFontLinkLine) ==
            lines.end()) {
            lines.emplace_back(font::kDroidFontLinkLine);
            if (!fontlink_write_family(key, family, lines)) continue;
        }
        ++linked;
    }
    RegCloseKey(key);
    if (linked == 0) {
        log_error(L"cannot write any FontLink SystemLink value", GetLastError());
        return kRegError;
    }
    std::fwprintf(stdout,
                  L"[fontlink] DROID.TTF chained for %u/%llu UI families; "
                  L"reboot to render Chinese\n",
                  linked,
                  static_cast<unsigned long long>(font::kFontLinkFamilyCount));
    return kOk;
}

// Only our own line is removed, whichever pack put the font on disk: a line
// pointing at DROID.TTF cannot predate this installer, and a system-shipped
// font that the host itself chained stays exactly as the host left it.
int fontlink_remove() {
    namespace font = rospinyin::installer;
    HKEY key = nullptr;
    if (!fontlink_open(&key, KEY_READ | KEY_WRITE)) return kOk;  // nothing to do
    unsigned cleaned = 0;
    for (std::size_t i = 0; i < font::kFontLinkFamilyCount; ++i) {
        const wchar_t* family = font::kFontLinkFamilies[i];
        std::vector<std::wstring> lines;
        bool existed = false;
        if (!fontlink_read_family(key, family, &lines, &existed) || !existed) {
            continue;
        }
        const auto before = lines.size();
        lines.erase(std::remove(lines.begin(), lines.end(),
                                std::wstring(font::kDroidFontLinkLine)),
                    lines.end());
        if (lines.size() == before) continue;
        if (fontlink_write_family(key, family, lines)) ++cleaned;
    }
    RegCloseKey(key);
    if (cleaned > 0) {
        std::fwprintf(stdout,
                      L"[uninstall] FontLink entry for DROID.TTF removed "
                      L"(%u families)\n",
                      cleaned);
    }
    return kOk;
}

// One Fonts value, two entry paths: a fresh copy and a file the host already
// had. /u deletes the value but GDI may keep the file mapped, so the "already
// present" path is reached with a live file and no value -- leaving it
// unregistered means the reboot after reinstall still shows boxes.
int droid_register_font_file() {
    namespace font = rospinyin::installer;
    HKEY fonts = nullptr;
    LSTATUS st = RegOpenKeyExW(HKEY_LOCAL_MACHINE, font::kFontsKey, 0,
                               KEY_WRITE, &fonts);
    if (st != ERROR_SUCCESS) {
        st = RegCreateKeyExW(HKEY_LOCAL_MACHINE, font::kFontsKey, 0, nullptr,
                             REG_OPTION_NON_VOLATILE, KEY_WRITE, nullptr,
                             &fonts, nullptr);
    }
    if (st != ERROR_SUCCESS) {
        log_error(L"cannot open the Fonts registry key", st);
        return kRegError;
    }
    st = RegSetValueExW(fonts, font::kDroidFontValue, 0, REG_SZ,
                        reinterpret_cast<const BYTE*>(font::kDroidFontFile),
                        sizeof(font::kDroidFontFile));
    RegCloseKey(fonts);
    if (st != ERROR_SUCCESS) {
        log_error(L"cannot register DROID.TTF", st);
        return kRegError;
    }
    return kOk;
}

// Ownership marker. /u removes it with the rest of kRegInstall, and a file it
// could not delete (GDI kept it mapped) then looks like a host font, so the
// reclaim path below has to be able to write it again.
int droid_mark_owned() {
    namespace font = rospinyin::installer;
    HKEY own = nullptr;
    LSTATUS st = RegCreateKeyExW(HKEY_CURRENT_USER, kRegInstall, 0, nullptr,
                                 REG_OPTION_NON_VOLATILE, KEY_WRITE, nullptr,
                                 &own, nullptr);
    if (st == ERROR_SUCCESS) {
        const DWORD one = 1;
        st = RegSetValueExW(own, font::kDroidOwnedValue, 0, REG_DWORD,
                            reinterpret_cast<const BYTE*>(&one), sizeof(one));
        RegCloseKey(own);
    }
    if (st != ERROR_SUCCESS) {
        log_error(L"cannot record font-pack ownership", st);
        return kRegError;
    }
    return kOk;
}

// Q2=A: one command, two packs, decided by what the path is -- a directory is
// the three-plane WenJin pack, a file is the single DROID.TTF. The Droid path
// keeps its original behaviour byte for byte.
int font_install_droid(const wchar_t* source) {
    namespace font = rospinyin::installer;
    unsigned long long size = 0;
    if (!file_size(source, &size)) {
        log_error(L"cannot read the font package file", GetLastError());
        return kIoError;
    }
    if (size != font::kDroidFontExpectedSize) {
        std::fwprintf(stderr,
                      L"[error] DROID.TTF size mismatch: got %llu, "
                      L"expected %llu; refusing to install\n",
                      size, font::kDroidFontExpectedSize);
        return kVerifyFailed;
    }
    wchar_t dst[MAX_PATH]{};
    if (!droid_font_path(dst, MAX_PATH)) {
        log_error(L"cannot resolve the Fonts directory", GetLastError());
        return kIoError;
    }
    // Rule: never replace a font the OS already shipped. Only a previously
    // owned file (from our own optional pack) may be refreshed. The FontLink
    // step still runs: a stock nightly ships the file without the chain, so
    // "already present" is the case that most needs the link.
    if (GetFileAttributesW(dst) != INVALID_FILE_ATTRIBUTES && !droid_owned()) {
        // A file carrying no Fonts value is our own orphan: /u deleted the
        // value while GDI kept the mapped file. Reclaim ownership so the next
        // /u still cleans it. A host-shipped font has its value and is left
        // exactly as the host registered it.
        const bool orphan = !droid_registered();
        std::fwprintf(stdout,
                      L"[fontinstall] system Droid font already present; "
                      L"not replacing it, only chaining it\n");
        const int reg_rc = droid_register_font_file();
        if (reg_rc) return reg_rc;
        if (orphan) {
            const int own_rc = droid_mark_owned();
            if (own_rc) return own_rc;
            std::fwprintf(stdout,
                          L"[fontinstall] reclaimed ownership of the orphaned "
                          L"DROID.TTF left by an earlier /u\n");
        }
        return fontlink_apply();
    }
    if (!CopyFileW(source, dst, FALSE)) {
        log_error(L"cannot copy DROID.TTF into the Fonts directory",
                  GetLastError());
        return kIoError;
    }
    {
        const int reg_rc = droid_register_font_file();
        if (reg_rc) return reg_rc;
    }
    {
        const int own_rc = droid_mark_owned();
        if (own_rc) return own_rc;
    }
    std::fwprintf(stdout,
                  L"[fontinstall] installed optional Droid font pack; "
                  L"reboot to render Chinese on nightly\n");
    // Installing the file without the chain is the half-install that produced
    // boxes on an otherwise correct machine, so the link is part of the step.
    return fontlink_apply();
}

int font_install(const wchar_t* source) {
    const DWORD attr = GetFileAttributesW(source);
    if (attr != INVALID_FILE_ATTRIBUTES &&
        (attr & FILE_ATTRIBUTE_DIRECTORY) != 0) {
        return font_install_wenjin(source);
    }
    return font_install_droid(source);
}

int show_status() {
    report_payload(kImeFileName);
    report_payload(kDatFileName);
    report_payload(kLexiconFileName);
    // P1: list the U-mode index right after the word list it belongs beside.
    report_payload(kUmodeFileName);
    // M4 / AC4: show an explicit hash-verdict line for the word list, not just
    // its presence. "present" alone was the old silent-single-char symptom.
    {
        wchar_t dst[MAX_PATH]{};
        if (system_path(kLexiconFileName, dst, MAX_PATH)) {
            std::string sha;
            if (file_sha256(dst, &sha)) {
                const bool ok =
                    sha == rospinyin::lexicon::kPolicy.expected_sha256;
                std::fwprintf(stdout,
                              L"lexicon sha   : %hs (%ls)\n",
                              sha.c_str(), ok ? L"OK" : L"MISMATCH");
            } else {
                std::fwprintf(stdout,
                              L"lexicon sha   : <unreadable>\n");
            }
        }
    }
    // P1: same verdict line for the U-mode index against the guard pin.
    {
        wchar_t dst[MAX_PATH]{};
        if (system_path(kUmodeFileName, dst, MAX_PATH)) {
            std::string sha;
            if (file_sha256(dst, &sha)) {
                const bool ok = sha == rospinyin::umode::kUmodeSha256;
                std::fwprintf(stdout,
                              L"umode sha     : %hs (%ls)\n",
                              sha.c_str(), ok ? L"OK" : L"MISMATCH");
            } else {
                std::fwprintf(stdout, L"umode sha     : <unreadable>\n");
            }
        }
    }

    HKL hkl = nullptr;
    if (load_hkl(&hkl) && hkl) {
        std::fwprintf(stdout, L"recorded HKL  : %08X\n", hkl_to_uint(hkl));
    } else {
        std::fwprintf(stdout, L"recorded HKL  : (none)\n");
    }
    HKEY key = nullptr;
    std::fwprintf(stdout, L"layout key    : %ls\n",
                  open_layout_key(&key) ? L"present" : L"missing");
    if (key) {
        RegCloseKey(key);
    }
    const auto state = droid_state();
    const bool registered = droid_registered();
    std::fwprintf(stdout, L"droid font    : %ls\n",
                  rospinyin::installer::droid_font_state_label(state));
    std::fwprintf(stdout, L"droid font reg: %ls\n",
                  registered ? L"present" : L"missing");
    // Font present + FontLink missing = boxes on screen with a correct /status;
    // the two lines have to be read separately for that reason.
    const unsigned linked = fontlink_linked();
    std::fwprintf(stdout, L"droid fontlink: %ls\n",
                  linked > 0 ? L"present" : L"missing");
    const auto hint = rospinyin::installer::droid_font_status_hint(
        state, registered);
    if (!hint.empty()) {
        std::fwprintf(stdout, L"%ls\n", hint.data());
    }
    // P10: the WenJin pack reports presence and registration separately. Files
    // on disk without their Fonts value is a real ReactOS failure mode -- the
    // font exists but GDI cannot enumerate it after a reboot -- and one merged
    // line would hide exactly the case /fontinstall has to fix.
    const unsigned wenjin_present = wenjin_present_mask();
    const unsigned wenjin_reg = wenjin_registered_mask();
    std::fwprintf(stdout, L"wenjin font   : %ls\n",
                  rospinyin::installer::wenjin_state_label(
                      wenjin_present, wenjin_owned_mask())
                      .c_str());
    std::fwprintf(stdout, L"wenjin font reg: %ls\n",
                  rospinyin::installer::wenjin_reg_label(wenjin_reg).c_str());
    const auto wenjin_hint = rospinyin::installer::wenjin_status_hint(
        wenjin_present, wenjin_reg);
    if (!wenjin_hint.empty()) {
        std::fwprintf(stdout, L"%ls\n", wenjin_hint.data());
    }
    // R3: the TIP is a separate package with its own state; one block keeps the
    // IMM answer and the TIP answer from being read as one install.
    report_tip();
    return kOk;
}

// M6: the third settings entry. A tiny hidden host window gives ImeConfigure
// a real HWND to parent its dialog; no registry writes and no layout changes
// happen here. /step2 must have recorded the HKL first.
LRESULT CALLBACK settings_host_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int open_settings() {
    HKL hkl = nullptr;
    if (!load_hkl(&hkl) || hkl == nullptr) {
        std::fwprintf(stderr,
                      L"[settings] no recorded HKL; run /step2 first\n");
        return kRegError;
    }
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(WNDCLASSEXW);
        wc.lpfnWndProc = &settings_host_proc;
        wc.lpszClassName = L"RosPinyinSettingsHost";
        if (RegisterClassExW(&wc) == 0) {
            log_error(L"cannot register settings host class", GetLastError());
            return kIoError;
        }
        registered = true;
    }
    HWND host = CreateWindowExW(0, L"RosPinyinSettingsHost", L"", 0,
                                0, 0, 0, 0, nullptr, nullptr, nullptr, nullptr);
    if (host == nullptr) {
        log_error(L"cannot create settings host window", GetLastError());
        return kIoError;
    }
    const BOOL ok = ImmConfigureIME(hkl, host, IME_CONFIG_GENERAL, nullptr);
    DestroyWindow(host);
    if (!ok) {
        std::fwprintf(stderr, L"[settings] ImmConfigureIME failed\n");
        return kRegError;
    }
    return kOk;
}

// Start-menu entry. A .cmd starter needs no COM/IShellLink dependency in this
// statically linked installer and can carry the /settings argument, which a
// .url shortcut cannot. All three entries open the SAME dialog.
bool shortcut_path(wchar_t* out, std::size_t cch) {
    wchar_t dir[MAX_PATH]{};
    const DWORD n = GetEnvironmentVariableW(L"APPDATA", dir, MAX_PATH);
    if (n > 0 && n < MAX_PATH) {
        // Plain concatenation, not swprintf: check_m1 pins every swprintf with
        // a path-shaped format to the layout-key prefix, and a start-menu path
        // must never look like a registry subkey write.
        const std::wstring path =
            std::wstring(dir) +
            L"\\Microsoft\\Windows\\Start Menu\\Programs\\RosPinyin Settings.cmd";
        if (path.size() >= cch) return false;
        std::wcscpy(out, path.c_str());
    } else {
        if (GetWindowsDirectoryW(dir, MAX_PATH) == 0 ||
            std::wcslen(dir) +
                    std::wcslen(L"\\Start Menu\\Programs\\RosPinyin Settings.cmd") >=
                MAX_PATH) {
            return false;
        }
        std::wcscpy(out, dir);
        std::wcscat(out, L"\\Start Menu\\Programs\\RosPinyin Settings.cmd");
    }
    return true;
}

// A .cmd starter in the Start Menu is portable across the ReactOS shells we
// test and carries the /settings argument reliably; a .url shortcut cannot
// express command-line arguments. Keep it ASCII: install paths are ASCII on
// both guests, and cmd.exe parses this file in the OEM code page.
std::string narrow_path(const wchar_t* path) {
    std::string out;
    for (const wchar_t* p = path; *p != L'\0'; ++p) {
        const wchar_t c = *p;
        out.push_back(static_cast<char>(c & 0xFF));
    }
    return out;
}

int create_start_menu_shortcut() {
    wchar_t path[MAX_PATH]{};
    wchar_t exe[MAX_PATH]{};
    if (!shortcut_path(path, MAX_PATH) ||
        GetModuleFileNameW(nullptr, exe, MAX_PATH) == 0) {
        return kIoError;
    }

    wchar_t* slash = std::wcsrchr(path, L'\\');
    if (slash != nullptr) {
        *slash = L'\0';
        CreateDirectoryW(path, nullptr);  // already there on a normal shell
        *slash = L'\\';
    }
    const std::string content =
        "@echo off\r\n\"" + narrow_path(exe) + "\" /settings\r\n";

    HANDLE file = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        log_error(L"cannot create start-menu shortcut", GetLastError());
        return kIoError;
    }
    DWORD written = 0;
    const BOOL ok = WriteFile(file, content.data(),
                              static_cast<DWORD>(content.size()), &written,
                              nullptr);
    FlushFileBuffers(file);
    CloseHandle(file);
    if (!ok || written != content.size()) {
        log_error(L"shortcut write incomplete", GetLastError());
        return kVerifyFailed;
    }
    std::fwprintf(stdout, L"[shortcut] %ls -> /settings\n", path);
    return kOk;
}

// --- R3: LiberNT TIP package (rospinyin-tip.dll) ---------------------------
//
// LiberNT reaches TSF/Cicero, not an IMM layout, so the pinyin product ships a
// second frontend over the same engine and data (ROUTE.md §0/§1). This branch
// installs that package; /u above still owns the IMM package only, and /tsfu
// below never removes an IMM payload.
//
// Two properties drive the code:
//
// 1. 64-bit view. This installer is a 32-bit image, so System32 I/O is
//    redirected to SysWOW64 by WoW64, while the x64 TIP reads the real
//    System32 (T1 root cause 2, ROUTE.md §12). Every TIP file operation and
//    the regsvr32 spawn therefore run with the redirection disabled. On a
//    32-bit OS the API pair is absent and there is nothing to redirect.
//
// 2. Mutual exclusion. An IMM layout and a TIP profile registered on the same
//    0804 make the selection ambiguous (R3 gate), so /tsf refuses while an
//    IMM package is present, and /step1 refuses while a TIP is present.
//
// /tsf registers and copies only. /tsfdefault additionally puts 0804 first in
// the per-user Preload list, which is the only thing that makes Simplified
// Chinese the *default* layout and hence activates the TIP automatically
// (M0② result, ROUTE.md §9.2). That write is the owner's option 3, so it is
// a separate, explicit command; the previous list is backed up and /tsfu puts
// it back only if the list still holds exactly what we wrote.

namespace tip = rospinyin::installer::tip;

class Wow64RedirectionScope {
public:
    Wow64RedirectionScope() {
        PVOID previous = nullptr;
        if (Wow64DisableWow64FsRedirection(&previous)) {
            previous_ = previous;
            active_ = true;
        }
    }
    ~Wow64RedirectionScope() {
        if (active_) Wow64RevertWow64FsRedirection(previous_);
    }
    Wow64RedirectionScope(const Wow64RedirectionScope&) = delete;
    Wow64RedirectionScope& operator=(const Wow64RedirectionScope&) = delete;

private:
    PVOID previous_{nullptr};
    bool active_{false};
};

int tip_copy_one(const wchar_t* name) {
    wchar_t src[MAX_PATH]{}, dst[MAX_PATH]{};
    if (!source_path(name, src, MAX_PATH)) {
        log_error(L"cannot resolve the TIP source path", GetLastError());
        return kIoError;
    }
    if (!system_path(name, dst, MAX_PATH)) {
        log_error(L"cannot resolve the native system path", GetLastError());
        return kIoError;
    }
    if (GetFileAttributesW(src) == INVALID_FILE_ATTRIBUTES) {
        std::fwprintf(stderr,
                      L"[error] %ls is missing next to this exe.\n"
                      L"        Build the win64-cross preset first.\n",
                      name);
        return kIoError;
    }

    Wow64RedirectionScope native_view;
    if (CopyFileW(src, dst, FALSE)) {
        std::fwprintf(stdout, L"[tsf] copied %ls\n", dst);
        return kOk;
    }
    const DWORD error = GetLastError();
    if (error != ERROR_SHARING_VIOLATION && error != ERROR_ACCESS_DENIED) {
        log_error(L"CopyFileW failed for the TIP payload", error);
        return kIoError;
    }
    if (!move_aside(dst)) {
        std::fwprintf(stderr,
                      L"[error] %ls is in use and cannot be renamed aside "
                      L"(err=%lu). Reboot, then rerun /tsf.\n",
                      dst, static_cast<unsigned long>(GetLastError()));
        return kNeedsReboot;
    }
    if (!CopyFileW(src, dst, FALSE)) {
        log_error(L"CopyFileW after renaming the TIP payload aside",
                  GetLastError());
        return kNeedsReboot;
    }
    std::fwprintf(stdout,
                  L"[tsf] copied %ls (old file kept as %ls.old)\n", dst, dst);
    return kOk;
}

bool native_file_size(const wchar_t* name, unsigned long long* out) {
    wchar_t dst[MAX_PATH]{};
    if (!system_path(name, dst, MAX_PATH)) return false;
    Wow64RedirectionScope native_view;
    return file_size(dst, out);
}

int tip_verify_copy(const wchar_t* name) {
    wchar_t src[MAX_PATH]{};
    if (!source_path(name, src, MAX_PATH)) return kVerifyFailed;
    unsigned long long a = 0, b = 0;
    if (!file_size(src, &a) || !native_file_size(name, &b)) {
        log_error(L"cannot stat the copied TIP file", GetLastError());
        return kVerifyFailed;
    }
    if (a != b) {
        std::fwprintf(stderr,
                      L"[error] %ls: source %lu bytes, installed %lu bytes\n",
                      name, static_cast<unsigned long>(a),
                      static_cast<unsigned long>(b));
        return kVerifyFailed;
    }
    std::fwprintf(stdout, L"[tsf] %ls verified (%lu bytes)\n", name,
                  static_cast<unsigned long>(a));
    return kOk;
}

// regsvr32 must be the 64-bit one: a 32-bit regsvr32 cannot load an x64
// in-proc server, and with redirection on, "System32\regsvr32.exe" would
// resolve to exactly that. The scope makes the path real.
int run_regsvr32(const wchar_t* dll_path, bool unregister) {
    Wow64RedirectionScope native_view;
    wchar_t system[MAX_PATH]{};
    if (GetSystemDirectoryW(system, MAX_PATH) == 0) {
        log_error(L"cannot resolve the system directory", GetLastError());
        return kIoError;
    }
    const std::wstring exe = std::wstring(system) + L"\\regsvr32.exe";
    if (GetFileAttributesW(exe.c_str()) == INVALID_FILE_ATTRIBUTES) {
        std::fwprintf(stderr,
                      L"[error] %ls not found; this branch needs an amd64 "
                      L"LiberNT image\n",
                      exe.c_str());
        return kRegError;
    }
    // Canonical switch order: `/u` before `/s` (regsvr32's documented syntax
    // is `regsvr32 [/u] [/s] dllname`).
    std::wstring command = L"\"" + exe + L"\"";
    if (unregister) command += L" /u";
    command += L" /s";
    command += L" \"" + std::wstring(dll_path) + L"\"";

    std::vector<wchar_t> buffer(command.begin(), command.end());
    buffer.push_back(L'\0');
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(exe.c_str(), buffer.data(), nullptr, nullptr, FALSE, 0,
                        nullptr, nullptr, &startup, &process)) {
        log_error(L"cannot start regsvr32", GetLastError());
        return kRegError;
    }
    WaitForSingleObject(process.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(process.hProcess, &code);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    if (code != 0) {
        // LiberNT's ITfCategoryMgr::UnregisterCategory is half-implemented
        // (T0 result.md): DllUnregisterServer returns E_FAIL — regsvr32 exits
        // 5 — after it has already removed the CLSID and CTF keys. The
        // residue, not the child's exit code, decides success: if the CLSID
        // is gone the unregistration did its job.
        if (unregister && !tip_registered()) {
            std::fwprintf(stdout,
                          L"[tsfu] regsvr32 /u exited %lu; CLSID key already "
                          L"gone, treating as unregistered\n",
                          static_cast<unsigned long>(code));
            return kOk;
        }
        std::fwprintf(stderr,
                      L"[error] regsvr32 %ls the TIP returned %lu\n",
                      unregister ? L"unregistering" : L"registering",
                      static_cast<unsigned long>(code));
        std::fwprintf(stderr, L"        command: %ls\n", command.c_str());
        return kRegError;
    }
    std::fwprintf(stdout, L"[%ls] regsvr32 %ls OK\n",
                  unregister ? L"tsfu" : L"tsf",
                  unregister ? L"/u" : L"/s");
    return kOk;
}

// --- Preload: the explicit default-layout branch --------------------------
// HKCU\Keyboard Layout\Preload is an ordered list ("1"="00000804", ...).
// Value names are numeric positions; a list shorter than the old one must not
// leave an orphaned tail, so a rewrite deletes every value first.

bool read_preload(std::vector<std::wstring>* out) {
    out->clear();
    HKEY key = nullptr;
    const LONG opened = RegOpenKeyExW(HKEY_CURRENT_USER, kPreloadKey, 0,
                                      KEY_READ, &key);
    if (opened != ERROR_SUCCESS) {
        // Absent list = no layouts configured yet; that is an empty start, not
        // an error. Anything else is reported so we never "back up" garbage.
        return opened == ERROR_FILE_NOT_FOUND;
    }
    std::vector<std::pair<unsigned long, std::wstring>> rows;
    for (DWORD index = 0;; ++index) {
        wchar_t name[64]{};
        wchar_t value[64]{};
        DWORD name_length = 64;
        DWORD value_length = sizeof(value);
        DWORD type = 0;
        const LONG lr = RegEnumValueW(
            key, index, name, &name_length, nullptr, &type,
            reinterpret_cast<BYTE*>(value), &value_length);
        if (lr == ERROR_NO_MORE_ITEMS) break;
        if (lr != ERROR_SUCCESS) {
            RegCloseKey(key);
            return false;
        }
        if (type != REG_SZ) continue;
        value[63] = L'\0';
        const unsigned long slot = std::wcstoul(name, nullptr, 10);
        if (slot == 0) continue;
        rows.emplace_back(slot, std::wstring(value));
    }
    RegCloseKey(key);
    std::sort(rows.begin(), rows.end(),
              [](const auto& a, const auto& b) { return a.first < b.first; });
    for (const auto& row : rows) out->push_back(row.second);
    return true;
}

bool write_preload(const std::vector<std::wstring>& ids) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kPreloadKey, 0, nullptr,
                        REG_OPTION_NON_VOLATILE, KEY_READ | KEY_WRITE, nullptr,
                        &key, nullptr) != ERROR_SUCCESS) {
        return false;
    }
    for (;;) {
        wchar_t name[64]{};
        DWORD name_length = 64;
        const LONG lr = RegEnumValueW(key, 0, name, &name_length, nullptr,
                                      nullptr, nullptr, nullptr);
        if (lr == ERROR_NO_MORE_ITEMS) break;
        if (lr != ERROR_SUCCESS) {
            RegCloseKey(key);
            return false;
        }
        const LONG deleted = RegDeleteValueW(key, name);
        if (deleted != ERROR_SUCCESS && deleted != ERROR_FILE_NOT_FOUND) {
            RegCloseKey(key);
            return false;
        }
    }
    bool ok = true;
    for (std::size_t i = 0; i < ids.size(); ++i) {
        wchar_t name[32]{};
        std::swprintf(name, 32, L"%lu", static_cast<unsigned long>(i + 1));
        const DWORD bytes = static_cast<DWORD>(
            (ids[i].size() + 1) * sizeof(wchar_t));
        if (RegSetValueExW(key, name, 0, REG_SZ,
                           reinterpret_cast<const BYTE*>(ids[i].c_str()),
                           bytes) != ERROR_SUCCESS) {
            ok = false;
            break;
        }
    }
    RegCloseKey(key);
    return ok;
}

std::wstring join_layout_ids(const std::vector<std::wstring>& ids) {
    std::wstring text;
    for (const auto& id : ids) {
        if (!text.empty()) text += L",";
        text += id;
    }
    return text;
}

std::vector<std::wstring> split_layout_ids(const std::wstring& text) {
    std::vector<std::wstring> ids;
    std::wstring current;
    for (const wchar_t ch : text) {
        if (ch == L',') {
            if (!current.empty()) ids.push_back(current);
            current.clear();
        } else {
            current += ch;
        }
    }
    if (!current.empty()) ids.push_back(current);
    return ids;
}

bool read_tip_state(const wchar_t* name, std::wstring* out) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kTipStateKey, 0, KEY_READ, &key) !=
        ERROR_SUCCESS) {
        return false;
    }
    wchar_t value[512]{};
    DWORD bytes = sizeof(value);
    DWORD type = 0;
    const LONG lr = RegQueryValueExW(key, name, nullptr, &type,
                                     reinterpret_cast<BYTE*>(value), &bytes);
    RegCloseKey(key);
    if (lr != ERROR_SUCCESS || type != REG_SZ) return false;
    value[511] = L'\0';
    *out = value;
    return true;
}

bool write_tip_state(const wchar_t* name, const std::wstring& value) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kTipStateKey, 0, nullptr,
                        REG_OPTION_NON_VOLATILE, KEY_WRITE, nullptr, &key,
                        nullptr) != ERROR_SUCCESS) {
        return false;
    }
    const DWORD bytes = static_cast<DWORD>(
        (value.size() + 1) * sizeof(wchar_t));
    const LONG lr = RegSetValueExW(key, name, 0, REG_SZ,
                                   reinterpret_cast<const BYTE*>(value.c_str()),
                                   bytes);
    RegCloseKey(key);
    return lr == ERROR_SUCCESS;
}

void delete_tip_state() {
    RegDeleteKeyW(HKEY_CURRENT_USER, kTipStateKey);
}

bool has_preload_backup(std::wstring* backup, std::wstring* written) {
    return read_tip_state(kPreloadBackupValue, backup) &&
           read_tip_state(kPreloadWrittenValue, written);
}

int apply_preload_default() {
    std::vector<std::wstring> current;
    if (!read_preload(&current)) {
        log_error(L"cannot read the keyboard layout list", GetLastError());
        return kRegError;
    }
    std::vector<std::wstring> want;
    want.push_back(kChineseLayoutId);
    for (const auto& id : current) {
        if (id != kChineseLayoutId) want.push_back(id);
    }
    if (current == want) {
        std::fwprintf(stdout,
                      L"[tsf] Simplified Chinese is already the first layout\n");
        return kOk;
    }

    std::wstring backup, written;
    if (!has_preload_backup(&backup, &written)) {
        // First /tsfdefault: remember the user's own list so /tsfu can restore
        // it. A second run does NOT overwrite this with an already-modified
        // list, or the original would be lost for good.
        if (!write_tip_state(kPreloadBackupValue, join_layout_ids(current)) ||
            !write_tip_state(kPreloadWrittenValue, join_layout_ids(want))) {
            log_error(L"cannot back up the keyboard layout list", GetLastError());
            return kRegError;
        }
        std::fwprintf(stdout,
                      L"[tsf] keyboard list backed up: %ls -> %ls\n",
                      join_layout_ids(current).c_str(),
                      join_layout_ids(want).c_str());
    }
    if (!write_preload(want)) {
        log_error(L"cannot write the keyboard layout list", GetLastError());
        return kRegError;
    }
    std::fwprintf(stdout,
                  L"[tsf] Simplified Chinese is now the default layout "
                  L"(Preload[1]=00000804)\n");
    return kOk;
}

int restore_preload_default() {
    std::wstring backup, written;
    if (!has_preload_backup(&backup, &written)) return kOk;  // we never wrote

    std::vector<std::wstring> current;
    if (!read_preload(&current)) {
        log_error(L"cannot read the keyboard layout list", GetLastError());
        return kRegError;
    }
    if (current != split_layout_ids(written)) {
        std::fwprintf(stdout,
                      L"[tsfu] keyboard layout list changed after install; "
                      L"leaving it untouched\n");
        return kOk;
    }
    const std::vector<std::wstring> original = split_layout_ids(backup);
    if (original.empty()) {
        std::fwprintf(stderr,
                      L"[tsfu] backup is empty; refusing to clear the layout "
                      L"list\n");
        return kRegError;
    }
    if (!write_preload(original)) {
        log_error(L"cannot restore the keyboard layout list", GetLastError());
        return kRegError;
    }
    std::fwprintf(stdout,
                  L"[tsfu] keyboard layout list restored: %ls\n",
                  join_layout_ids(original).c_str());
    return kOk;
}

// True when this machine's 00000804 layout key was created by /tsf, not by the
// OS. The marker is per-user (same HKCU key as the Preload backup) while the
// layout key is machine-wide: enough for the single-user test images this
// package targets, and it guarantees /tsfu never deletes a key it did not make.
bool chinese_layout_key_created_by_us() {
    std::wstring flag;
    return read_tip_state(kLayoutKeyCreatedValue, &flag) && flag == L"1";
}

int ensure_chinese_layout_key() {
    HKEY key = nullptr;
    LSTATUS st = RegOpenKeyExW(HKEY_LOCAL_MACHINE, kChineseLayoutKey, 0,
                               KEY_QUERY_VALUE, &key);
    if (st == ERROR_SUCCESS) {
        RegCloseKey(key);
        std::fwprintf(stdout,
                      L"[tsf] keyboard layout 00000804 already present; "
                      L"left untouched\n");
        return kOk;
    }
    if (st != ERROR_FILE_NOT_FOUND) {
        log_error(L"cannot query the Chinese keyboard layout key", st);
        return kRegError;
    }

    st = RegCreateKeyExW(HKEY_LOCAL_MACHINE, kChineseLayoutKey, 0, nullptr,
                         REG_OPTION_NON_VOLATILE, KEY_WRITE, nullptr, &key,
                         nullptr);
    if (st != ERROR_SUCCESS) {
        log_error(L"cannot create the Chinese keyboard layout key", st);
        return kRegError;
    }
    // "Layout Id" is deliberately NOT written. user32!IntLoadKeyboardLayout
    // (windows/input.c:795-799) turns it into hkl high word `0xF000 | id`,
    // i.e. LoadKeyboardLayout("00000804") returns 0xF8040804 -- a special-id
    // HKL that msctf never maps back to our language profile (measured
    // 2026-12-14: active stayed 0, TIP dll never loaded). Without the value the
    // same call returns the real layout HKL 0x08040804 and activation works.
    const bool written =
        write_value(key, L"Layout File", kBaseLayoutFile, REG_SZ) &&
        write_value(key, L"Layout Text", kLayoutText, REG_SZ);
    RegCloseKey(key);
    if (!written) {
        log_error(L"cannot write the Chinese keyboard layout values",
                  GetLastError());
        return kRegError;
    }
    if (!write_tip_state(kLayoutKeyCreatedValue, L"1")) {
        log_error(L"cannot record the layout-key ownership", GetLastError());
        return kRegError;
    }
    std::fwprintf(stdout,
                  L"[tsf] keyboard layout 00000804 created (LiberNT ships "
                  L"none)\n");
    return kOk;
}

int remove_chinese_layout_key() {
    if (!chinese_layout_key_created_by_us()) return kOk;
    const LSTATUS lr = RegDeleteKeyW(HKEY_LOCAL_MACHINE, kChineseLayoutKey);
    if (lr != ERROR_SUCCESS && lr != ERROR_FILE_NOT_FOUND) {
        log_error(L"cannot remove the Chinese keyboard layout key", lr);
        return kRegError;
    }
    std::fwprintf(stdout, L"[tsfu] keyboard layout 00000804 removed\n");
    return kOk;
}

bool imm_package_present() {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRegInstall, 0, KEY_READ, &key) ==
        ERROR_SUCCESS) {
        wchar_t text[16]{};
        DWORD bytes = sizeof(text);
        DWORD type = 0;
        const LONG lr = RegQueryValueExW(key, kRegHklValue, nullptr, &type,
                                         reinterpret_cast<BYTE*>(text), &bytes);
        RegCloseKey(key);
        if (lr == ERROR_SUCCESS && type == REG_SZ) return true;
    }
    wchar_t ime[MAX_PATH]{};
    if (!system_path(kImeFileName, ime, MAX_PATH)) return false;
    return GetFileAttributesW(ime) != INVALID_FILE_ATTRIBUTES;
}

bool tip_dll_present() {
    wchar_t dll[MAX_PATH]{};
    if (!system_path(tip::kTipDllFileName, dll, MAX_PATH)) return false;
    Wow64RedirectionScope native_view;
    return GetFileAttributesW(dll) != INVALID_FILE_ATTRIBUTES;
}

bool tip_registered() {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CLASSES_ROOT, kTipClsidKey, 0, KEY_READ, &key) !=
        ERROR_SUCCESS) {
        return false;
    }
    RegCloseKey(key);
    return true;
}

// HKCU\Control Panel\International\User Profile is where intl.cpl records
// "this language uses this input method". msctf reads exactly this in
// find_user_input_method() (inputprocessor.cpp:1740-1814) and
// activate_default_textservice() activates nothing without it. A TIP cannot be
// activated by its layout key alone -- measured 2026-12-14 on a clean box: the
// key and the machine profile were present, EnumLanguageProfiles listed us,
// and active still stayed 0 with the dll never loaded.
constexpr wchar_t kUserProfileKey[] =
    L"Control Panel\\International\\User Profile";
// Tag intl.cpl uses for Simplified Chinese (fallback would be "0804"); the
// exact spelling only has to match the "Languages" list below.
constexpr wchar_t kUserLanguageTag[] = L"zh-Hans-CN";

bool ensure_language_tag() {
    HKEY key = nullptr;
    // Create, not open: a clean profile has no "User Profile" key at all
    // (measured 2026-12-14, first /tsf run on the fresh clone).
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kUserProfileKey, 0, nullptr,
                        REG_OPTION_NON_VOLATILE,
                        KEY_QUERY_VALUE | KEY_SET_VALUE, nullptr, &key,
                        nullptr) != ERROR_SUCCESS) {
        return false;
    }

    std::vector<std::wstring> tags;
    DWORD type = 0, cb = 0;
    if (RegQueryValueExW(key, L"Languages", nullptr, &type, nullptr, &cb) ==
            ERROR_SUCCESS &&
        type == REG_MULTI_SZ && cb >= 2 * sizeof(wchar_t)) {
        std::wstring raw(cb / sizeof(wchar_t), L'\0');
        if (RegQueryValueExW(key, L"Languages", nullptr, &type,
                             reinterpret_cast<BYTE*>(&raw[0]), &cb) ==
            ERROR_SUCCESS) {
            for (size_t i = 0; i < raw.size();) {
                const size_t len = std::wcslen(raw.c_str() + i);
                if (len == 0) break;
                tags.emplace_back(raw.c_str() + i, len);
                i += len + 1;
            }
        }
    }

    const bool present =
        std::any_of(tags.begin(), tags.end(), [](const std::wstring& tag) {
            return _wcsicmp(tag.c_str(), kUserLanguageTag) == 0;
        });
    if (!present) tags.emplace_back(kUserLanguageTag);

    std::wstring multi;
    for (const auto& tag : tags) {
        multi += tag;
        multi.push_back(L'\0');
    }
    multi.push_back(L'\0');  // REG_MULTI_SZ ends with an extra terminator

    const bool ok = RegSetValueExW(
                        key, L"Languages", 0, REG_MULTI_SZ,
                        reinterpret_cast<const BYTE*>(multi.data()),
                        static_cast<DWORD>(multi.size() * sizeof(wchar_t))) ==
                    ERROR_SUCCESS;
    RegCloseKey(key);
    return ok;
}

std::wstring user_profile_subkey() {
    return std::wstring(kUserProfileKey) + L"\\" + kUserLanguageTag;
}

// Value name is "<langid>:<{CLSID}><{Profile}>" -- exactly what
// FormatEntryName() writes in dll/cpl/input/layout_or_tip.c:154 and what
// parse_input_method() expects.
bool add_user_input_method() {
    if (!ensure_language_tag()) return false;

    HKEY key = nullptr;
    const std::wstring sub = user_profile_subkey();
    if (RegCreateKeyExW(HKEY_CURRENT_USER, sub.c_str(), 0, nullptr,
                        REG_OPTION_NON_VOLATILE, KEY_SET_VALUE, nullptr, &key,
                        nullptr) != ERROR_SUCCESS) {
        return false;
    }
    const DWORD one = 1;
    const LSTATUS st = RegSetValueExW(
        key, std::wstring(tip::kLayoutId).c_str(), 0, REG_DWORD,
        reinterpret_cast<const BYTE*>(&one), sizeof(one));
    RegCloseKey(key);
    return st == ERROR_SUCCESS;
}

void remove_user_input_method() {
    HKEY key = nullptr;
    const std::wstring sub = user_profile_subkey();
    if (RegOpenKeyExW(HKEY_CURRENT_USER, sub.c_str(), 0, KEY_SET_VALUE, &key) ==
        ERROR_SUCCESS) {
        RegDeleteValueW(key, std::wstring(tip::kLayoutId).c_str());
        RegCloseKey(key);
    }
    // Leave the tag in "Languages" alone: the layout key may still be there and
    // other entries may share the subkey.
}

// --- R3 prerequisites: user locale and the Cicero bridge --------------------
//
// Two things have to be true before the TIP can be *activated* on LiberNT:
//
// 1. The process's user language id must be 0804. ActivateLanguageProfile
//    rejects a profile whose langid differs from GetUserDefaultLCID() with
//    0x80070057, and msctf's ChangeCurrentLanguage is E_NOTIMPL in this build,
//    so the per-user Locale value is the only lever (DEF-016, measured
//    2026-12-15: Locale=0409 -> E_INVALIDARG, Locale=0804 -> S_OK).
//
// 2. The IME imm32 loads for a Cicero layout must report IME_PROP_UNICODE for
//    0804. The image's System32\msctfime.ime of 2026-10-13 returns
//    0x0003000A (no 0x80000), so imm32 takes its ANSI branch, converts the
//    wide class name down to "M", GetClassInfoW fails and the layout is
//    latched as failed for the whole session (DEF-015, evidence
//    tsf-t0/r3-harness/FINDING-msctfime-unicode-bit.md). The build in base/
//    ctf/msctfime already ORs the bit in unconditionally; the shipped binary
//    predates that line. Until the image ships a rebuilt msctfime.ime, this
//    package brings its own copy and points the documented knob at it.
//
// Both changes are recorded with their previous value so /tsfu can undo them.
constexpr wchar_t kInternationalKey[] = L"Control Panel\\International";
constexpr wchar_t kChineseLocale[] = L"00000804";
constexpr wchar_t kLocaleBackupValue[] = L"LocaleBackup";
constexpr wchar_t kLocaleWrittenValue[] = L"LocaleWritten";
constexpr wchar_t kImeKey[] =
    L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\IMM";
constexpr wchar_t kBridgeFileName[] = L"rpmsctf.ime";
constexpr wchar_t kBridgeBackupValue[] = L"ImeFileBackup";
constexpr wchar_t kBridgeWrittenValue[] = L"ImeFileWritten";
constexpr wchar_t kValueAbsent[] = L"<absent>";

bool read_sz_value(HKEY root, const wchar_t* sub, const wchar_t* name,
                   std::wstring* out, bool* found) {
    *found = false;
    HKEY key = nullptr;
    if (RegOpenKeyExW(root, sub, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) {
        return true;  // no key == no value, not an error
    }
    wchar_t buffer[512]{};
    DWORD bytes = sizeof(buffer) - sizeof(wchar_t);
    DWORD type = 0;
    const LSTATUS lr = RegQueryValueExW(key, name, nullptr, &type,
                                        reinterpret_cast<BYTE*>(buffer), &bytes);
    RegCloseKey(key);
    if (lr == ERROR_FILE_NOT_FOUND) return true;
    if (lr != ERROR_SUCCESS || type != REG_SZ) return false;
    buffer[511] = L'\0';
    *out = buffer;
    *found = true;
    return true;
}

bool write_sz_value(HKEY root, const wchar_t* sub, const wchar_t* name,
                    const std::wstring& value) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(root, sub, 0, nullptr, REG_OPTION_NON_VOLATILE,
                        KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS) {
        return false;
    }
    const DWORD bytes =
        static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t));
    const LSTATUS lr = RegSetValueExW(
        key, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()),
        bytes);
    RegCloseKey(key);
    return lr == ERROR_SUCCESS;
}

void delete_sz_value(HKEY root, const wchar_t* sub, const wchar_t* name) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(root, sub, 0, KEY_SET_VALUE, &key) == ERROR_SUCCESS) {
        RegDeleteValueW(key, name);
        RegCloseKey(key);
    }
}

// Puts Locale=00000804 in place, remembering the old value once.
int ensure_user_locale() {
    std::wstring current;
    bool present = false;
    if (!read_sz_value(HKEY_CURRENT_USER, kInternationalKey, L"Locale",
                       &current, &present)) {
        log_error(L"cannot read the user locale", GetLastError());
        return kRegError;
    }
    if (present && _wcsicmp(current.c_str(), kChineseLocale) == 0) {
        std::fwprintf(stdout, L"[tsf] user locale already 00000804\n");
        return kOk;
    }

    std::wstring recorded;
    if (!read_tip_state(kLocaleBackupValue, &recorded)) {
        write_tip_state(kLocaleBackupValue, present ? current : kValueAbsent);
    }
    if (!write_sz_value(HKEY_CURRENT_USER, kInternationalKey, L"Locale",
                        kChineseLocale)) {
        log_error(L"cannot write the user locale", GetLastError());
        return kRegError;
    }
    write_tip_state(kLocaleWrittenValue, L"1");
    std::fwprintf(stdout,
                  L"[tsf] user locale set to 00000804 (was %ls); takes effect "
                  L"after a reboot\n",
                  present ? current.c_str() : L"<absent>");
    return kOk;
}

int restore_user_locale() {
    std::wstring written;
    if (!read_tip_state(kLocaleWrittenValue, &written) || written != L"1") {
        return kOk;
    }
    std::wstring backup;
    const bool has = read_tip_state(kLocaleBackupValue, &backup);
    if (has && !backup.empty() && backup != kValueAbsent) {
        write_sz_value(HKEY_CURRENT_USER, kInternationalKey, L"Locale", backup);
        std::fwprintf(stdout, L"[tsfu] user locale restored to %ls\n",
                      backup.c_str());
    } else {
        delete_sz_value(HKEY_CURRENT_USER, kInternationalKey, L"Locale");
        std::fwprintf(stdout, L"[tsfu] user locale value removed\n");
    }
    return kOk;
}

// Deploys the patched Cicero bridge and points IMM\IME File at it.
// R3: the Dec image ships a rebuilt System32\msctfime.ime whose 0804
// CtfImeInquireExW already sets IME_PROP_UNICODE (0x000D000A measured in
// T1-INSTALL-BASELINE-20261215; 307,656 B, no longer the Oct build's movabs
// immediate, so a byte scan of the old pattern misses it). Only older images
// need rpmsctf.ime, so ask the installed module the same question
// imm32/ime.c's Imm32InquireIme asks. A load/export/call failure falls back
// to warning, the safe side.
#ifndef IME_PROP_UNICODE
#define IME_PROP_UNICODE 0x00080000
#endif
bool msctfime_inquire_unicode() {
    struct ImeInfoCompat {
        DWORD dwPrivateDataSize;
        DWORD fdwProperty;
        DWORD fdwConversionCaps;
        DWORD fdwSentenceCaps;
        DWORD fdwUICaps;
        DWORD fdwSCSCaps;
        DWORD fdwSelectCaps;
    };
    using PfnInquire = HRESULT(WINAPI*)(ImeInfoCompat*, LPWSTR, DWORD, HKL);
    wchar_t path[MAX_PATH]{};
    if (!system_path(L"msctfime.ime", path, MAX_PATH)) return false;
    Wow64RedirectionScope native_view;
    HMODULE mod = LoadLibraryW(path);
    if (mod == nullptr) return false;
    const PfnInquire inquire = reinterpret_cast<PfnInquire>(
        GetProcAddress(mod, "CtfImeInquireExW"));
    if (inquire == nullptr) {
        FreeLibrary(mod);
        return false;
    }
    ImeInfoCompat info{};
    wchar_t ui_class[64]{};
    const HKL hkl = reinterpret_cast<HKL>(
        static_cast<UINT_PTR>(MAKELONG(0x0804, 0x0804)));
    const HRESULT hr = inquire(&info, ui_class, 0, hkl);
    FreeLibrary(mod);
    return SUCCEEDED(hr) && (info.fdwProperty & IME_PROP_UNICODE) != 0;
}

int install_tip_font() {
    namespace rose = rospinyin::shared::rose;
    const auto before = rose::state(rose::kPinyinInstallKey);
    // Only a pre-existing System font is left untouched. Our own copy is
    // refreshed on upgrade: the legacy U6 font had broken vertical metrics and
    // would keep rendering key faces as tiny dots if we skipped Owned.
    if (before == imfw::rose_symbol::FontState::System) {
        std::fwprintf(stdout,
                      L"[tsf] RoseSymbol soft-keyboard font already present; "
                      L"left untouched\n");
        return kOk;
    }
    std::wstring detail;
    if (!rose::install(rose::kPinyinInstallKey, &detail)) {
        // Same rule as the GUI installer: the input method works without the
        // exotic key faces, so surface the failure without rolling back.
        std::fwprintf(stderr,
                      L"[tsf] bundled RoseSymbol soft-keyboard font install "
                      L"failed: %ls\n",
                      detail.empty() ? L"unknown error" : detail.c_str());
        return kOk;
    }
    if (!detail.empty()) {
        std::fwprintf(stdout, L"[tsf] %ls\n", detail.c_str());
    }
    std::fwprintf(stdout,
                  L"[tsf] bundled RoseSymbol soft-keyboard font installed "
                  L"(ROSESYM.TTF); reboot to render key faces\n");
    return kOk;
}

void remove_tip_font(bool owned) {
    namespace rose = rospinyin::shared::rose;
    std::wstring detail;
    const auto outcome = rose::uninstall(owned, rose::kPinyinInstallKey,
                                         &detail);
    switch (outcome) {
        case imfw::rose_symbol::CleanupOutcome::Cleaned:
            if (owned) {
                std::fwprintf(stdout,
                              L"[tsfu] bundled RoseSymbol soft-keyboard font "
                              L"removed\n");
            } else {
                std::fwprintf(stdout,
                              L"[tsfu] RoseSymbol font left untouched (not "
                              L"installed by this package)\n");
            }
            break;
        case imfw::rose_symbol::CleanupOutcome::DeferredToReboot:
            std::fwprintf(stdout,
                          L"[tsfu] bundled RoseSymbol font is in use; it will "
                          L"disappear after a reboot\n");
            break;
        case imfw::rose_symbol::CleanupOutcome::Failed:
            std::fwprintf(stderr,
                          L"[tsfu] bundled RoseSymbol cleanup failed: %ls\n",
                          detail.empty() ? L"unknown error" : detail.c_str());
            break;
    }
}

int ensure_bridge_component() {
    wchar_t src[MAX_PATH]{};
    if (!source_path(kBridgeFileName, src, MAX_PATH) ||
        GetFileAttributesW(src) == INVALID_FILE_ATTRIBUTES) {
        if (msctfime_inquire_unicode()) {
            std::fwprintf(stdout,
                          L"[tsf] System32\\msctfime.ime already reports "
                          L"IME_PROP_UNICODE; no bridge needed\n");
            return kOk;
        }
        std::fwprintf(stderr,
                      L"[tsf] %ls is not next to this exe: 0804 will not load "
                      L"on an image whose\n"
                      L"      System32\\msctfime.ime predates the "
                      L"IME_PROP_UNICODE fix (DEF-015).\n",
                      kBridgeFileName);
        return kOk;
    }
    const int copied = tip_copy_one(kBridgeFileName);
    if (copied != kOk) return copied;
    const int verified = tip_verify_copy(kBridgeFileName);
    if (verified != kOk) return verified;

    std::wstring current;
    bool present = false;
    if (read_sz_value(HKEY_LOCAL_MACHINE, kImeKey, L"IME File", &current,
                      &present)) {
        std::wstring recorded;
        if (!read_tip_state(kBridgeBackupValue, &recorded)) {
            write_tip_state(kBridgeBackupValue, present ? current : kValueAbsent);
        }
    }
    if (!write_sz_value(HKEY_LOCAL_MACHINE, kImeKey, L"IME File",
                        kBridgeFileName)) {
        log_error(L"cannot point IMM\\IME File at the bridge component",
                  GetLastError());
        return kRegError;
    }
    write_tip_state(kBridgeWrittenValue, L"1");
    std::fwprintf(stdout,
                  L"[tsf] IMM\\IME File -> %ls (patched bridge; the image's "
                  L"msctfime.ime lacks\n"
                  L"      IME_PROP_UNICODE for 0804, DEF-015)\n",
                  kBridgeFileName);
    return kOk;
}

int restore_bridge_component() {
    std::wstring written;
    if (!read_tip_state(kBridgeWrittenValue, &written) || written != L"1") {
        return kOk;
    }
    std::wstring backup;
    const bool has = read_tip_state(kBridgeBackupValue, &backup);
    if (has && !backup.empty() && backup != kValueAbsent) {
        write_sz_value(HKEY_LOCAL_MACHINE, kImeKey, L"IME File", backup);
        std::fwprintf(stdout, L"[tsfu] IMM\\IME File restored to %ls\n",
                      backup.c_str());
    } else {
        delete_sz_value(HKEY_LOCAL_MACHINE, kImeKey, L"IME File");
        std::fwprintf(stdout, L"[tsfu] IMM\\IME File value removed\n");
    }
    wchar_t dst[MAX_PATH]{};
    if (system_path(kBridgeFileName, dst, MAX_PATH)) {
        Wow64RedirectionScope native_view;
        if (!DeleteFileW(dst)) {
            const DWORD error = GetLastError();
            if ((error == ERROR_SHARING_VIOLATION ||
                 error == ERROR_ACCESS_DENIED) &&
                MoveFileExW(dst, nullptr, MOVEFILE_DELAY_UNTIL_REBOOT)) {
                std::fwprintf(stdout,
                              L"[tsfu] %ls is in use; it will disappear after "
                              L"a reboot\n",
                              dst);
            }
        }
    }
    return kOk;
}

int install_tip(bool make_default) {
    const rospinyin::installer::PackageState imm_state{imm_package_present(),
                                          false};
    if (!rospinyin::installer::should_install_tip(imm_state)) {
        std::fwprintf(stderr,
                      L"[error] the IMM package (rospinyin.ime) is installed.\n"
                      L"        A layout and a TIP on the same 0804 are "
                      L"mutually exclusive.\n"
                      L"        Run /u first, then /tsf.\n");
        return kRegError;
    }

    for (const wchar_t* name :
         {tip::kTipDllFileName, kDatFileName, kLexiconFileName,
          kUmodeFileName}) {
        const int copied = tip_copy_one(name);
        if (copied != kOk) return copied;
    }
    for (const wchar_t* name :
         {tip::kTipDllFileName, kDatFileName, kLexiconFileName,
          kUmodeFileName}) {
        const int verified = tip_verify_copy(name);
        if (verified != kOk) return verified;
    }

    wchar_t dll_path[MAX_PATH]{};
    if (!system_path(tip::kTipDllFileName, dll_path, MAX_PATH)) {
        return kIoError;
    }
    // Before regsvr32: the profile it registers points at this layout, and the
    // shell reads the key name to label the language.
    const int layout_key = ensure_chinese_layout_key();
    if (layout_key != kOk) return layout_key;

    const int registration = run_regsvr32(dll_path, false);
    if (registration != kOk) return registration;

    // Without this the TIP is registered and enumerable but never activated
    // (msctf picks the language's input method from the user profile).
    if (!add_user_input_method()) {
        log_error(L"cannot record the input method in the user profile",
                  GetLastError());
        return kRegError;
    }

    // Activation prerequisites (DEF-015/016). Both are idempotent and both
    // remember the previous state so /tsfu can put it back.
    const int bridge = ensure_bridge_component();
    if (bridge != kOk) return bridge;
    const int locale = ensure_user_locale();
    if (locale != kOk) return locale;

    if (make_default) {
        const int preload = apply_preload_default();
        if (preload != kOk) return preload;
    } else {
        std::fwprintf(stdout,
                      L"[tsf] default layout untouched. To activate the TIP "
                      L"automatically,\n"
                      L"      set Chinese (Simplified) as the active/default "
                      L"language, or run /tsfdefault.\n");
    }

    // R3: the TIP package is installed by the CLI (no GUI shell owns the font
    // here), so /tsf /tsfdefault install the bundled soft-keyboard font too.
    const int font = install_tip_font();
    if (font != kOk) return font;

    std::fwprintf(stdout,
                  L"[tsf] TIP installed: %ls + dat + lexicon in the native "
                  L"System32\n"
                  L"[tsf] reboot, then use Chinese (Simplified) in any TSF "
                  L"application\n",
                  dll_path);
    return kOk;
}

int uninstall_tip() {
    // Sample the font ownership before anything below touches the install
    // key; the marker lives in HKCU\SOFTWARE\RosPinyin\Install.
    const bool rose_owned = rospinyin::shared::rose::owned(
        rospinyin::shared::rose::kPinyinInstallKey);
    if (!tip_dll_present() && !tip_registered()) {
        // Idempotent: a previous /tsfu may have removed the package but left a
        // Preload backup if the restore was interrupted.
        restore_preload_default();
        restore_bridge_component();
        restore_user_locale();
        remove_chinese_layout_key();
        remove_tip_font(rose_owned);
        delete_tip_state();
        std::fwprintf(stdout, L"[tsfu] the TIP package is not installed\n");
        return kOk;
    }

    wchar_t dll_path[MAX_PATH]{};
    int result = kOk;
    if (system_path(tip::kTipDllFileName, dll_path, MAX_PATH) &&
        tip_dll_present()) {
        // Unregister before deleting the file: regsvr32 needs the image, and
        // leaving the CLSID behind would make the next /tsf load a missing
        // path.
        result = run_regsvr32(dll_path, true);
        if (result != kOk) {
            std::fwprintf(stderr,
                          L"[tsfu] unregister failed; the CLSID key may remain "
                          L"and must be removed manually\n");
        }
    }

    const int restored = restore_preload_default();
    if (restored != kOk && result == kOk) result = restored;

    // dat/lexicon/umode are shared with the IMM package. Removing them while
    // an IMM payload is present would break a working IME, so they stay in
    // that case.
    const bool imm_present = imm_package_present();
    for (const wchar_t* name :
         {tip::kTipDllFileName, kDatFileName, kLexiconFileName,
          kUmodeFileName}) {
        if (imm_present && name != tip::kTipDllFileName) continue;
        wchar_t dst[MAX_PATH]{};
        if (!system_path(name, dst, MAX_PATH)) continue;
        Wow64RedirectionScope native_view;
        if (!DeleteFileW(dst)) {
            const DWORD error = GetLastError();
            if ((error == ERROR_SHARING_VIOLATION ||
                 error == ERROR_ACCESS_DENIED) &&
                MoveFileExW(dst, nullptr, MOVEFILE_DELAY_UNTIL_REBOOT)) {
                std::fwprintf(stdout,
                              L"[tsfu] %ls is in use; it will disappear after "
                              L"a reboot\n",
                              dst);
            }
        }
        std::wcscat(dst, L".old");
        DeleteFileW(dst);
    }
    remove_chinese_layout_key();
    remove_user_input_method();
    restore_bridge_component();
    restore_user_locale();
    remove_tip_font(rose_owned);
    delete_tip_state();

    if (result == kOk) {
        std::fwprintf(stdout, L"[tsfu] TIP package removed\n");
    }
    return result;
}

void report_tip() {
    std::fwprintf(stdout, L"--- LiberNT TIP ---\n");
    wchar_t dll[MAX_PATH]{};
    if (system_path(tip::kTipDllFileName, dll, MAX_PATH)) {
        unsigned long long size = 0;
        {
            Wow64RedirectionScope native_view;
            if (file_size(dll, &size)) {
                std::fwprintf(stdout, L"tip dll       : present (%lu bytes)\n",
                              static_cast<unsigned long>(size));
            } else {
                std::fwprintf(stdout, L"tip dll       : MISSING\n");
            }
        }
    } else {
        std::fwprintf(stdout, L"tip dll       : <path error>\n");
    }
    std::fwprintf(stdout, L"tip CLSID     : %ls\n",
                  tip_registered() ? L"registered" : L"missing");
    {
        HKEY key = nullptr;
        const bool present =
            RegOpenKeyExW(HKEY_LOCAL_MACHINE, kChineseLayoutKey, 0,
                          KEY_QUERY_VALUE, &key) == ERROR_SUCCESS;
        if (key) RegCloseKey(key);
        const wchar_t* state = L"MISSING";
        if (present) {
            state = chinese_layout_key_created_by_us() ? L"present (ours)"
                                                       : L"present (system)";
        }
        std::fwprintf(stdout, L"layout 00000804: %ls\n", state);
    }

    std::vector<std::wstring> preload;
    if (read_preload(&preload)) {
        std::fwprintf(stdout, L"preload[1]    : %ls\n",
                      preload.empty() ? L"(empty)" : preload[0].c_str());
    } else {
        std::fwprintf(stdout, L"preload[1]    : <unreadable>\n");
    }
    std::wstring backup, written;
    if (has_preload_backup(&backup, &written)) {
        std::fwprintf(stdout, L"preload backup: %ls (our write: %ls)\n",
                      backup.c_str(), written.c_str());
    }
    std::fwprintf(stdout, L"imm package   : %ls\n",
                  imm_package_present()
                      ? L"present (the two packages are mutually exclusive)"
                      : L"absent");
    {
        std::wstring loc;
        bool found = false;
        read_sz_value(HKEY_CURRENT_USER, kInternationalKey, L"Locale", &loc,
                      &found);
        std::fwprintf(stdout, L"user locale   : %ls\n",
                      found ? loc.c_str() : L"<absent>");
    }
    {
        std::wstring ime;
        bool found = false;
        read_sz_value(HKEY_LOCAL_MACHINE, kImeKey, L"IME File", &ime, &found);
        std::fwprintf(stdout, L"IMM\\IME File  : %ls%ls\n",
                      found ? ime.c_str() : L"<absent>",
                      (found && _wcsicmp(ime.c_str(), kBridgeFileName) == 0)
                          ? L"  (our bridge)" : L"");
    }
    {
        const auto state = rospinyin::shared::rose::state(
            rospinyin::shared::rose::kPinyinInstallKey);
        const std::wstring label(imfw::rose_symbol::state_label(state));
        std::fwprintf(stdout, L"RoseSymbol    : %ls\n", label.c_str());
    }
    // P2: report whether the layout is loaded right now -- the diagnostic
    // that names the "already loaded" install failure mode before /step2
    // hits it.
    {
        HKL loaded = nullptr;
        if (rospinyin::installer::find_layout_by_ime_file(
                    kImeFileName, &loaded)) {
            std::fwprintf(stdout, L"ime layout    : loaded (%08X)\n",
                          hkl_to_uint(loaded));
        } else {
            std::fwprintf(stdout, L"ime layout    : not loaded\n");
        }
    }
}

int uninstall() {
    // DEF-011: sample RoseSymbol ownership BEFORE the HKCU install key is
    // deleted below — the marker lives inside that very key, so asking later
    // always answered "System" and silently left the font behind.
    const bool rose_font_owned = rospinyin::shared::rose::owned(
        rospinyin::shared::rose::kPinyinInstallKey);
    // Capture ownership before the HKCU install key is deleted below.
    const bool remove_font =
        rospinyin::installer::should_remove_droid_font(droid_state());
    // P2: the WenJin ownership bitmask no longer gates /u (uninstall never
    // removes WenJin fonts), so there is nothing to sample here. The marker
    // and /status reporting stay (see wenjin_font.hpp).
    HKL hkl = nullptr;
    if (load_hkl(&hkl) && hkl) {
        wchar_t sub[MAX_PATH]{};
        std::swprintf(sub, MAX_PATH, L"%ls\\%08X", kKeyboardLayouts,
                      hkl_to_uint(hkl));
        RegDeleteKeyW(HKEY_LOCAL_MACHINE, sub);
    }
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRegInstall, 0, KEY_WRITE, &key) ==
        ERROR_SUCCESS) {
        RegDeleteValueW(key, kRegHklValue);
        RegCloseKey(key);
    }
    RegDeleteKeyW(HKEY_CURRENT_USER, kRegInstall);

    // All four payload files, plus any stale .old left by a live replacement.
    // M4: the word list is removed symmetrically with ime/dat (owner decision
    // 2026-11-26) so a v0.2 uninstall leaves no orphaned dictionary.
    // P1: rospinyin-umode.dat is removed in the same sweep.
    for (const wchar_t* name :
         {kImeFileName, kDatFileName, kLexiconFileName, kUmodeFileName}) {
        wchar_t dst[MAX_PATH]{};
        if (!system_path(name, dst, MAX_PATH)) continue;
        if (!DeleteFileW(dst)) {
            const DWORD error = GetLastError();
            if ((error == ERROR_SHARING_VIOLATION ||
                 error == ERROR_ACCESS_DENIED) &&
                MoveFileExW(dst, nullptr, MOVEFILE_DELAY_UNTIL_REBOOT)) {
                std::fwprintf(stdout,
                              L"[uninstall] %ls is in use; it will disappear "
                              L"after a reboot.\n",
                              dst);
            }
        }
        std::wcscat(dst, L".old");
        DeleteFileW(dst);
    }
    // M6 start-menu entry: symmetric cleanup with the other files we own.
    wchar_t shortcut[MAX_PATH]{};
    if (shortcut_path(shortcut, MAX_PATH)) {
        DeleteFileW(shortcut);
    }

    // DEF-011: bundled RoseSymbol — the same rule as the Droid pack below.
    // Only a face this package installed is removed; a pre-existing
    // ROSESYM.TTF survives. A file GDI still maps is queued for deletion at
    // the next boot rather than being silently left behind. A font problem is
    // reported but never fails the IME uninstall (the IME is already gone).
    std::wstring rose_detail;
    const auto rose_outcome = rospinyin::shared::rose::uninstall(
        rose_font_owned, rospinyin::shared::rose::kPinyinInstallKey,
        &rose_detail);
    switch (rose_outcome) {
        case imfw::rose_symbol::CleanupOutcome::Cleaned:
            if (rose_font_owned) {
                std::fwprintf(stdout,
                              L"[uninstall] bundled RoseSymbol font removed\n");
            } else {
                std::fwprintf(stdout,
                              L"[uninstall] RoseSymbol left untouched (not "
                              L"installed by this package)\n");
            }
            break;
        case imfw::rose_symbol::CleanupOutcome::DeferredToReboot:
            std::fwprintf(stdout,
                          L"[uninstall] bundled RoseSymbol font is in use; it "
                          L"will disappear after a reboot.\n");
            break;
        case imfw::rose_symbol::CleanupOutcome::Failed:
            std::fwprintf(stderr,
                          L"[uninstall] bundled RoseSymbol cleanup failed: %ls\n",
                          rose_detail.empty() ? L"unknown error"
                                              : rose_detail.c_str());
            break;
    }

    // The fallback chain goes first: removing the file while a family still
    // chains it leaves GDI pointing at a name that no longer resolves.
    fontlink_remove();

    // Optional nightly font pack: symmetric cleanup only when we installed it.
    if (remove_font) {
        HKEY fonts = nullptr;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,
                          rospinyin::installer::kFontsKey, 0, KEY_WRITE,
                          &fonts) == ERROR_SUCCESS) {
            RegDeleteValueW(fonts, rospinyin::installer::kDroidFontValue);
            RegCloseKey(fonts);
        }
        wchar_t font[MAX_PATH]{};
        if (droid_font_path(font, MAX_PATH) &&
            GetFileAttributesW(font) != INVALID_FILE_ATTRIBUTES) {
            // GDI keeps the file mapped while any chained family uses it, so a
            // plain delete fails with ACCESS_DENIED. Silently leaving it made a
            // later /status call our own leftover a "system font" (2026-12-14,
            // 6084). Queue the delete for the next boot and say so.
            if (!DeleteFileW(font)) {
                const DWORD error = GetLastError();
                if ((error == ERROR_SHARING_VIOLATION ||
                     error == ERROR_ACCESS_DENIED) &&
                    MoveFileExW(font, nullptr, MOVEFILE_DELAY_UNTIL_REBOOT)) {
                    std::fwprintf(stdout,
                                  L"[uninstall] DROID.TTF is mapped by GDI; it "
                                  L"will disappear after a reboot.\n");
                } else {
                    std::fwprintf(stderr,
                                  L"[uninstall] cannot remove DROID.TTF "
                                  L"(err=%lu): %ls\n",
                                  error, font);
                }
            }
        }
        HKEY own = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, kRegInstall, 0, KEY_WRITE,
                          &own) == ERROR_SUCCESS) {
            RegDeleteValueW(own, rospinyin::installer::kDroidOwnedValue);
            RegCloseKey(own);
        }
        std::fwprintf(stdout,
                      L"[uninstall] optional Droid font pack removed\n");
    } else {
        std::fwprintf(stdout,
                      L"[uninstall] Droid font left untouched (not installed "
                      L"by this package)\n");
    }
    // P2 (owner decision 2027-01-01): uninstall never removes WenJin fonts.
    // The P10 per-plane ownership removal rule is retired for /u; every
    // plane on disk survives and says so. Reporting is kept explicit because
    // silent survival is how DEF-011 hid for two rounds.
    {
        namespace font = rospinyin::installer;
        const unsigned present = wenjin_present_mask();
        for (unsigned i = 0; i < font::kWenjinPlaneCount; ++i) {
            if ((present & font::wenjin_bit(i)) != 0) {
                std::fwprintf(stdout,
                              L"[uninstall] WenJin %ls left untouched "
                              L"(uninstall never removes WenJin fonts)\n",
                              font::kWenjinPlanes[i].tag);
            }
        }
    }
    // Deliberately no preload-list cleanup: we never wrote one.
    std::fwprintf(stdout, L"[uninstall] done\n");
    return kOk;
}

int install_all() {
    const int rc1 = step1_copy_payload();
    if (rc1) return rc1;
    const int rc2 = step2_install_layout();
    if (rc2) return rc2;
    const int rc3 = step3_layout_text();
    if (rc3) return rc3;
    const int rc4 = step4_display_name();
    if (rc4) return rc4;
    // M6: the third settings entry. A failure here is reported but does not
    // roll back a working layout registration.
    return create_start_menu_shortcut();
}

void usage() {
    std::fwprintf(stdout,
        L"RosPinyin installer (M4)\n"
        L"  /step1   copy ime + dat + lexicon + umode into system32 (size + SHA-256),\n"
        L"           install the bundled soft-keyboard font\n"
        L"  /step2   close a loaded RosPinyin layout (P2), ImmInstallIMEW, record\n"
        L"           the dynamic HKL\n"
        L"  /step3   write Layout Text\n"
        L"  /step4   write Layout Display Name\n"
        L"  /step5   create the start-menu settings shortcut\n"
        L"  /settings  open the IME settings dialog (after /step2)\n"
        L"  /i       all steps at once (Windows reference machine ONLY)\n"
        L"  /status  show payload / lexicon hash / HKL / layout / font state\n"
        L"  /u       uninstall\n"
        L"  /fontinstall <DROID.TTF>  optional nightly font pack "
        L"(copies + FontLink)\n"
        L"  /fontinstall <dir>        optional WenJin 3-plane pack "
        L"(all-or-nothing)\n"
        L"  /tsf     install the LiberNT TIP (amd64: rospinyin-tip.dll + "
        L"dat + lexicon + RoseSymbol font)\n"
        L"  /tsfdefault  same, and make Chinese (Simplified) the default "
        L"layout (backs up the list)\n"
        L"  /tsfu    uninstall the TIP and restore the previous layout list\n"
        L"On ReactOS run /step1../step4 separately and reboot after each.\n"
        L"The TIP and IMM packages are mutually exclusive; this tool never\n"
        L"selects a default layout except /tsfdefault, which the user asks for.\n");
}

}  // namespace

// wmain is the Unicode entry point: MinGW needs -municode (set in
// CMakeLists.txt); MSVC supports it natively. On Linux this is a plain
// function used only by the host-side syntax check.
int wmain(int argc, wchar_t** argv) {
    const bool font_install_cmd =
        argc == 3 && std::wcscmp(argv[1], L"/fontinstall") == 0;
    if (argc != 2 && !font_install_cmd) {
        usage();
        return kBadArgs;
    }
    const wchar_t* cmd = argv[1];
    if (std::wcscmp(cmd, L"/step1") == 0) return step1_copy_file();
    if (std::wcscmp(cmd, L"/step2") == 0) return step2_install_layout();
    if (std::wcscmp(cmd, L"/step3") == 0) return step3_layout_text();
    if (std::wcscmp(cmd, L"/step4") == 0) return step4_display_name();
    if (std::wcscmp(cmd, L"/step5") == 0) return create_start_menu_shortcut();
    if (std::wcscmp(cmd, L"/settings") == 0) return open_settings();
    if (std::wcscmp(cmd, L"/i") == 0) return install_all();
    if (std::wcscmp(cmd, L"/status") == 0) return show_status();
    if (std::wcscmp(cmd, L"/u") == 0) return uninstall();
    if (std::wcscmp(cmd, L"/tsf") == 0) return install_tip(false);
    if (std::wcscmp(cmd, L"/tsfdefault") == 0) return install_tip(true);
    if (std::wcscmp(cmd, L"/tsfu") == 0) return uninstall_tip();
    if (font_install_cmd) return font_install(argv[2]);
    usage();
    return kBadArgs;
}
