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
//   /step2  ImmInstallIMEW -> dynamic HKL, save it    (system writes its key)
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

#include <windows.h>
#include <imm.h>
#include "droid_font.hpp"
// P10: the WenJin three-plane pack. Same shape as droid_font.hpp (OS-free
// table + pure decisions); a separate header because the two packs follow
// different ownership rules (see its file comment).
#include "wenjin_font.hpp"
// M4: SHA-256 for the install-time word-list check. payload_blob.hpp holds
// only the algorithm (no embedded payload bytes) so including it cannot bloat
// this CLI with the 27 MB generated macro. lexicon_guard.hpp is the single
// source of the pinned size/hash shared with the IME loader and CI.
#include "payload_blob.hpp"
// DEF-011: RoseSymbol cleanup needs metadata only (file name, registry value,
// ownership marker) — this header deliberately excludes the 221 KB glyph blob
// so the CLI stays small.
#include "rose_symbol_cleanup.hpp"
#include <rospinyin/lexicon_guard.hpp>
#include <cstdint>
#include <cstdio>
#include <cwchar>
#include <initializer_list>
#include <string>
#include <vector>

namespace {

constexpr wchar_t kImeFileName[]     = L"rospinyin.ime";
constexpr wchar_t kDatFileName[]     = L"rospinyin.dat";
constexpr wchar_t kLexiconFileName[] = L"rospinyin-lexicon.dat";
constexpr wchar_t kLayoutText[]      = L"中文(简体) - RosPinyin";
constexpr wchar_t kKeyboardLayouts[] =
    L"SYSTEM\\CurrentControlSet\\Control\\Keyboard Layouts";
constexpr wchar_t kRegInstall[]      = L"SOFTWARE\\RosPinyin\\Install";
constexpr wchar_t kRegHklValue[]     = L"HKL";
constexpr wchar_t kLayoutDisplayName[] =
    L"@%SystemRoot%\\system32\\rospinyin.ime,-1024";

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
    const int ime = copy_one(kImeFileName);
    if (ime != kOk) return ime;
    const int dat = copy_one(kDatFileName);
    if (dat != kOk) return dat;
    // M4: the word list is mandatory; a missing or unreadable source is a
    // hard install failure, never a "single-character-only" half install.
    const int lex = copy_one(kLexiconFileName);
    if (lex != kOk) return lex;

    // Size check: a truncated copy (disk full, killed process) is worse than
    // a failed one because the IME then loads and misparses the table.
    for (const wchar_t* name :
         {kImeFileName, kDatFileName, kLexiconFileName}) {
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
        std::fwprintf(stdout, L"[step1] %ls verified (%lu bytes)\n", name,
                      static_cast<unsigned long>(a));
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
    // owned file (from our own optional pack) may be refreshed.
    if (GetFileAttributesW(dst) != INVALID_FILE_ATTRIBUTES && !droid_owned()) {
        std::fwprintf(stdout,
                      L"[fontinstall] system Droid font already present; "
                      L"not replacing it\n");
        return kVerifyFailed;
    }
    if (!CopyFileW(source, dst, FALSE)) {
        log_error(L"cannot copy DROID.TTF into the Fonts directory",
                  GetLastError());
        return kIoError;
    }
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
    HKEY own = nullptr;
    st = RegCreateKeyExW(HKEY_CURRENT_USER, kRegInstall, 0, nullptr,
                         REG_OPTION_NON_VOLATILE, KEY_WRITE, nullptr, &own,
                         nullptr);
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
    std::fwprintf(stdout,
                  L"[fontinstall] installed optional Droid font pack; "
                  L"reboot to render Chinese on nightly\n");
    return kOk;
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

int uninstall() {
    // DEF-011: sample RoseSymbol ownership BEFORE the HKCU install key is
    // deleted below — the marker lives inside that very key, so asking later
    // always answered "System" and silently left the font behind.
    const bool rose_font_owned = rospinyin::shared::rose::owned(
        rospinyin::shared::rose::kPinyinInstallKey);
    // Capture ownership before the HKCU install key is deleted below.
    const bool remove_font =
        rospinyin::installer::should_remove_droid_font(droid_state());
    // P10: the WenJin bitmask lives in the SAME HKCU key removed below, so it
    // must be sampled here for the same reason DEF-011 spelled out for
    // RoseSymbol -- asking after the delete always answers "nothing owned".
    const unsigned wenjin_owned = wenjin_owned_mask();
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

    // All three payload files, plus any stale .old left by a live replacement.
    // M4: the word list is removed symmetrically with ime/dat (owner decision
    // 2026-11-26) so a v0.2 uninstall leaves no orphaned dictionary.
    for (const wchar_t* name :
         {kImeFileName, kDatFileName, kLexiconFileName}) {
        wchar_t dst[MAX_PATH]{};
        if (!system_path(name, dst, MAX_PATH)) continue;
        if (!DeleteFileW(dst)) {
            const DWORD error = GetLastError();
            if (error == ERROR_SHARING_VIOLATION ||
                error == ERROR_ACCESS_DENIED) {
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
        if (droid_font_path(font, MAX_PATH)) {
            DeleteFileW(font);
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
    // P10: per plane, not all-or-nothing. A plane the user installed has no
    // bit set, keeps both its file and its Fonts value, and says so -- silent
    // survival is how DEF-011 hid for two rounds.
    {
        namespace font = rospinyin::installer;
        for (unsigned i = 0; i < font::kWenjinPlaneCount; ++i) {
            if (!font::should_remove_wenjin_plane(wenjin_owned, i)) {
                if ((wenjin_present_mask() & font::wenjin_bit(i)) != 0) {
                    std::fwprintf(stdout,
                                  L"[uninstall] WenJin %ls left untouched "
                                  L"(not installed by this package)\n",
                                  font::kWenjinPlanes[i].tag);
                }
                continue;
            }
            const std::wstring name = font::wenjin_reg_value_name(i);
            HKEY fonts = nullptr;
            if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, font::kFontsKey, 0,
                              KEY_WRITE, &fonts) == ERROR_SUCCESS) {
                RegDeleteValueW(fonts, name.c_str());
                RegCloseKey(fonts);
            }
            wchar_t path[MAX_PATH]{};
            if (wenjin_font_path(i, path, MAX_PATH)) {
                DeleteFileW(path);
            }
            std::fwprintf(stdout, L"[uninstall] WenJin %ls removed\n",
                          font::kWenjinPlanes[i].tag);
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
        L"  /step1   copy ime + dat + lexicon into system32 (size + SHA-256)\n"
        L"  /step2   ImmInstallIMEW, record the dynamic HKL\n"
        L"  /step3   write Layout Text\n"
        L"  /step4   write Layout Display Name\n"
        L"  /step5   create the start-menu settings shortcut\n"
        L"  /settings  open the IME settings dialog (after /step2)\n"
        L"  /i       all steps at once (Windows reference machine ONLY)\n"
        L"  /status  show payload / lexicon hash / HKL / layout / font state\n"
        L"  /u       uninstall\n"
        L"  /fontinstall <DROID.TTF>  optional nightly font pack\n"
        L"  /fontinstall <dir>        optional WenJin 3-plane pack "
        L"(all-or-nothing)\n"
        L"On ReactOS run /step1../step4 separately and reboot after each.\n"
        L"This tool never adds a default keyboard layout (M0 0xF4 red line).\n");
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
    if (font_install_cmd) return font_install(argv[2]);
    usage();
    return kBadArgs;
}
