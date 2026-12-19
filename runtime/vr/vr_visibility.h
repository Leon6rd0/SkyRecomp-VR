// Whole-draw rejection for rigid, unindexed XYZ vertices. Test one eye
// at a time against the actual projection sent to its vertex shader.
#pragma once
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

static inline bool vr_mesh_outside(const float eye[28], const void *vertices, uint64_t size, uint32_t count) {
    enum { stride = 36 };
    if (!eye || !vertices || !count || count % 3 || count > size / stride) return false;
    // Combine the two fixed transforms once. Use only x, y and w.
    // Depth, reversed-Z conventions and near-plane clipping stay on the GPU.
    float m[3][4];
    for (int i = 0; i < 3; i++) {
        const float *p = eye + (i == 2 ? 12 : 4*i);
        for (int j = 0; j < 4; j++) {
            m[i][j] = p[0]*eye[16+j] + p[1]*eye[20+j] + p[2]*eye[24+j] + (j == 3 ? p[3] : 0);
            if (!isfinite(m[i][j])) return false;
        }
    }
    // Each bit denotes an outside half-space common to every vertex seen
    // so far. Reject only if one survives the entire primitive list.
    // Leave a guard band for rounding and vertices close to a clip plane.
    unsigned outside = 31;
    const uint8_t *src = (const uint8_t *)vertices;
    for (uint32_t i = 0; i < count; ++i, src += stride) {
        float v[3], c[3];
        memcpy(v, src, sizeof v);
        for (int k = 0; k < 3; k++)
            c[k] = m[k][0]*v[0] + m[k][1]*v[1] + m[k][2]*v[2] + m[k][3];
        const float x = c[0], y = c[1], w = c[2];
        if (!isfinite(x) || !isfinite(y) || !isfinite(w)) return false;
        const float edge = w + 2.0f + fabsf(w)*.01f;
        outside &= (x > edge) | ((-x > edge) << 1) | ((y > edge) << 2) | ((-y > edge) << 3) | ((edge < 0) << 4);
        if (!outside) return false;
    }
    return true;
}
