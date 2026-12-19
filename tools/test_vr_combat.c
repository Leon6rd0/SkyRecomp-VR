// cc -std=c11 -Iruntime/vr tools/test_vr_combat.c -lm -o /tmp/test_vr_combat
#include "vr_combat.h"
#include <assert.h>
#include <stdio.h>

static const float zero[3] = {0}, right[3] = {4,0,0}, left[3] = {-4,0,0};
static const float stab[3] = {.3f,0,-4}, withdraw[3] = {0,0,4};

static void test_axes(void) {
    const float identity[4] = {0,0,0,1}, roll[3] = {0,0,15}, spin[3] = {0,-5,0};
    float v[3];
    assert(vr_tip_velocity(identity, zero, roll, v) && vr_speed2(v) == 0);
    assert(vr_tip_velocity(identity, zero, spin, v) && v[0] == 4 && vr_speed2(v) == 16);
    assert(vr_tip_velocity(identity, stab, zero, v) && !vr_slash(v).bit);
    assert(!vr_tip_velocity((float[4]){0}, zero, spin, v));
    assert(!vr_tip_velocity(identity, zero, (float[3]){NAN,0,0}, v));
    assert(!vr_slash((float[3]){INFINITY,0,0}).bit);
    assert(!vr_slash(withdraw).bit && !vr_slash(zero).bit);
    const float cuts[][3] = {{0,-4,0},{4,-4,0},{4,0,0},{4,4,0},{0,4,0},{-4,4,0},{-4,0,0},{-4,-4,0}};
    for (int k = 0; k < 8; ++k) {
        VrSlash dir = vr_slash(cuts[k]);
        assert(dir.bit == (1u << k) && dir.angle == (((k+4) & 7) * 0x2000));
    }
}

static void rest(VrSwing *s, uint64_t *ns, uint64_t dt) {
    for (uint64_t t = 0; t < 100000000; t += dt)
        assert(vr_swing_step(s, *ns += dt, zero, 3, true, false) == VR_IDLE);
    assert(s->armed);
}

static void test_swing(uint64_t dt) {
    VrSwing s = {0};
    uint64_t now = 1000000000;
#define NEXT(v) vr_swing_step(&s, now += dt, v, 3, true, false)
    assert(NEXT(right) == VR_IDLE);
    rest(&s, &now, dt);
    assert(NEXT(right) == VR_START && s.stroke.bit == 4);
    assert(vr_swing_step(&s, now, right, 3, true, false) == VR_CONTINUE);
    const float arc[3] = {3,3,0};
    assert(NEXT(arc) == VR_CONTINUE && s.stroke.bit == 4);
    assert(NEXT(left) == VR_IDLE && !s.stroke.bit);
    assert(NEXT(left) == VR_IDLE);
    rest(&s, &now, dt);
    assert(NEXT(stab) == VR_IDLE && NEXT(withdraw) == VR_IDLE && NEXT(right) == VR_IDLE);
    rest(&s, &now, dt);
    assert(vr_swing_step(&s, now += dt, left, 3, true, true) == VR_IDLE);
    assert(NEXT(left) == VR_IDLE);
    rest(&s, &now, dt);
    assert(NEXT(left) == VR_START && s.stroke.bit == 0x40);
    assert(vr_swing_step(&s, now += dt, left, 3, true, true) == VR_IDLE);
    assert(NEXT(left) == VR_IDLE);
    rest(&s, &now, dt);
    assert(NEXT(right) == VR_START);
    assert(vr_swing_step(&s, now += dt, right, 3, false, false) == VR_IDLE);
    assert(NEXT(left) == VR_IDLE);
    rest(&s, &now, dt);
    now += 200000000;
    assert(NEXT(right) == VR_IDLE);
    rest(&s, &now, dt);
    now -= 200000000;
    assert(NEXT(left) == VR_IDLE);
    rest(&s, &now, dt);
    const float bad[3] = {NAN,0,0};
    assert(NEXT(bad) == VR_IDLE && NEXT(left) == VR_IDLE);
#undef NEXT
}

static void test_raise(uint64_t dt) {
    VrCharge c = {0};
    uint64_t now = 1000000000;
    for (uint64_t t = 0; t < 200000000; t += dt)
        assert(vr_charge_step(&c, now+t, 1, true, .85f, .02f, zero, .01f) == (t >= VR_CHARGE_NS));
    now += 200000000;
    assert(vr_charge_step(&c, now, 1, true, .74f, 0, zero, 0));
    assert(!vr_charge_step(&c, now += dt, 1, true, .95f, 12, zero, 0));
    assert(!vr_charge_step(&c, now += dt, 1, true, .95f, 0, right, 0));
    assert(!vr_charge_step(&c, now += dt, 1, true, .95f, 0, zero, 1));
    for (int i = 0; i < 30; i++) assert(!vr_charge_step(&c, now += dt, 1, false, 1, 0, zero, 0));
    for (int i = 0; i < 30; i++) assert(!vr_charge_step(&c, now += dt, 1, true, .74f, 0, zero, 0));
    for (int i = 0; i < 30; i++) vr_charge_step(&c, now += dt, 1, true, 1, 0, zero, 0);
    assert(c.held && !vr_charge_step(&c, now += dt, 2, true, 1, 0, zero, 0));
}

int main(void) {
    test_axes();
    const int hz[] = {30,45,60,72,90,120};
    for (int i = 0; i < 6; ++i) {
        test_swing(1000000000u/hz[i]);
        test_raise(1000000000u/hz[i]);
    }
    puts("vr_combat: 8 sectors, thrust, reversal, native priority, reacquisition and charge passed at 30-120 Hz");
}
