// clang -std=c11 -Iruntime/vr tools/test_vr_vignette.c -lm -o test_vr_vignette
#include <assert.h>
#include <stdio.h>
#include "vr_vignette.h"

static VrRigAnchor camera(float x, float yaw) {
    float c = cosf(yaw), s = sinf(yaw);
    return (VrRigAnchor){.origin = {x, 0, 0}, .rotation = {c, 0, s, 0, 1, 0, -s, 0, c}};
}

static float move(int hz, float speed, float turn) {
    VrVignette v = {0};
    float amount = 0;
    for (int i = 0; i <= hz; i++) {
        float t = (float)i / hz;
        VrRigAnchor a = camera(100 * speed * t, turn * t);
        amount = vr_vignette_step(&v, &a, 1 + i * 1000000000ull / hz, 100, true, 1);
        assert(amount >= 0 && amount <= 1);
    }
    return amount;
}

int main(void) {
    assert(move(72, 0, 0) == 0 && move(72, 0.01f, 0.01f) == 0);
    assert(move(27, 1.4f, 0) > .99f && move(72, 0, 0.9f) > .99f);
    assert(fabsf(move(30, 0.5f, 0) - move(90, 0.5f, 0)) < .01f);
    VrVignette v = {0};
    VrRigAnchor a = camera(0, 0);
    uint64_t now = 1;
    assert(vr_vignette_step(&v, &a, now, 100, true, 1) == 0);
    a.origin[0] = 1000;
    assert(vr_vignette_step(&v, &a, now += 20000000, 100, true, 1) == 0); // hard cut
    for (int i = 0; i < 25; i++) {
        a.origin[0] += 4;
        vr_vignette_step(&v, &a, now += 20000000, 100, true, 1);
    }
    float peak = v.amount;
    float stopped = vr_vignette_step(&v, &a, now += 20000000, 100, true, 1);
    assert(peak > .99f && stopped > .8f && stopped < peak);
    // First person and room-scale head movements never supply a moving anchor.
    for (int i = 0; i < 40; i++) vr_vignette_step(&v, NULL, now += 20000000, 100, true, 1);
    assert(v.amount == 0);
    assert(vr_vignette_step(&v, &a, now += 20000000, 100, true, 1) == 0);
    a.origin[0] += 4;
    assert(vr_vignette_step(&v, &a, now += 20000000, 100, true, 1) > 0);
    assert(vr_vignette_step(&v, &a, now += 20000000, 100, false, 1) == 0);
    assert(!v.following && !v.time);
    vr_vignette_step(&v, &a, now += 20000000, 100, true, 1);
    a.origin[0] += 50;
    assert(vr_vignette_step(&v, &a, now += 2000000000, 100, true, 1) == 0);
    assert(vr_vignette_step(&v, &a, now += 20000000, 100, true, 0) == 0);
    float l[8], r[8];
    vr_vignette_params(l, 1, -.96f, .80f, .85f, -.88f);
    vr_vignette_params(r, 1, -.80f, .96f, .85f, -.88f);
    assert(l[1] > 0 && l[2] > l[1] && l[3] == 1);
    assert(fabsf((-l[4]/l[6] - r[4]/r[6]) - 1) < 1e-5f);
    assert(l[4]*l[4] > l[2] && r[4]*r[4] > r[2]);
    puts("vignette: motion, cuts, release, frame rates, UI, standby and stereo centres passed");
}
