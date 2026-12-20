// imfw — Haiku add-on timing probe (diagnostic only).
// SPDX-License-Identifier: MIT
//
// Compile-time-gated instrumentation for locating where the add-on stalls.
// With ROSPINYIN_TIMING undefined every macro expands to nothing (zero cost,
// zero behaviour change). With it defined, each probe stamps system_time()
// (microseconds) at each phase boundary:
//   * in the add-on (input_server) -> syslog, visible in the guest Terminal;
//   * in the test host (-DROSPINYIN_TIMING_STDOUT) -> stdout, so one run of
//     imhost prints everything in a single scrollback.
//
// Build flags:
//   add-on:  -DROSPINYIN_TIMING
//   imhost:  -DROSPINYIN_TIMING -DROSPINYIN_TIMING_STDOUT
// The test host compiles the SAME instrumented add-on objects (ime_addon.o,
// haiku_host.o, session_store_haiku.o); the STDOUT define only changes how the
// probe prints, from that one TU (imhost.cpp) -- the add-on objects still use
// syslog. To capture those in the same scrollback, run imhost under a shell
// that tails the log, or read both after the run (REPORT documents both).

#pragma once

#ifdef ROSPINYIN_TIMING

#include <OS.h>         // system_time()

#ifdef ROSPINYIN_TIMING_STDOUT
#include <cstdio>
#define TP_PRINT(fmt, ...) std::printf(fmt, ##__VA_ARGS__)
#else
#include <syslog.h>
#define TP_PRINT(fmt, ...) syslog(LOG_INFO, fmt, ##__VA_ARGS__)
#endif

namespace imfw {
namespace timing {

// A phase timer: stamps ENTER at construction, LEAVE <elapsed> us at
// destruction. A stall between two adjacent boundaries is directly visible.
class Phase {
public:
    explicit Phase(const char* label)
        : fLabel(label), fT0(system_time()) {
        TP_PRINT("rospinyin [TP] %s ENTER\n", fLabel);
    }
    ~Phase() {
        TP_PRINT("rospinyin [TP] %s LEAVE %lld us\n", fLabel,
                 static_cast<long long>(system_time() - fT0));
    }
    Phase(const Phase&) = delete;
    Phase& operator=(const Phase&) = delete;

private:
    const char* fLabel;
    bigtime_t fT0;
};

inline void mark(const char* label, bigtime_t since) {
    TP_PRINT("rospinyin [TP] %s @ %lld us\n", label,
             static_cast<long long>(system_time() - since));
}

}  // namespace timing
}  // namespace imfw

#define TP_CAT_IMPL(a, b) a##b
#define TP_CAT(a, b) TP_CAT_IMPL(a, b)
// Unique variable name per line, so multiple probes may share a scope.
#define TP_PHASE(label) imfw::timing::Phase TP_CAT(_tp_, __LINE__)(label)
#define TP_MARK(label, since) imfw::timing::mark(label, since)
#define TP_NOW() system_time()

#else  // ROSPINYIN_TIMING

#define TP_PHASE(label) ((void)0)
#define TP_MARK(label, since) ((void)0)
#define TP_NOW() ((bigtime_t)0)

#endif  // ROSPINYIN_TIMING
