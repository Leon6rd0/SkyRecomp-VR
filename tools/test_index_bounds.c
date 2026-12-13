// Compare vectorizable scans against the original scalar restart rule.
#include <assert.h>
#include <stdint.h>
#include "index_bounds.h"

int main(void) {
    uint16_t a[259];
    uint32_t b[259], seed = 123;
    const uint32_t restarts[] = {0, 1, 37, 0xffff, 0xfffffffe, 0xffffffff};
    for (unsigned k = 0; k < sizeof restarts / sizeof *restarts; k++) {
        const uint32_t restart = restarts[k];
        for (uint32_t i = 0; i < 259; i++) {
            seed = seed * 1664525u + 1013904223u;
            b[i] = i % 5 == 0 ? restart : seed;
            a[i] = (uint16_t)b[i];
        }
        for (unsigned offset = 0; offset < 3; offset++) {
            uint32_t hi16 = 0, hi32 = 0;
            for (unsigned n = 0; n <= 259 - offset; n++) {
                if (n) {
                    uint16_t v = a[n + offset - 1];
                    uint32_t w = b[n + offset - 1];
                    if (v != (uint16_t)restart && v > hi16) hi16 = v;
                    if (w != restart && w > hi32) hi32 = w;
                }
                assert(vk_index_max(a + offset, n, 2, restart) == hi16);
                assert(vk_index_max(b + offset, n, 4, restart) == hi32);
            }
        }
    }
    return 0;
}
