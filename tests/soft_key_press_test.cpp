// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// DEF-012 (2026-12-13): the soft keyboard never painted a held physical key.
// Its mirror read GetAsyncKeyState() only, which reports the CALLING THREAD's
// queued key state -- and the soft keyboard's thread holds no focus, so it read
// 0 forever. The IME key path now reports each key down/up explicitly.
//
// Two contracts are pinned here, both Windows-free:
//   1. imfw::SoftKeyPress -- the explicit answer wins while fresh, then yields
//      to polling (self-heal for a lost key-up); wrap-safe timestamps; a key
//      with no soft counterpart owns nothing in EITHER direction, so releasing
//      Ctrl while `q` is held cannot darken `q`.
//   2. the VK -> slot resolution used by the explicit path agrees with the
//      polling scan key for key (same mapping, not a second policy), minus the
//      modifiers that S1 Q2=A keeps out of the mirror.

#include <imfw/soft_key_press.hpp>

#include "soft_keyboard_vk_win32.hpp"

#include <cstdint>
#include <cstdio>

namespace {

int failures = 0;

void check(bool condition, const char* what) {
    if (!condition) {
        std::fprintf(stderr, "soft key press test failed: %s\n", what);
        ++failures;
    }
}

using imfw::SoftKeyPress;

constexpr std::uint32_t kFresh = SoftKeyPress::kExplicitFreshMs;

}  // namespace

int main() {
    // ---- the explicit/fallback state machine --------------------------------
    {
        SoftKeyPress press;
        check(!press.fresh(0), "fresh: nothing noted yet");
        check(press.slot(0) == -1, "slot: nothing noted yet");
    }
    {
        SoftKeyPress press;
        press.note_slot(5, 1000);
        check(press.fresh(1000), "note: fresh at the same millisecond");
        check(press.slot(1000) == 5, "note: down reports the noted slot");
        // The window is the one that expires it; a fresh answer survives the
        // 60 ms poll ticks in between.
        check(press.slot(1000 + kFresh - 1) == 5,
              "note: still fresh one tick before the window closes");
        check(!press.fresh(1000 + kFresh),
              "note: expires exactly at the window");
        check(press.slot(1000 + kFresh) == -1,
              "note: expired press yields to polling (slot -1)");
    }
    {
        SoftKeyPress press;
        press.note_slot(5, 10);
        press.note_slot(-1, 20);  // key-up
        check(press.fresh(20), "up: an explicit key-up is a real answer");
        check(press.slot(20) == -1,
              "up: it must not be undone by the polling fallback");
    }
    {
        SoftKeyPress press;
        press.note_slot(9, 10);
        press.reset();
        check(!press.fresh(10), "reset: forgets freshness");
        check(press.slot(10) == -1, "reset: forgets the slot");
    }
    {
        // Re-stamping: key repeat keeps the window open, so a held key never
        // falls back to polling mid-hold.
        SoftKeyPress press;
        press.note_slot(3, 0);
        press.note_slot(3, 400);  // first repeat at ~500 ms, here a bit early
        check(press.slot(700) == 3,
              "repeat: a later note re-stamps the freshness window");
        check(press.slot(400 + kFresh) == -1, "repeat: window still expires");
    }
    {
        // The arbitration the whole fix is about: an explicit event beats the
        // polling scan, and yields to it again once the window closes. This is
        // the line the Win32 window calls on every 60 ms tick.
        SoftKeyPress press;
        constexpr int kPolled = 42;  // "polling still thinks 42 is held"
        check(press.effective(kPolled, 0) == kPolled,
              "effective: with no explicit answer, polling decides");
        press.note_slot(5, 1000);
        check(press.effective(kPolled, 1000) == 5,
              "effective: a fresh explicit press beats polling");
        press.note_slot(-1, 1000);  // explicit key-up
        check(press.effective(kPolled, 1000) == -1,
              "effective: a fresh explicit key-up beats a stale polled key");
        check(press.effective(kPolled, 1000 + kFresh) == kPolled,
              "effective: the polled reading resumes after the window");
    }
    {
        // Note down/up through note_key() and watch the drawn slot: this is the
        // q-pressed / q-released sequence the实机 acceptance repeats by hand.
        SoftKeyPress press;
        check(press.effective(-1, 0) == -1, "sequence: nothing drawn at rest");
        press.note_key(20, true, 10);
        check(press.effective(-1, 10) == 20, "sequence: key-down draws 20");
        press.note_key(20, false, 120);
        check(press.effective(-1, 120) == -1, "sequence: key-up clears it");
    }
    {
        // GetTickCount() wraps every 49.7 days; subtraction must survive it.
        SoftKeyPress press;
        constexpr std::uint32_t near_wrap = 0xFFFFFF00u;
        press.note_slot(11, near_wrap);
        check(press.fresh(0x40), "wrap: fresh across the 32-bit rollover");
        check(press.slot(0x40) == 11, "wrap: slot survives the rollover");
        check(!press.fresh(0x200),
              "wrap: still expires after the rollover");
    }
    {
        // note_key(): the one rule every caller uses.
        SoftKeyPress press;
        press.note_slot(7, 100);
        press.note_key(-1, true, 110);  // e.g. Ctrl down: no soft counterpart
        check(press.slot(110) == 7,
              "note_key: an unmapped key-down does not darken a held key");
        press.note_key(-1, false, 120);  // the easy one to get wrong
        check(press.slot(120) == 7,
              "note_key: an unmapped key-UP does not darken a held key");
        press.note_key(12, true, 130);
        check(press.slot(130) == 12, "note_key: a mapped key-down takes over");
        press.note_key(12, false, 140);
        check(press.slot(140) == -1, "note_key: its key-up clears the mirror");
    }
    {
        // Same-slot repetition must be a no-op on the value: the window only
        // needs to know whether the DRAWN state changed, and that comparison
        // lives in note_physical_key(). Pinned here so the state itself cannot
        // start alternating.
        SoftKeyPress press;
        press.note_slot(4, 0);
        press.note_slot(4, 10);
        check(press.slot(10) == 4 && press.fresh(10),
              "repeat: noting the same slot keeps the same state");
    }

    // ---- the VK -> slot contract used by the explicit path ------------------
    using imfw::kSoftKeyPhysicalScanCount;
    using imfw::kSoftKeyPhysicalScanVks;
    using imfw::soft_key_mirror_slot_for_vk;
    using imfw::soft_key_physical_from_vk;
    using imfw::soft_key_slot_for_physical;

    // Every VK the polling scan would honour resolves to the SAME slot here --
    // the explicit path is the same mapping, not a second policy.
    int scanned = 0;
    int modifiers = 0;
    for (std::size_t i = 0; i < kSoftKeyPhysicalScanCount; ++i) {
        const int vk = kSoftKeyPhysicalScanVks[i];
        const int polled = soft_key_slot_for_physical(soft_key_physical_from_vk(vk));
        const int mirrored = soft_key_mirror_slot_for_vk(vk);
        if (polled < 0) continue;
        ++scanned;
        const bool modifier = vk == imfw::soft_key_vk::Shift ||
                              vk == imfw::soft_key_vk::LShift ||
                              vk == imfw::soft_key_vk::RShift ||
                              vk == imfw::soft_key_vk::Capital;
        if (modifier) {
            ++modifiers;
            check(mirrored == -1,
                  "mirror: a modifier owns no slot (S1 Q2=A)");
        } else {
            check(mirrored == polled,
                  "mirror: same slot as the polling scan for every key");
        }
        if (mirrored >= 0) {
            check(imfw::soft_key_label(static_cast<std::size_t>(mirrored)) !=
                      nullptr,
                  "mirror: every mirrored slot is drawn");
        }
    }
    check(scanned > 40, "mirror: the scan list still resolves real keys");
    // Capital + left/right Shift are the three modifier VKs the scan list
    // carries (VK_SHIFT 0x10 is the neutral code and is not a scan entry).
    check(modifiers == 3, "mirror: exactly Shift/Caps stay out of the mirror");

    // The three keys the实机 acceptance presses must be three DISTINCT rects,
    // otherwise a pixel diff would be comparing one key with itself.
    const int slot_q = soft_key_mirror_slot_for_vk('Q');
    const int slot_backquote = soft_key_mirror_slot_for_vk(
        imfw::soft_key_vk::Oem3);
    const int slot_one = soft_key_mirror_slot_for_vk('1');
    check(slot_q >= 0, "acceptance: q maps to a drawn slot");
    check(slot_backquote >= 0, "acceptance: backquote maps to a drawn slot");
    check(slot_one >= 0, "acceptance: 1 maps to a drawn slot");
    check(slot_q != slot_backquote && slot_q != slot_one &&
              slot_backquote != slot_one,
          "acceptance: q / backquote / 1 are three different rects");

    // Ctrl/Alt/F-keys have no slot on the drawn grid: no mirror state, ever.
    check(soft_key_mirror_slot_for_vk(0x11) == -1,
          "mirror: Ctrl owns no slot");
    check(soft_key_mirror_slot_for_vk(0x12) == -1,
          "mirror: Alt owns no slot");
    check(soft_key_mirror_slot_for_vk(0x70) == -1,
          "mirror: F1 owns no slot");

    if (failures != 0) {
        std::fprintf(stderr, "soft key press test: %d failure(s)\n", failures);
        return 1;
    }
    std::printf("soft key press test: all assertions passed\n");
    return 0;
}
