// Bound the vertex upload. Mask restart indices before the max reduction
// so Clang can use vector instructions on arm64. Reads end at count.
#pragma once
#include <stdint.h>

static inline uint32_t vk_index_max(const void *src, uint32_t count, uint32_t bytes, uint32_t restart) {
    if (bytes == 2) {
        const uint16_t *indices = src;
        uint16_t hi = 0;
        for (uint32_t i = 0; i < count; i++) {
            uint16_t v = indices[i] == (uint16_t)restart ? 0 : indices[i];
            if (v > hi) hi = v;
        }
        return hi;
    }
    const uint32_t *indices = src;
    uint32_t hi = 0;
    for (uint32_t i = 0; i < count; i++) {
        uint32_t v = indices[i] == restart ? 0 : indices[i];
        if (v > hi) hi = v;
    }
    return hi;
}
