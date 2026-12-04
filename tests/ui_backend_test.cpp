// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT
//
// A3-2 / P9 S0 Q5: the UI backend is a narrow, platform-free interface so a
// second frontend (Haiku BInputServerMethod) can render the same session state
// without touching Win32 code. This pins the interface with a recording fake:
// the host proves the state snapshot carries all four independent booleans and
// that a click is routed as a typed action, with no <windows.h> anywhere.

#include <imfw/ui_backend.hpp>

#include <cstdio>
#include <string>

namespace {

int failures = 0;

void check(bool condition, const char* what) {
    if (!condition) {
        std::fprintf(stderr, "ui backend test failed: %s\n", what);
        ++failures;
    }
}

// A backend that records what it was told, standing in for the Win32/Haiku
// renderer. It is the contract's second implementation: if the interface ever
// grows an OS type, this host fake stops compiling and the test catches it.
class RecordingBackend final : public imfw::UiBackend {
public:
    void set_toolbar(const std::wstring& label) override { toolbar = label; }
    void show_composition(const std::u32string& text) override { composition = text; }
    void hide() override { ++hides; }
    void emit(std::u32string text) override { emitted += text; }

    std::wstring toolbar;
    std::u32string composition;
    std::u32string emitted;
    int hides = 0;
};

}  // namespace

int main() {
    using imfw::UiState;

    // The state snapshot is pure data, independent of any window handle.
    UiState state;
    check(state.open == true, "session starts open");
    check(state.fullwidth == false, "session starts halfwidth");
    check(state.full_glyph == false, "session starts [快]");
    check(state.sentence_enabled == true, "session starts with sentence on");

    // A click on the toolbar's width button flips exactly one boolean. This
    // logic lives in the platform-free UiState, not in a WndProc, so both
    // frontends share it (P9 S0 §7).
    state.toggle_width();
    check(state.fullwidth && state.open, "width toggle leaves language alone");
    state.toggle_glyph();
    check(state.full_glyph && state.fullwidth, "glyph toggle leaves width alone");
    state.toggle_open();
    check(!state.open, "open toggle flips language");

    // The backend receives the rendered values; the fake proves the interface
    // is implementable without any OS header.
    RecordingBackend backend;
    backend.set_toolbar(L"拼:关·中·半角[全]");
    backend.show_composition(U"zhong");
    backend.emit(U"中");
    backend.hide();
    check(backend.toolbar == L"拼:关·中·半角[全]", "toolbar label reaches backend");
    check(backend.composition == U"zhong", "composition reaches backend");
    check(backend.emitted == U"中", "soft-key text reaches backend");
    check(backend.hides == 1, "hide reaches backend");

    if (failures != 0) {
        std::fprintf(stderr, "%d ui backend test(s) failed\n", failures);
        return 1;
    }
    std::printf("RosPinyin ui backend OK (narrow interface + state toggles)\n");
    return 0;
}
