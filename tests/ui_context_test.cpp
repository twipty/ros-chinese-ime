// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT
//
// X3-b (P1) host device: two UI sessions in one process must not share the
// geometry snapshot or the counters.
//
// The test creates no window on purpose. It drives ui_record_popup_geometry(),
// which is the exact function place_windows() ends in, so the assertion covers
// the production write path instead of a copy of it. Window creation needs a
// real desktop and is covered by the guest acceptance runs, not here.
//
// Width discipline: the geometry fields are ints (screen coordinates) by
// contract; nothing in this file casts a handle or pointer to int.

#include "ui_session_context.hpp"

#include <imfw/scheme.hpp>

#include <cstdio>

// The scheme seam needs a definition at link time, but the paths this test
// drives never query the registry (it is resolved lazily on first use). A stub
// keeps the test independent of any assembled IME; if someone later drives a
// scheme-dependent path from here, it must be replaced by a real factory.
namespace imfw {
Scheme* scheme_factory() { return nullptr; }
}  // namespace imfw

namespace {

int checks = 0;
int failures = 0;

void check(bool ok, const char* what) {
    ++checks;
    if (ok) return;
    std::printf("FAIL %s\n", what);
    ++failures;
}

// A second frontend: it owns its session's state instead of borrowing the
// process instances. This is the drill that makes "a second frontend can hold
// one" a compiled-and-executed fact rather than a promise (X3-b, Q1=B).
struct FakeFrontend {
    imfw::ui::UiFeedback feedback;
    imfw::ui::UiRuntime runtime;
    imfw::ui::UiSessionContext ctx;

    FakeFrontend() {
        ctx.feedback = &feedback;
        ctx.runtime = &runtime;
        imfw::ui::bind_ui_runtime(ctx);
    }

    void place(int x, int y) {
        const POINT anchor{x, y};
        imfw::ui::ui_record_popup_geometry(ctx, x + 12, y + 20, y + 40, anchor);
    }

    const imfw::UiGeometry& last() const { return feedback.last_geometry; }
};

// J1: two sessions, one process, independent snapshots.
void two_sessions_do_not_share_geometry() {
    FakeFrontend a;
    FakeFrontend b;

    a.place(100, 200);
    b.place(600, 700);

    check(a.last().comp_x == 112 && a.last().comp_y == 220,
          "session A keeps its own composition origin");
    check(b.last().comp_x == 612 && b.last().comp_y == 720,
          "session B keeps its own composition origin");
    check(a.last().cand_y == 240 && b.last().cand_y == 740,
          "candidate row follows the owning session");
    check(a.last().anchor_x == 100 && a.last().anchor_y == 200,
          "session A records the anchor it was placed from");
    check(b.last().anchor_x == 600 && b.last().anchor_y == 700,
          "session B records its own anchor");

    // Placing B again must not disturb A: the old global write did exactly that.
    b.place(10, 20);
    check(a.last().comp_x == 112, "a later placement in B leaves A untouched");
    check(b.last().comp_x == 22, "B sees only its own new placement");
}

// J4: each frontend's state pointers are its own, and the windows follow them.
void second_frontend_owns_its_own_state() {
    FakeFrontend a;
    FakeFrontend b;

    check(a.ctx.feedback == &a.feedback && b.ctx.feedback == &b.feedback,
          "each frontend points at its own feedback storage");
    check(a.ctx.runtime == &a.runtime && b.ctx.runtime == &b.runtime,
          "each frontend points at its own runtime");
    check(a.ctx.composition.bound_runtime() == &a.runtime,
          "the session windows count into that session's runtime");
    check(a.ctx.composition.bound_runtime() != b.ctx.composition.bound_runtime(),
          "two sessions never share one runtime");

    a.feedback.anchor_from_caret = 1;
    a.place(5, 6);
    check(a.last().anchor_from_caret == 1, "anchor source travels with the session");
    check(b.last().anchor_from_caret == 0, "and is not copied into the other one");
}

// J3: the default construction is still the process instance, so the product
// path (one IME, one session) writes where the frozen accessors read.
void defaults_keep_the_product_behaviour() {
    imfw::ui::UiSessionContext ctx;
    check(ctx.feedback == &imfw::ui::default_ui_feedback(),
          "a plain session borrows the process feedback by default");
    check(ctx.runtime == &imfw::ui::default_ui_runtime(),
          "a plain session borrows the process runtime by default");
    check(imfw::UiLastGeometry().comp_x == 0 &&
              imfw::UiLastGeometry().anchor_from_caret == 0,
          "the process snapshot stays unwritten while sessions own their state");
}

}  // namespace

int main() {
    two_sessions_do_not_share_geometry();
    second_frontend_owns_its_own_state();
    defaults_keep_the_product_behaviour();

    std::printf("ui-context: %d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
