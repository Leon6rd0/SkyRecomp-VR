// Exact indexing for one unindexed triangle-list stream. Indices point at
// the first matching original vertex. The table never decides equality.
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#if defined(__aarch64__) && defined(__ARM_NEON)
#include <arm_neon.h>
#endif
// Compare complete records. The common case is an unchanged mesh, often
// tens of kilobytes. Use independent lanes and avoid ordering comparisons.
static inline bool mesh_same_bytes(const uint8_t *a, const uint8_t *b, size_t len) {
#if defined(__aarch64__) && defined(__ARM_NEON)
    if (len >= 1024) {
        if (memcmp(a, b, 64)) return false;
        a += 64; b += 64; len -= 64;
        uint8x16_t v0 = vdupq_n_u8(0), v1 = v0, v2 = v0, v3 = v0;
        for (; len >= 64; len -= 64, a += 64, b += 64) {
            if (len > 512) {
                __builtin_prefetch(a + 512, 0, 0);
                __builtin_prefetch(b + 512, 0, 0);
            }
            v0 = vorrq_u8(v0, veorq_u8(vld1q_u8(a), vld1q_u8(b)));
            v1 = vorrq_u8(v1, veorq_u8(vld1q_u8(a + 16), vld1q_u8(b + 16)));
            v2 = vorrq_u8(v2, veorq_u8(vld1q_u8(a + 32), vld1q_u8(b + 32)));
            v3 = vorrq_u8(v3, veorq_u8(vld1q_u8(a + 48), vld1q_u8(b + 48)));
        }
        if (vmaxvq_u8(vorrq_u8(vorrq_u8(v0, v1), vorrq_u8(v2, v3)))) return false;
    }
#endif
    return !memcmp(a, b, len);
}

// The GLSL preamble always declares the subgroup extensions. Ignore
// just those declarations. Check helpers outside main as well as its body.
static inline bool mesh_index_shader_safe(const char *src) {
    if (!src || !strstr(src, "void main()") || strstr(src, "gl_VertexIndex") ||
        strstr(src, "gl_BaseVertex") || strstr(src, "gl_Subgroup")) return false;
    const char prefix[] = "#extension GL_KHR_shader_";
    for (const char *p = src; (p = strstr(p, "subgroup")); p += 8) {
        if ((size_t)(p - src) < sizeof prefix - 1) return false;
        const char *line = p - (sizeof prefix - 1);
        if ((line != src && line[-1] != '\n') || memcmp(line, prefix, sizeof prefix - 1)) return false;
    }
    return true;
}

enum { MESH_INDEX_MAX = 32766, MESH_INDEX_BUCKETS = 65536 };

static inline uint32_t mesh_index_build(const uint8_t *v, uint32_t stride, uint32_t count,
                                        uint16_t *indices, uint16_t *table) {
    if (!v || !indices || !table || (stride != 36 && stride != 40) || !count ||
        count > MESH_INDEX_MAX || count % 3) return 0;
    uint32_t cap = 32;
    while (cap < 2 * count) cap *= 2;
    memset(table, 0, cap * sizeof *table);
    uint32_t saved = 0;
    for (uint32_t i = 0; i < count; i++) {
        const uint8_t *p = v + i * stride;
        uint32_t xyz[3];
        memcpy(xyz, p + (stride == 40 ? 4 : 0), sizeof xyz);
        uint32_t h = xyz[0] * 0x9e3779b9u ^ xyz[1] * 0x85ebca6bu ^ xyz[2] * 0xc2b2ae35u;
        uint32_t k = (h ^ (h >> 16)) & (cap - 1);
        indices[i] = (uint16_t)i;
        for (int n = 0; n < 8; n++, k = (k + 1) & (cap - 1)) {
            if (!table[k]) {
                table[k] = (uint16_t)(i + 1);
                break;
            }
            uint32_t j = table[k] - 1;
            if (!memcmp(v + j * stride, p, stride)) {
                indices[i] = (uint16_t)j;
                saved++;
                break;
            }
        }
    }
    return saved;
}
