// imfw — reusable IMM32 input-method framework for ReactOS
// SPDX-License-Identifier: MIT
//
// Shared timestamp formatter for the ROSPINYIN_TRACE channel.
//
// Why two clocks per line instead of one:
//   * wall clock (HH:MM:SS.mmm) is the only field that survives a reboot, and
//     the trace log is opened with OPEN_ALWAYS and never truncated — without
//     it, lines from two separate boots are indistinguishable;
//   * the tick count (+Nms since boot) needs no date arithmetic and stays
//     monotonic, so a delta between two lines is a subtraction. It is also
//     the same clock the host probes write, which is what lets a guest-side
//     probe call be lined up with a line the .ime wrote.
//
// A0-1: the formatter is now OS-free. It never calls GetLocalTime /
// GetTickCount and never includes <windows.h>; the caller passes a TraceClock
// that the platform's Port implementation filled. This is what lets a Haiku
// trace build compile the public header at all. The log *path* is likewise a
// platform decision (Port::log_line); kTracePath remains here only as the
// historical default string that X2-e6 pinned as the single formatter's
// companion, and Win32 clients still name it.
//
// No CRT: the format is a fixed width, so it is cheaper (and safer inside
// DllMain) to place the digits by hand than to reach for sprintf. Header-only
// and inline so every caller produces the same prefix without adding a source
// file to the .ime build.
#ifndef IMFW_TRACE_STAMP_HPP
#define IMFW_TRACE_STAMP_HPP

#include <imfw/port.hpp>

namespace imfw {
namespace trace {

// Historical default sink name. The value is data, not an OS call: a client
// may pass its own path to Port::log_line. Kept under the public header so
// the one-decimal-formatter contract (X2-d/X2-e6) has a single home. Outside
// the guard on purpose: the Win32 Port implementation needs the name even in
// a non-TRACE build, and a constexpr string has no OS dependency.
constexpr char kTracePath[] = "C:\\rospinyin-trace.log";

#if defined(ROSPINYIN_TRACE)

// Room needed by stamp(): "[" + "HH:MM:SS.mmm" (12) + " +" (2) + up to
// 10 digits + "ms]" (3) + " " (1) = 29. 32 keeps a byte of slack.
constexpr unsigned kStampRoom = 32;

inline unsigned put_two(char* out, unsigned len, unsigned value) {
    out[len] = static_cast<char>('0' + (value / 10) % 10);
    out[len + 1] = static_cast<char>('0' + value % 10);
    return len + 2;
}

inline unsigned put_three(char* out, unsigned len, unsigned value) {
    out[len] = static_cast<char>('0' + (value / 100) % 10);
    out[len + 1] = static_cast<char>('0' + (value / 10) % 10);
    out[len + 2] = static_cast<char>('0' + value % 10);
    return len + 3;
}

// The one decimal formatter of the trace channel (X2-d): DllMain, the
// timestamp prefix and the per-line builder all reach the same digits instead
// of each carrying a hand-written divide-by-ten loop that can disagree about
// zero or about running out of room.
//
// `cap` is what makes it safe to call next to a payload of unknown length: the
// digits are dropped rather than written past the end, exactly like the
// hand-written loop it replaced (which guarded `len + 2 < sizeof(out)`).
inline unsigned put_uint(char* out, unsigned len, unsigned cap,
                         unsigned long value) {
    char tmp[12];
    unsigned count = 0;
    do {
        tmp[count++] = static_cast<char>('0' + value % 10);
        value /= 10;
    } while (value != 0 && count < 11);
    while (count > 0 && len + 1 < cap) out[len++] = tmp[--count];
    return len;
}

// Appends "[HH:MM:SS.mmm +Nms] " from an explicit clock sample and returns
// the new length. When there is no room the buffer is returned untouched, so
// a full line degrades to the old "no stamp" shape instead of being written
// half a timestamp. The two-argument overload used by Win32 callers fetches
// the clock from the platform Port; core tests call the three-argument form
// with a fixed TraceClock so the host suite never needs an OS.
inline unsigned stamp(char* out, unsigned len, unsigned cap,
                      const TraceClock& clock) {
    if (len + kStampRoom > cap) return len;

    out[len++] = '[';
    len = put_two(out, len, clock.hour);
    out[len++] = ':';
    len = put_two(out, len, clock.minute);
    out[len++] = ':';
    len = put_two(out, len, clock.second);
    out[len++] = '.';
    len = put_three(out, len, clock.milliseconds);
    out[len++] = ' ';
    out[len++] = '+';
    len = put_uint(out, len, cap, clock.ticks);
    out[len++] = 'm';
    out[len++] = 's';
    out[len++] = ']';
    out[len++] = ' ';
    return len;
}

inline unsigned stamp(char* out, unsigned len, unsigned cap) {
    return stamp(out, len, cap, port().trace_clock());
}

#endif  // ROSPINYIN_TRACE

}  // namespace trace
}  // namespace imfw

#endif  // IMFW_TRACE_STAMP_HPP
