// Portable first-person mesh and inverse kinematics checks. Synthetic data only.
// clang -std=c11 -O2 -Iruntime/vr tools/test_vr_arms.c -lm -o /tmp/arms && /tmp/arms
#include "vr_arms.h"
#include <assert.h>
#include <stdio.h>

static void filter(void) {
    VrArmVertex src[15] = {0}, out[15] = {0};
    for (int i = 0; i < 15; ++i) {
        src[i] = (VrArmVertex){.slot = 20, .p = {i < 3 ? 35 : -35, 140, 0}, .n = {0, 1, 0},
                               .rgba = 0x12345678, .uv = {.25f,.75f}};
    }
    src[1].slot = 2;
    src[1].p[0] = 17;
    src[1].p[1] = 0;
    src[4].slot = 5;
    src[4].p[0] = 18;
    src[4].p[1] = 0;
    src[6].p[0] = 0;   // chest
    src[9].p[0] = 33;  // crossed
    src[12].slot = 9;  // leg
    assert(vr_arm_filter(out, 15, src, 15, 40) == 6);
    for (int i = 0; i < 6; ++i) {
        assert(out[i].slot / (VR_ARM_STEPS+1) == i/3);
        assert(out[i].rgba == src[i].rgba && out[i].uv[0] == .25f && out[i].uv[1] == .75f);
        assert(arm_dot(out[i].n, out[i].n) == 1);
    }
    assert(src[0].p[0] == 35 && src[4].slot == 5);
    assert(vr_arm_filter(out, 5, src, 6, 40) == 0);
    assert(vr_arm_filter(out, 15, src, 5, 40) == 0);
    assert(vr_arm_filter(out, 15, src, 3, 40) == 0);
    src[1].p[1] = NAN;
    assert(vr_arm_filter(out, 15, src, 6, 40) == 0);
    assert(vr_arm_part(3162,359) == 0 && vr_arm_part(3162,360) < 0 && vr_arm_part(2664,368) < 0);
}

static void solve(int side, float x, float y, float z) {
    float outward[3] = {side ? 1 : -1, 0, 0}, shoulder[3] = {12, 50, -70};
    float hand[12] = {1,0,0,12+x, 0,1,0,50+y, 0,0,1,-70+z};
    float upper[12], lower[12];
    VrArmPalette p = {0};
    assert(vr_arm_solve(shoulder, outward, hand, upper, lower));
    vr_arm_palette(&p, side, upper, lower);
    int start = side*(VR_ARM_STEPS+1);
    for (int i = 0; i <= VR_ARM_STEPS; ++i) {
        float *m = p.position[start+i], *n = p.normal[start+i];
        for (int j = 0; j < 12; ++j) {
            assert(isfinite(m[j]) && isfinite(n[j]));
            if (j%4 == 3) assert(n[j] == 0);
        }
        for (int r = 0; r < 12; r += 4) {
            assert(fabsf(m[r+3] + m[r]*VR_UPPER - lower[r+3]) < .001f);
            if (i == 0) assert(fabsf(m[r+3] - shoulder[r/4]) < .001f);
            if (i == VR_ARM_STEPS) assert(fabsf(m[r+3] + m[r]*(VR_UPPER+VR_LOWER) - hand[r+3]) < .001f);
        }
    }
}

int main(void) {
    filter();
    for (int s = 0; s < 2; s++) {
        solve(s, 0, 0, 0);
        solve(s, 0, 0, -95);
        solve(s, s ? 12.4f : -12.4f, -20, 0);
        for (int i = 0; i < 360; ++i) {
            float a = i * .01745329252f;
            solve(s, 32*sinf(a), -12+32*cosf(a), -34);
        }
    }
    puts("PASS bilateral arm filtering, elbow continuity and wrist placement");
}
