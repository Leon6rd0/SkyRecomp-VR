// Whole-draw rejection for rigid, unindexed XYZ vertices. Test one eye
// at a time against the actual projection sent to its vertex shader.
#pragma once
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#if defined(__aarch64__) && defined(__ARM_NEON)
#include <arm_neon.h>

// Match the scalar AArch64 evaluation order. Each lane tests one XYZ
// position against the current eye, with no shared visibility result.
static inline unsigned vr_clip_four(const float m[3][4], const uint8_t *src, uint32_t count) {
    const uint32x4_t all = vdupq_n_u32(UINT32_MAX);
    uint32x4_t right = all, left = all, top = all, bottom = all, behind = all;
    float32x4_t magnitude = vdupq_n_f32(0);
    for (uint32_t i = 0; i < count; i += 4, src += 4*36) {
        // A 16-byte load is inside each 36-byte record. Transpose XYZ,
        // discarding the fourth component without evaluating it as a float.
        const float32x4_t a = vreinterpretq_f32_u8(vld1q_u8(src));
        const float32x4_t b = vreinterpretq_f32_u8(vld1q_u8(src + 36));
        const float32x4_t c = vreinterpretq_f32_u8(vld1q_u8(src + 72));
        const float32x4_t d = vreinterpretq_f32_u8(vld1q_u8(src + 108));
        const float32x4_t ac = vtrn1q_f32(a, c), bd = vtrn1q_f32(b, d);
        const float32x4_t x = vzip1q_f32(ac, bd), z = vzip2q_f32(ac, bd);
        const float32x4_t y = vzip1q_f32(vtrn2q_f32(a, c), vtrn2q_f32(b, d));
        float32x4_t p[3];
        for (int k = 0; k < 3; ++k) {
            const float32x4_t xy = vfmaq_n_f32(vmulq_n_f32(y, m[k][1]), x, m[k][0]);
            p[k] = vaddq_f32(vfmaq_n_f32(xy, z, m[k][2]), vdupq_n_f32(m[k][3]));
        }
        // FMAX propagates NaNs. Reject any non-finite lane before culling.
        const float32x4_t abs_w = vabsq_f32(p[2]);
        magnitude = vmaxq_f32(magnitude, vmaxq_f32(abs_w, vmaxq_f32(vabsq_f32(p[0]), vabsq_f32(p[1]))));
        const float32x4_t edge = vfmaq_n_f32(vaddq_f32(p[2], vdupq_n_f32(2)), abs_w, .01f);
        right = vandq_u32(right, vcgtq_f32(p[0], edge));
        left = vandq_u32(left, vcltq_f32(p[0], vnegq_f32(edge)));
        top = vandq_u32(top, vcgtq_f32(p[1], edge));
        bottom = vandq_u32(bottom, vcltq_f32(p[1], vnegq_f32(edge)));
        behind = vandq_u32(behind, vcltzq_f32(edge));
        if (!vminvq_u32(vorrq_u32(behind, vorrq_u32(vorrq_u32(left, right), vorrq_u32(top, bottom))))) return 0;
    }
    if (!isfinite(vmaxvq_f32(magnitude))) return 0;
    return (vminvq_u32(right) & 1) | (vminvq_u32(left) & 2) | (vminvq_u32(top) & 4) |
           (vminvq_u32(bottom) & 8) | (vminvq_u32(behind) & 16);
}
#endif

static inline bool vr_mesh_outside_impl(bool vectorize, const float eye[28], const void *vertices, uint64_t size, uint32_t count) {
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
    uint32_t prefix = count;
#if defined(__aarch64__) && defined(__ARM_NEON)
    if (vectorize && count >= 12) prefix = 1 + ((count-1) & 3);
#else
    (void)vectorize;
#endif
    for (uint32_t i = 0; i < prefix; ++i, src += stride) {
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
#if defined(__aarch64__) && defined(__ARM_NEON)
    // Probe only NEON records, after the scalar prefix. Empty intersection
    // proves this eye cannot reject the whole draw. All possible rejects
    // still go through the original complete test, including finite checks.
    if (prefix < count && count >= 256) {
        const size_t quarter = (size_t)((count - prefix) / 4) * stride;
        uint8_t sample[4 * stride];
        memcpy(sample, src + quarter, 16);
        memcpy(sample + stride, src + 2 * quarter, 16);
        memcpy(sample + 2 * stride, src + 3 * quarter, 16);
        memcpy(sample + 3 * stride, src + 4 * quarter - stride, 16);
        if (!(outside & vr_clip_four(m, sample, 4))) {
            return false;
        }
    }
    if (prefix < count) outside &= vr_clip_four(m, src, count - prefix);
#endif
    return outside != 0;
}

static inline bool vr_mesh_outside(const float eye[28], const void *vertices, uint64_t size, uint32_t count) {
    return vr_mesh_outside_impl(true, eye, vertices, size, count);
}
