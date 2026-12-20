#pragma once

#include <math.h>
#include <stdint.h>

typedef struct { uint32_t x, y, w, h; } VrPanelBounds;

// A bottom-up projection layer also flips the HUD baked into it.
// Reflect clip y before composition. UVs, clip w and eye poses stay intact.
static inline void vr_panel_flip_y(float m[16]) {
    for (int i = 1; i < 16; i += 4) m[i] = -m[i];
}

// hud_quad.vert transforms the four corners (+/-1, +/-1, 0, 1).
// Positive clip w at every corner makes the projected edges bounded.
// Keep Vulkan clipping for any quad that crosses the eye plane.
static inline VrPanelBounds vr_panel_bounds(const float m[16], uint32_t w, uint32_t h) {
    const VrPanelBounds full = {0, 0, w, h};
    float x0 = INFINITY, y0 = INFINITY, x1 = -INFINITY, y1 = -INFINITY;
    for (int i = 0; i < 4; i++) {
        float u = i & 1 ? 1.0f : -1.0f, v = i & 2 ? 1.0f : -1.0f;
        float cw = m[3] * u + m[7] * v + m[15];
        if (!(cw > 1e-4f) || !isfinite(cw)) return full;
        float x = ((m[0] * u + m[4] * v + m[12]) / cw + 1) * (0.5f * w);
        float y = ((m[1] * u + m[5] * v + m[13]) / cw + 1) * (0.5f * h);
        if (!isfinite(x) || !isfinite(y)) return full;
        x0 = fminf(x0, x); x1 = fmaxf(x1, x);
        y0 = fminf(y0, y); y1 = fmaxf(y1, y);
    }
    // Round outwards with a guard for rasterization and matrix rounding.
    if (x0 >= w + 2.0f || y0 >= h + 2.0f || x1 <= -2 || y1 <= -2) return (VrPanelBounds){0};
    uint32_t left = (uint32_t)fmaxf(0, floorf(x0) - 2);
    uint32_t top = (uint32_t)fmaxf(0, floorf(y0) - 2);
    uint32_t right = (uint32_t)fminf((float)w, ceilf(x1) + 2);
    uint32_t bottom = (uint32_t)fminf((float)h, ceilf(y1) + 2);
    return (VrPanelBounds){left, top, right - left, bottom - top};
}
