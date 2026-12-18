// imfw — reusable IMM32 input-method framework for ReactOS
// SPDX-License-Identifier: MIT
//
// X3-b (P1): per-session UI state.
//
// Before this header the window-operation counters and the geometry snapshot the
// diagnostic trace reads back lived in two function-local singletons
// (`ui_runtime()` in ui_window.cpp, `ui_feedback()` in ime_ui.cpp). On Win32 one
// IME DLL is loaded once per process and `imfw-engine` is STATIC, so those
// singletons were already isolated per module; what stayed shared was the
// "one module, many sessions" case (a frontend such as Haiku's input_server
// serving every application from one process), where application A's popup
// geometry would land in application B's snapshot.
//
// A session now owns a UiSessionContext and reaches both through it. The two
// pointers default to the process instances so the single-IME Win32 product
// behaves exactly as before — the two frozen read-back accessors
// (`UiLastGeometry()`, `ui::ui_stats()`) take no context and must keep reading
// what they always read. A frontend that hosts several sessions assigns its own
// UiFeedback / UiRuntime storage per session instead of sharing these.
//
// Width discipline: this header is compiled by the x64 preset too. Never assume
// 4-byte pointers or handles — store handles as HWND/HINSTANCE (or
// std::uintptr_t when a comparison needs an integer), and parameterise any size
// assertion as sizeof(void*) rather than a literal.

#ifndef IMFW_WIN32_UI_SESSION_CONTEXT_HPP_
#define IMFW_WIN32_UI_SESSION_CONTEXT_HPP_

#include "candidate_window.h"
#include "composition_window.h"
#include "ime_ui.h"           // imfw::UiGeometry
#include "soft_keyboard.h"
#include "toolbar_window.h"
#include "ui_window.h"        // imfw::ui::UiStats, UiWindow

#include <windows.h>

#include <set>
#include <string>

namespace imfw {
namespace ui {

// One snapshot of what the composition/candidate popups ended up with, plus
// where the anchor came from. Written once per placement, read back by the
// diagnostic trace (UiLastGeometry). anchor_from_caret is 0 only when no caret
// position (IMR_QUERYCHARPOSITION or GetCaretPos) was available and the mouse
// position was used instead; see ime_ui.h for the value table.
struct UiFeedback {
    UiGeometry last_geometry = {};
    int anchor_from_caret = 0;
};

// Per-process window-class registry. CRITICAL_SECTION instead of std::mutex
// keeps libwinpthread out of the IME PE (see session_store.cpp); a set keyed by
// class name lets two assembled IME DLLs (distinct Scheme class names) coexist
// in one process.
//
// Registration is process-scoped by definition: RegisterClassExW reserves the
// name for the whole process, so a second runtime registering the same name
// fails. Kept in the process runtime on purpose (see RegisterUiWindowClass).
class WindowRegistry {
public:
    WindowRegistry() { InitializeCriticalSection(&cs_); }
    ~WindowRegistry() { DeleteCriticalSection(&cs_); }

    bool register_once(HINSTANCE inst, const wchar_t* class_name) {
        EnterCriticalSection(&cs_);
        bool result = true;
        if (seen_.insert(std::wstring(class_name)).second) {
            WNDCLASSEXW wc{};
            wc.cbSize = sizeof(wc);
            wc.style = 0;
            wc.lpfnWndProc = &UiWindow::wnd_proc;
            wc.hInstance = inst;
            wc.hbrBackground = nullptr;
            wc.lpszMenuName = nullptr;
            wc.lpszClassName = class_name;
            result = RegisterClassExW(&wc) != 0;
        }
        LeaveCriticalSection(&cs_);
        return result;
    }

private:
    WindowRegistry(const WindowRegistry&) = delete;
    WindowRegistry& operator=(const WindowRegistry&) = delete;

    CRITICAL_SECTION cs_;
    std::set<std::wstring> seen_;
};

struct UiRuntime {
    WindowRegistry registry;  // process-scoped on Win32, see above
    UiStats stats;            // per session once a context owns its own runtime
};

// The process instances. They exist for the two context-free read-back
// accessors and for the single-session product path; new code goes through a
// UiSessionContext instead of reaching for these.
UiRuntime& default_ui_runtime();
UiFeedback& default_ui_feedback();

// Everything one IME session owns on screen: the IMM32 context it serves, the
// four popups, the anchor captured at composition start, and the two state
// pointers above. Moved out of ime_ui.cpp's anonymous namespace so a second
// frontend (and the host test) can hold one.
struct UiSessionContext {
    rpimm::InputContext himc = nullptr;
    CompositionWindow composition;
    CandidateWindow candidates;
    ToolbarWindow toolbar;
    SoftKeyboardWindow keyboard;
    // Anchor captured once when a composition starts. Moving the popups on
    // every keystroke (caret + measured width) is what made them crawl across
    // the screen while typing and jump while paging.
    POINT anchor = {0, 0};
    bool anchored = false;
    bool flip = false;  // caret too close to the bottom: draw above it
    // What the toolbar is currently showing. The label carries fOpen and
    // fOpen moves with no window message to tell us, so the painted value is
    // remembered here: that is what makes the per-key sync a bool compare
    // instead of a repaint.
    bool toolbar_open = true;
    bool toolbar_full = false;
    bool toolbar_shown = false;
    // Per-session state; defaults keep the process behaviour bit-identical.
    UiFeedback* feedback = &default_ui_feedback();
    UiRuntime* runtime = &default_ui_runtime();
    // Non-IMM32 frontend toolbar bridge (TSF TIP); all-null fields = the
    // IMM32 path (see ime_ui.h).
    UiToolbarBridge toolbar_bridge{nullptr, nullptr, nullptr, nullptr};
};

// Point ctx's four popups at ctx->runtime so their counters land in the
// session's stats instead of the process instance. Call right after the context
// is constructed (or after replacing `runtime`).
void bind_ui_runtime(UiSessionContext& ctx);

// The single writer of UiFeedback::last_geometry: records the placement
// place_windows() just applied, so the trace can answer "where did the box go".
void ui_record_popup_geometry(UiSessionContext& ctx, int x, int comp_y,
                              int cand_y, const POINT& anchor);

}  // namespace ui
}  // namespace imfw

#endif  // IMFW_WIN32_UI_SESSION_CONTEXT_HPP_
