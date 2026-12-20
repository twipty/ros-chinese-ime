// imfw — reusable input-method framework for RosPinyin
// SPDX-License-Identifier: MIT
//
// A1-3: the Haiku implementation of imfw::Port. Everything OS-shaped that the
// core needs (clock, log sink, data directory, mutex) has one owner here,
// mirroring platform/win32/port_win32.cpp. A1 is an empty add-on probe: only
// this translation unit provides the single non-inline port() symbol, so the
// three A1 cpp files can be linked into an add-on without pulling in the
// imfw-engine core (all other port.hpp/host.hpp types are OS-free headers).
//
// Haiku API facts used here:
//   * system_time()  -> bigtime_t microseconds since boot (monotonic-ish tick)
//   * BLocker        -> a recursive-capable lock; used for the Mutex contract
//   * BPath(B_USER_DATA_DIRECTORY) -> per-user data dir for .dat/lexicon
//   * syslog(LOG_INFO) -> add-on-safe log sink (B_LOG is not a Haiku API)
// Startup red line (plan §5 A1 / §8 risk 7): InitCheck() must not touch
// Media/Network. Port itself only does clock + string + path looks, all safe
// at add-on load time.

#include <imfw/port.hpp>
#include <imfw/trace_stamp.hpp>

#include <FindDirectory.h>
#include <Locker.h>
#include <OS.h>         // system_time() -- the monotonic tick source
#include <Path.h>
#include <SupportDefs.h>
#include <sys/time.h>   // gettimeofday() for the wall-clock part of TraceClock
#include <syslog.h>     // syslog() is the add-on-safe log sink (B_LOG is not an API)

#include <cstdio>
#include <string>

namespace imfw {
namespace {

class HaikuMutex final : public Mutex {
public:
    HaikuMutex() : locker_("rospinyin mutex") {}
    ~HaikuMutex() override = default;

    void lock() override { locker_.Lock(); }
    void unlock() override { locker_.Unlock(); }

private:
    BLocker locker_;
};

class HaikuPort final : public Port {
public:
    TraceClock trace_clock() const override {
        TraceClock out;
        timeval tv{};
        if (gettimeofday(&tv, nullptr) == 0) {
            tm local{};
            const time_t sec = static_cast<time_t>(tv.tv_sec);
            if (localtime_r(&sec, &local) != nullptr) {
                out.hour = static_cast<unsigned>(local.tm_hour);
                out.minute = static_cast<unsigned>(local.tm_min);
                out.second = static_cast<unsigned>(local.tm_sec);
            }
            out.milliseconds = static_cast<unsigned>(tv.tv_usec / 1000);
        }
        // system_time() is microseconds; the core only prints ticks as an
        // integer, so the exact unit is a platform detail. Convert to ms to
        // keep the field in the same range as Win32 GetTickCount().
        out.ticks = static_cast<unsigned long>(system_time() / 1000);
        return out;
    }

    void log_line(const char* line) const override {
        if (line == nullptr || *line == '\0') return;
        // syslog() is safe from an add-on loaded into input_server. A1 uses it
        // as the observable proof that Filter() received B_KEY_DOWN.
        syslog(LOG_INFO, "rospinyin: %s", line);
    }

    std::string system_data_dir() const override {
        BPath path;
        if (find_directory(B_USER_DATA_DIRECTORY, &path) != B_OK) return {};
        if (path.Append("rospinyin") != B_OK) return {};
        return std::string(path.Path());
    }

    std::unique_ptr<Mutex> make_mutex() const override {
        return std::unique_ptr<Mutex>(new HaikuMutex());
    }
};

}  // namespace

const Port& port() {
    static const HaikuPort instance;
    return instance;
}

}  // namespace imfw
