// imfw — reusable IMM32 input-method framework for ReactOS
// SPDX-License-Identifier: MIT
//
// A0-2: the Win32 implementation of imfw::Port. Everything OS-shaped that
// used to live in the public trace_stamp.hpp (or be called ad-hoc from the
// trace channel and the data source) now has one owner here. A second
// frontend (Haiku add-on, TSF TIP) supplies its own translation unit.
//
// This file is deliberately not linked into the host test build: host tests
// construct a TraceClock by hand and only exercise the pure formatters.

#include <imfw/port.hpp>
#include <imfw/trace_stamp.hpp>

#include <windows.h>

#include <cstring>
#include <string>

namespace imfw {
namespace {

class Win32Mutex final : public Mutex {
public:
    Win32Mutex() { InitializeCriticalSection(&cs_); }
    ~Win32Mutex() override { DeleteCriticalSection(&cs_); }

    void lock() override { EnterCriticalSection(&cs_); }
    void unlock() override { LeaveCriticalSection(&cs_); }

private:
    CRITICAL_SECTION cs_;
};

class Win32Port final : public Port {
public:
    TraceClock trace_clock() const override {
        SYSTEMTIME now;
        GetLocalTime(&now);
        TraceClock out;
        out.hour = now.wHour;
        out.minute = now.wMinute;
        out.second = now.wSecond;
        out.milliseconds = now.wMilliseconds;
        out.ticks = static_cast<unsigned long>(GetTickCount());
        return out;
    }

    void log_line(const char* line) const override {
        if (line == nullptr || *line == '\0') return;
        const HANDLE file = CreateFileA(trace::kTracePath, FILE_APPEND_DATA,
                                        FILE_SHARE_READ | FILE_SHARE_WRITE,
                                        nullptr, OPEN_ALWAYS,
                                        FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) return;
        // FILE_APPEND_DATA alone was not enough: a run that should have
        // produced three lines left only the last one. Seek explicitly.
        SetFilePointer(file, 0, nullptr, FILE_END);
        DWORD written = 0;
        WriteFile(file, line, static_cast<DWORD>(std::strlen(line)), &written,
                  nullptr);
        CloseHandle(file);
    }

    std::string system_data_dir() const override {
        wchar_t dir[MAX_PATH]{};
        const UINT n = GetSystemDirectoryW(dir, MAX_PATH);
        if (n == 0 || n >= MAX_PATH) return {};
        std::wstring wide(dir);
        std::string out;
        out.reserve(wide.size());
        for (const wchar_t c : wide) {
            out.push_back(c <= 0x7F ? static_cast<char>(c) : '?');
        }
        return out;
    }

    std::unique_ptr<Mutex> make_mutex() const override {
        return std::unique_ptr<Mutex>(new Win32Mutex());
    }
};

}  // namespace

const Port& port() {
    static const Win32Port instance;
    return instance;
}

}  // namespace imfw
