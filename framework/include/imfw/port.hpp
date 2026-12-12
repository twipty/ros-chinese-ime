// imfw — reusable IMM32 input-method framework for ReactOS
// SPDX-License-Identifier: MIT
//
// A0-2: narrow platform services for imfw-core. The core must not name an
// OS header or an OS constant; everything platform-shaped goes through this
// interface. Implementations live under platform/<os>/ so a second frontend
// (Haiku add-on, TSF TIP) can provide its own without touching the engine.
//
// Header-only, pure C++17: no <windows.h>, no Haiku kit headers. The single
// non-inline declaration is port(), implemented exactly once per platform
// target; core translation units link against whichever platform they are
// built for. Host-side unit tests do not call port() (they call the pure
// formatters with an explicit TraceClock), so Linux CI stays OS-free.
// status: candidate — platform port; will not narrow before X4 frontend replacement

#pragma once

#include <cstdint>
#include <memory>
#include <string>

namespace imfw {

// Wall clock + monotonic tick sample. Pure data: a platform implementation
// fills it once and the core formats it without knowing where it came from.
// milliseconds is 0..999; ticks is a platform counter (GetTickCount on
// Win32, system_time() on Haiku) and is only ever printed as an integer.
struct TraceClock {
    unsigned hour = 0;
    unsigned minute = 0;
    unsigned second = 0;
    unsigned milliseconds = 0;
    unsigned long ticks = 0;
};

// Minimal mutex contract. Returned by Port::make_mutex(); implementors use
// the platform primitive that keeps libwinpthread out of the IME PE
// (CRITICAL_SECTION on Win32, BLocker on Haiku).
class Mutex {
public:
    virtual ~Mutex() = default;
    virtual void lock() = 0;
    virtual void unlock() = 0;
};

// The platform services imfw-core needs. Kept deliberately small: adding a
// method means every platform must answer it, so each new method must earn
// its place. A1 (Haiku) implements the same interface with kit calls.
class Port {
public:
    virtual ~Port() = default;

    // Local wall clock + monotonic tick count, for the trace prefix.
    virtual TraceClock trace_clock() const = 0;

    // Append one already-formatted line to the platform's log sink.
    virtual void log_line(const char* line) const = 0;

    // Directory where read-only data files (.dat, lexicon) are installed.
    virtual std::string system_data_dir() const = 0;

    // A fresh platform mutex; ownership stays with the caller.
    virtual std::unique_ptr<Mutex> make_mutex() const = 0;
};

// Implemented once per platform target. Not called by host-side unit tests.
const Port& port();

}  // namespace imfw
