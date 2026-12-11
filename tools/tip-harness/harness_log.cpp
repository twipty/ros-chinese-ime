// RosPinyin TIP harness - three-field log (TAG|key|value) and failure counter
// SPDX-License-Identifier: MIT
//
// Why this exists: the whole LiberNT T0 round stalled on "we cannot see where
// it breaks". Notepad shows the final character or nothing at all; it never
// shows whether the key reached the edit control, whether IMM32 got a context,
// or whether msctfime created a ThreadMgr. This file is the single sink for
// those observations so that one grep on harness.log answers "which of the
// eight steps is dead".
//
// Line format is fixed: TAG|key|value, one line per observation, ASCII only.
// Values are sanitised (newlines and pipes become '_') because a broken line
// silently breaks every downstream grep and the JSON summary built from it.
//
// The shared entry points below are declared per translation unit instead of
// from a header on purpose: the S1 manifest pinned the harness to eleven files
// and a header would be the twelfth. A drifted signature is not silent - the
// C++ mangled name would fail to link.

#include <windows.h>

#include <cstdarg>
#include <cstdio>

namespace {

FILE* g_log = nullptr;
wchar_t g_path[MAX_PATH] = L"";
int g_fails = 0;

// One line, never more: truncate rather than wrap, and fold the two characters
// that would break the three-field structure.
//
// The loop keeps two spare cells, not one: one for the '~' marker and one for
// the terminator. The previous form (`i + 1 < cap` in both the loop and the
// marker test) made the two conditions mutually exclusive, so the marker was
// dead code and a truncated value looked exactly like a short one.
void sanitize(const char* in, char* out, size_t cap) {
    if (cap == 0) return;
    if (cap == 1) { out[0] = 0; return; }
    size_t i = 0;
    for (; in != nullptr && *in != 0 && i + 2 < cap; ++in) {
        char c = *in;
        if (c == '\r' || c == '\n' || c == '|' || c == '\t') c = '_';
        out[i++] = (c < 0x20) ? '.' : c;
    }
    if (in != nullptr && *in != 0) out[i++] = '~';
    out[i] = 0;
}

void emit(const char* tag, const char* key, const char* value) {
    char clean[480];
    sanitize(value, clean, sizeof(clean));
    if (g_log != nullptr) {
        std::fprintf(g_log, "%s|%s|%s\n", tag, key, clean);
        // Flushed per line: a guest crash must not take the last observation
        // with it, and that last line is usually the one that names the bug.
        std::fflush(g_log);
    }
    std::fprintf(stderr, "%s|%s|%s\n", tag, key, clean);
}

}  // namespace

// Forward declaration: rp_h_open_log reports a failed open through rp_h_fail,
// which is defined further down with the rest of the shared entry points.
void rp_h_fail(const char* step, const char* fmt, ...);

// Null path means "harness.log next to the executable": the guest copies the
// exe to C:\ and runs it from there, so the log lands beside it without the
// caller having to know the working directory.
void rp_h_open_log(const wchar_t* path) {
    if (path != nullptr && path[0] != 0) {
        wcsncpy(g_path, path, MAX_PATH - 1);
        g_path[MAX_PATH - 1] = 0;
    } else {
        wchar_t exe[MAX_PATH] = L"";
        DWORD n = GetModuleFileNameW(nullptr, exe, MAX_PATH);
        wchar_t* slash = (n > 0) ? wcsrchr(exe, L'\\') : nullptr;
        if (slash != nullptr) {
            *(slash + 1) = 0;
            wcsncpy(g_path, exe, MAX_PATH - 1);
        } else {
            wcsncpy(g_path, L".\\", MAX_PATH - 1);
        }
        g_path[MAX_PATH - 1] = 0;
        wcscat(g_path, L"harness.log");
    }
    g_log = _wfopen(g_path, L"wb");
    if (g_log == nullptr) {
        // The exe is built as a GUI subsystem binary, so stderr goes nowhere on
        // the guest: without this FAIL the run ends with exit code 0 and a
        // zero-byte log, and run-on-guest.sh only times out later at the FTP
        // step -- which reads like "the tool ran but the platform says nothing".
        rp_h_fail("log_open", "cannot open %ls err=%lu", g_path,
                  static_cast<unsigned long>(GetLastError()));
    }
}

const wchar_t* rp_h_log_path(void) { return g_path; }

void rp_h_log(const char* tag, const char* key, const char* value) {
    emit(tag, key, value == nullptr ? "" : value);
}

void rp_h_logf(const char* tag, const char* key, const char* fmt, ...) {
    char buf[400];
    va_list ap;
    va_start(ap, fmt);
    _vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    buf[sizeof(buf) - 1] = 0;
    emit(tag, key, buf);
}

// Diagnostics prefer "record and continue" over fast failure: the value of this
// tool is the whole chain, so one dead step must not hide the steps after it.
void rp_h_fail(const char* step, const char* fmt, ...) {
    char buf[400];
    va_list ap;
    va_start(ap, fmt);
    _vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    buf[sizeof(buf) - 1] = 0;
    ++g_fails;
    emit("FAIL", step, buf);
}

int rp_h_fail_count(void) { return g_fails; }

void rp_h_close_log(void) {
    if (g_log != nullptr) {
        std::fflush(g_log);
        std::fclose(g_log);
        g_log = nullptr;
    }
}
