// imfw — reusable IMM32 input-method framework for ReactOS
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// DEF-012 (2026-12-13): the soft keyboard's pressed-key mirror had every part
// of the mechanism -- a pressed_slot_ field, a 60 ms timer, a GRAY_BRUSH fill --
// but never a working INPUT. Its only source was GetAsyncKeyState(), which
// maintains "async key state" per CALLING THREAD's message queue: with the focus
// in the target edit control, the soft keyboard's thread sees no keyboard
// messages at all and reads 0 forever. GetKeyState()/GetKeyboardState() have the
// same per-thread semantics, so swapping the API would change nothing.
//
// The fix therefore lives on the side that DOES see keys (the IME key path) and
// hands the answer down. This header is the tiny state machine that receives
// that explicit answer:
//
//   * an explicit event WINS over polling for kExplicitFreshMs;
//   * after that window the machine yields to polling again, so a lost key-up
//     (focus stolen, window destroyed) heals itself instead of leaving a key
//     painted as held for the rest of the session;
//   * timestamps are unsigned 32-bit milliseconds and compared by subtraction,
//     so a GetTickCount() wrap (49.7 days) cannot freeze the mirror.
//
// Windows-free and window-free on purpose: the Win32 TU owns the VK table and
// the HDC, the host test owns every transition below.
//
// Why 500 ms: a key repeat arrives ~500 ms after the initial key-down (Win32's
// default SPI_GETKEYBOARDDELAY index 1) and then ~30 times a second, so every
// further repeat re-stamps the window long before it expires. A hold therefore
// never falls back to polling while the key is genuinely down.

#ifndef IMFW_SOFT_KEY_PRESS_HPP_
#define IMFW_SOFT_KEY_PRESS_HPP_

#include <cstdint>

namespace imfw {

class SoftKeyPress {
public:
    static constexpr std::uint32_t kExplicitFreshMs = 500;

    // Note which drawn slot owns the keyboard right now: a slot index for a
    // key-down, -1 for "nothing is held". Stamps the event so fresh() can tell
    // an explicit answer from a stale one.
    void note_slot(int slot, std::uint32_t now_ms) noexcept {
        slot_ = slot;
        stamp_ = now_ms;
        armed_ = true;
    }

    // The one rule every caller needs, so it lives here instead of in the Win32
    // TU: a key with no soft counterpart (slot_for_vk < 0 -- Ctrl/Alt, a VK the
    // QWERTY grid does not draw, and every modifier by policy) OWNS NOTHING.
    // Its key-down must not darken a key the user is still holding, and -- the
    // easy one to get wrong -- its key-up must not either.
    void note_key(int slot_for_vk, bool down, std::uint32_t now_ms) noexcept {
        if (slot_for_vk < 0) return;
        note_slot(down ? slot_for_vk : -1, now_ms);
    }

    // Forget everything (keyboard dismissed / IME deselected). Without this a
    // re-opened keyboard would paint the last press for up to one window.
    void reset() noexcept {
        slot_ = -1;
        stamp_ = 0;
        armed_ = false;
    }

    // Is there a recent explicit answer that must override polling?
    bool fresh(std::uint32_t now_ms) const noexcept {
        return armed_ &&
               static_cast<std::uint32_t>(now_ms - stamp_) < kExplicitFreshMs;
    }

    // The explicit slot while it is still fresh, otherwise -1 = "no explicit
    // opinion" (the caller then falls back to the polling scan). Note that a
    // fresh -1 is a real answer: an explicit key-up that polling must not undo.
    int slot(std::uint32_t now_ms) const noexcept {
        return fresh(now_ms) ? slot_ : -1;
    }

    // The slot to DRAW on this tick -- the one arbitration the fix is about.
    // It lives here, not in the Win32 TU, so the rule "an explicit event wins
    // over polling, and yields again after the window" is a host assertion
    // instead of a line nobody can test. `polled_slot` is the caller's fallback
    // reading; it is eagerly evaluated on a 60 ms tick, not per keystroke.
    int effective(int polled_slot, std::uint32_t now_ms) const noexcept {
        return fresh(now_ms) ? slot_ : polled_slot;
    }

private:
    int slot_ = -1;
    std::uint32_t stamp_ = 0;
    bool armed_ = false;
};

}  // namespace imfw

#endif  // IMFW_SOFT_KEY_PRESS_HPP_
