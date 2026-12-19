// Portable input traces, independent of OpenXR and game assets.
#include <assert.h>
#include <stdio.h>
#include "vr_interaction.h"

static void stick(void) {
    VrRightStick s = {0};
    int64_t t = 1;
#define STEP(x, y, m, block) vr_stick_step(&s, x, y, (t += 16000000), m, 30, 120, block)
    VrStickOutput a = STEP(0.72f, 0.75f, 0, false);
    assert(a.dpad == 1 && !a.degrees && !a.camera);
    a = STEP(0.9f, 0.46f, 0, false);
    assert(a.dpad == 1 && !a.degrees);
    assert(!STEP(0.9f, 0, 0, false).degrees);
    assert(!STEP(0.9f, 0, 0, false).degrees);
    STEP(0, 0, 0, false);
    assert(STEP(-1, 0, 0, false).degrees == -30);
    for (int n = 0; n < 12; n++) assert(!STEP(-1, 0, 0, false).degrees);
    STEP(0, 0, 0, false);
    assert(STEP(1, 0, 0, false).degrees == 30);
    STEP(0, 0, 0, true);
    assert(!STEP(-1, 0, 0, false).degrees);
    STEP(0, 0, 0, false);
    assert(!STEP(NAN, 0, 0, false).degrees);
    STEP(0, 0, 1, false);
    assert(!STEP(0.28f, -0.98f, 1, false).degrees);
    STEP(0, 0, 1, false);
    assert(STEP(1, 0, 1, false).degrees > 0);
    t += 3000000000LL;
    assert(!STEP(1, 0, 1, false).degrees);
    STEP(0, 0, 2, false);
    assert(STEP(0.7f, 0, 2, false).camera == 0.7f);
#undef STEP
}

static void theatre_routing(void) {
    for (int mode = 0; mode <= 2; mode++) {
        VrStickRoute play = vr_stick_route(true, true, false, mode);
        VrStickRoute theatre = vr_stick_route(true, true, true, mode);
        VrStickRoute third = vr_stick_route(true, false, false, mode);
        VrStickRoute menu = vr_stick_route(false, true, false, mode);
        assert(play.mode == mode && play.rotate_walk);
        assert(theatre.mode == 2 && !theatre.rotate_walk);
        assert(third.mode == 2);
        assert(menu.mode == 2 && !menu.rotate_walk);

        VrRightStick s = {0};
        int64_t t = 1;
#define ROUTE(r, x, y) vr_stick_step(&s, x, y, (t += 16000000), (r).mode, 30, 120, false)
        ROUTE(play, 0, 0);
        ROUTE(play, 1, 0);
        VrStickOutput a = ROUTE(theatre, 1, 0);
        assert(!a.degrees && !a.dpad && a.camera == (mode == 2 ? 1 : 0));
        for (int dir = -1; dir <= 1; dir += 2) {
            ROUTE(theatre, 0, 0);
            a = ROUTE(theatre, 0.1f, dir);
            assert(a.dpad == dir && !a.camera && !a.degrees);
        }
        ROUTE(theatre, 0, 0);
        a = ROUTE(theatre, -0.9f, 0);
        assert(a.camera == -0.9f && !a.dpad && !a.degrees);
        // Drifting diagonally on a pan must not activate a D-pad item.
        a = ROUTE(theatre, -0.4f, 0.8f);
        assert(a.camera == -0.4f && !a.dpad && !a.degrees);
        a = ROUTE(third, -1, 0);
        assert(a.camera == -1 && !a.dpad && !a.degrees);
        // A held pan on return must not become a snap or smooth turn.
        for (int i = 0; i < 3; i++) {
            a = ROUTE(play, -1, 0);
            assert(!a.degrees && !a.dpad && a.camera == (mode == 2 ? -1 : 0));
        }
        ROUTE(play, 0, 0);
        a = ROUTE(play, -1, 0);
        assert(mode == 2 ? a.camera == -1 : a.degrees < 0);
#undef ROUTE
    }
}

static void rates(int hz) {
    VrRightStick s = {0};
    vr_stick_step(&s, 0, 0, 1, 1, 30, 120, false);
    float turn = 0, error = 1;
    int64_t loose = 0, released = 0;
    for (int i = 1; i <= hz; i++) {
        int64_t t = 1 + (int64_t)i * 1000000000 / hz;
        turn += vr_stick_step(&s, 1, 0, t, 1, 30, 120, false).degrees;
        error *= 1 - vr_pointer_blend(0, 1.0f / hz);
        if (!released && vr_handle_release(&loose, t, 0, true)) released = t - loose;
    }
    assert(fabsf(turn - 120.0f) < 0.001f);
    assert(fabsf(error - powf(0.88f, 60)) < 0.000001f);
    assert(released >= 90000000 && released <= 90000000 + 1000000000 / hz + 1);
    assert(vr_pointer_blend(0.2f, 1.0f / hz) == 1);
}

static void menu(void) {
    VrMenuPointer p = {.hand = 1};
    bool tracked[2] = {true, true};
    float pull[2] = {0, 1};
    assert(!vr_menu_press(&p, pull, tracked));  // already held on entry
    pull[1] = 0;
    pull[0] = 0.2f;
    assert(!vr_menu_press(&p, pull, tracked) && p.hand == 0);
    pull[0] = 0.7f;
    assert(vr_menu_press(&p, pull, tracked));
    p.down = true;
    pull[1] = 0.8f;
    pull[0] = 0.45f;
    assert(!vr_menu_press(&p, pull, tracked) && p.hand == 0 && p.down);
    pull[0] = 0.1f;
    assert(!vr_menu_press(&p, pull, tracked) && !p.down);
    pull[1] = 0;
    vr_menu_press(&p, pull, tracked);
    pull[1] = 1;
    assert(vr_menu_press(&p, pull, tracked) && p.hand == 1);
    assert(!vr_menu_press(&p, pull, tracked));  // missed panel, no retry
    tracked[1] = false;
    assert(!vr_menu_press(&p, pull, tracked) && p.hand == 0);
    tracked[1] = true;
    assert(!vr_menu_press(&p, pull, tracked));
}

static void door(void) {
    const float start[4] = {0, 0, 0, 1}, neg[4] = {0, 0, 0, -1};
    const float q[4] = {0, 0, 0.5f, 0.8660254f}, nq[4] = {0, 0, -0.5f, -0.8660254f};
    assert(vr_handle_twist(start, neg) == 0);
    assert(fabsf(vr_handle_twist(start, q) - 1.0471976f) < 0.00001f);
    assert(vr_handle_twist(start, q) == vr_handle_twist(start, nq));
    int64_t t = 0;
    assert(!vr_handle_release(&t, 1, 0.1f, true));
    assert(!vr_handle_release(&t, 50000000, 0.5f, true) && !t);
    assert(vr_handle_release(&t, 60000000, 0.5f, false));
    bool near[2] = {true, true}, squeeze[2] = {true, true};
    float d[2] = {0.1f, 0.05f};
    assert(vr_handle_pick(near, d, squeeze) == 1);
    near[1] = false;
    assert(vr_handle_pick(near, d, squeeze) == 0);
    squeeze[0] = false;
    assert(vr_handle_pick(near, d, squeeze) == -1);
}

static void grip_ownership(void) {
    for (int hand = 0; hand < 2; hand++) {
        bool consumed[2] = {false, false};
        float grip[2] = {1, 1};
        vr_handle_consume(consumed, -1, grip, true);
        assert(!consumed[0] && !consumed[1]); // nearby without grabbing
        vr_handle_consume(consumed, hand, grip, true);
        assert(consumed[hand] && !consumed[1 - hand]);
        grip[hand] = 0;
        vr_handle_consume(consumed, hand, grip, true); // release grace
        assert(consumed[hand] && !consumed[1 - hand]);
        vr_handle_consume(consumed, -1, grip, false); // overlay zeroed input
        assert(consumed[hand] && !consumed[1 - hand]);
        grip[hand] = 0.8f;
        vr_handle_consume(consumed, -1, grip, true); // handle gone, still held
        assert(consumed[hand] && !consumed[1 - hand]);
        grip[hand] = 0.19f;
        vr_handle_consume(consumed, -1, grip, true);
        assert(!consumed[0] && !consumed[1]);
        grip[hand] = 1;
        vr_handle_consume(consumed, -1, grip, true);
        assert(!consumed[0] && !consumed[1]); // normal grip after release
    }
}

static void handoff(void) {
    VrWalkHandoff walk = {0};
    assert(!vr_walk_held(&walk, true, false, 0, 1));
    assert(!vr_walk_held(&walk, true, true, 0, 1));
    assert(!vr_walk_held(&walk, true, true, 1, 0));
    assert(vr_walk_held(&walk, true, false, 1, 0));
    assert(vr_walk_held(&walk, true, false, 0, -1));
    assert(!vr_walk_held(&walk, true, false, .02f, 0));
    assert(!vr_walk_held(&walk, true, false, 0, 1));
    assert(!vr_walk_held(&walk, true, true, 0, 1));
    assert(!vr_walk_held(&walk, false, false, 0, 1));

    VrShortcut view = {0};
    assert(!vr_shortcut_step(&view, true, false, false, false, 0, 0, true));
    assert(!vr_shortcut_step(&view, true, false, false, false, 0, -1, true)); // call bird
    assert(!vr_shortcut_step(&view, true, true, true, false, 0, -1, true)); // down first
    assert(!vr_shortcut_step(&view, true, true, true, false, 0, 0, true));
    assert(vr_shortcut_step(&view, true, true, true, false, 0, -.75f, true) == 3);
    for (int i = 0; i < 15; ++i)
        assert(!vr_shortcut_step(&view, true, true, false, false, 0, -1, true) && view.consumed);
    assert(!vr_shortcut_step(&view, true, false, false, false, 0, -1, true) && view.consumed);
    assert(!vr_shortcut_step(&view, true, false, false, false, 0, 0, true) && !view.consumed);
    assert(!vr_shortcut_step(&view, true, true, true, false, 0, -1, false) && !view.consumed);
}

static void shortcuts(void) {
    VrShortcut s = {0};
    for (int i = -1; i <= 1; ++i) {
        const int want = i ? i : 2;
        assert(!vr_shortcut_step(&s, true, false, false, false, 0, 0, false));
        assert(!vr_shortcut_step(&s, true, true, true, false, 0, 0, false));
        assert(vr_shortcut_step(&s, true, true, true, !i, i, 0, false) == want && s.consumed);
        assert(vr_shortcut_step(&s, true, true, false, !i, i, 0, false) == want);
        assert(!vr_shortcut_step(&s, true, false, false, !i, i, 0, false) && s.consumed);
        assert(!vr_shortcut_step(&s, true, false, false, false, 0, 0, false) && !s.consumed);
    }
    vr_shortcut_step(&s, true, false, false, false, 1, 0, false);
    assert(!vr_shortcut_step(&s, true, true, true, false, 1, 0, false)); // turning first
    vr_shortcut_step(&s, true, true, true, false, 0, 0, false);
    assert(vr_shortcut_step(&s, true, true, true, true, 0, 0, false) == 2);
    assert(!vr_shortcut_step(&s, false, true, true, true, 0, 0, false) && !s.consumed); // focus loss
    assert(!vr_shortcut_step(&s, true, true, true, true, 0, 0, false));
}

int main(void) {
    stick();
    handoff();
    shortcuts();
    theatre_routing();
    menu();
    door();
    grip_ownership();
    int hz[] = {30, 45, 60, 72, 90, 120};
    for (unsigned i = 0; i < sizeof hz / sizeof *hz; i++) rates(hz[i]);
    puts("PASS stick, shortcuts, theatre, menu, door grips, frame rates and interrupted tracking");
    return 0;
}
