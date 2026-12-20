// clang -std=c11 -Iruntime/vr tools/test_vr_panel_bounds.c -lm -o test_vr_panel_bounds
#include <assert.h>
#include <stdio.h>
#include "vr_panel_bounds.h"

static void check_visible_points(const float m[16]) {
    VrPanelBounds b = vr_panel_bounds(m, 1680, 1760);
    assert(b.x + b.w <= 1680 && b.y + b.h <= 1760);
    for (int j = -16; j <= 16; j++) {
        for (int i = -16; i <= 16; i++) {
            double u = i / 16.0, v = j / 16.0;
            double w = m[3] * u + m[7] * v + m[15];
            if (w <= 0) continue;
            double x = ((m[0] * u + m[4] * v + m[12]) / w + 1) * 840;
            double y = ((m[1] * u + m[5] * v + m[13]) / w + 1) * 880;
            if (x >= 0 && y >= 0 && x < 1680 && y < 1760) {
                assert(x >= b.x && x < b.x + b.w);
                assert(y >= b.y && y < b.y + b.h);
            }
        }
    }
}

int main(void) {
    float m[16] = {[0] = .5f, [5] = -.25f, [15] = 1};
    VrPanelBounds b = vr_panel_bounds(m, 1680, 1760);
    assert(b.x == 418 && b.y == 658 && b.w == 844 && b.h == 444);
    m[12] = 2;
    assert(vr_panel_bounds(m, 1680, 1760).w == 0);
    // Rotated, tipped wrist panels moving through the edges of each eye.
    for (int i = -48; i <= 48; i++) {
        float t = i * .12f;
        m[0] = .5f * cosf(t); m[4] = -.5f * sinf(t);
        m[1] = .25f * sinf(t); m[5] = .25f * cosf(t);
        m[12] = i / 26.0f; m[13] = 1.2f * sinf(t * 2);
        m[3] = .5f * sinf(t); m[7] = .25f * cosf(t);
        check_visible_points(m);
        float copy[16];
        for (int j = 0; j < 16; ++j) copy[j] = m[j];
        copy[9] = .5f;
        vr_panel_flip_y(copy);
        for (int j = 0; j < 16; ++j) {
            const float v = j == 9 ? .5f : m[j];
            assert(copy[j] == (j % 4 == 1 ? -v : v));
        }
        check_visible_points(copy);
        vr_panel_flip_y(copy);
        assert(copy[9] == .5f);
        for (int j = 0; j < 16; ++j) if (j != 9) assert(copy[j] == m[j]);
    }
    m[3] = 1.5f;
    b = vr_panel_bounds(m, 1680, 1760);
    assert(b.w == 1680 && b.h == 1760);
    m[3] = 0; m[0] = NAN;
    b = vr_panel_bounds(m, 1680, 1760);
    assert(b.w == 1680 && b.h == 1760);
    puts("panel bounds: centre, edges, rotations, perspective, offscreen and fallback passed");
}
