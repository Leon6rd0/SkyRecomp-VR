// Synthetic Maxwell programs only.
// cc -O2 tools/test_forward_quest.c runtime/nvn/maxwell/translate.c -lm -o test_forward

#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "../runtime/nvn/maxwell/shader.h"
static const uint64_t done = UINT64_C(0xe30000000007000f);
static const uint64_t nop = UINT64_C(0x50b0000000070f00);
static uint64_t move(unsigned dst, uint32_t bits) {
    return UINT64_C(0x0100000000070000) | ((uint64_t)bits << 20) | dst;
}
static uint64_t jump(int at, int to, unsigned pred) {
    uint32_t offset = (uint32_t)((to - at - 1) * 8);
    return UINT64_C(0xe24000000000000f) | ((uint64_t)(offset & 0xffffffu) << 20) | ((uint64_t)pred << 16);
}
static ShaderInfo *translate(uint64_t *code, int stage, int glsl) {
    uint64_t blob[32] = {0};
    memcpy(blob + 16, code, 16 * sizeof(uint64_t));
    ShaderKey key = {.glsl = (uint8_t)glsl};
    ShaderInfo *s = maxwell_translate((const uint8_t *)blob, sizeof blob, stage, &key);
    assert(s && s->msl);
    return s;
}
static void check(uint64_t *code, int stage, int glsl, int expect_switch) {
    ShaderInfo *s = translate(code, stage, glsl);
    assert((strstr(s->msl, "switch (pc)") != NULL) == !!expect_switch);
    maxwell_free(s);
}
static void configure(const char *value) {
#ifdef _WIN32
    int rc = _putenv_s("SKYRECOMP_QUEST_FORWARD", value);
#else
    int rc = setenv("SKYRECOMP_QUEST_FORWARD", value, 1);
#endif
    assert(!rc);
}
int main(void) {
    uint64_t code[16] = {0};
    code[1] = jump(1, 3, 0);
    code[2] = move(1, 0x1234);
    code[3] = jump(3, 7, 9);
    code[5] = move(2, 0x5678);
    code[6] = nop;
    code[7] = done;
    configure("0");
    check(code, STAGE_VERTEX, 1, 1);
    configure("1");
    ShaderInfo *s = translate(code, STAGE_VERTEX, 1);
    assert(!strstr(s->msl, "switch (pc)"));
    assert(strstr(s->msl, "if (!p0) {") && strstr(s->msl, "if (p1) {"));
    const char *first = strstr(s->msl, "if (!p0) {");
    const char *second = strstr(s->msl, "if (p1) {");
    const char *write1 = strstr(s->msl, "r1 = 0x00001234u;");
    const char *write2 = strstr(s->msl, "r2 = 0x00005678u;");
    assert(first && second && write1 && write2);
    assert(first < write1 && write1 < second && second < write2);
    const char *end_first = strstr(first, "\n  }");
    const char *end_second = strstr(second, "\n  }");
    assert(end_first && write1 < end_first && end_first < second);
    assert(end_second && write2 < end_second);
    maxwell_free(s);
    check(code, STAGE_FRAGMENT, 1, 1);
    check(code, STAGE_VERTEX, 0, 1);
    code[9] = jump(9, 8, 7); // target denotes the preceding scheduling word
    code[10] = nop;
    check(code, STAGE_VERTEX, 1, 0);
    code[10] = done;         // a non-padding tail must retain the original path
    check(code, STAGE_VERTEX, 1, 1);
    code[9] = code[10] = 0;
    code[1] = jump(1, 5, 0); // overlapping ranges
    check(code, STAGE_VERTEX, 1, 1);
    code[1] = jump(1, 3, 7); // unconditional skip
    check(code, STAGE_VERTEX, 1, 1);
    code[1] = jump(1, 3, 0);
    code[3] = jump(3, 1, 0); // loop
    check(code, STAGE_VERTEX, 1, 1);
    code[3] = jump(3, 9, 1); // target beyond end
    check(code, STAGE_VERTEX, 1, 1);
    code[3] = jump(3, 6, 0) | 0x100000u; // unaligned
    check(code, STAGE_VERTEX, 1, 1);
    code[3] = jump(3, 4, 0); // control word normalizes to instruction 5
    check(code, STAGE_VERTEX, 1, 0);
    // Stack control flow and indirect branches cannot use linear fall-through.
    code[3] = jump(3, 5, 0);
    static const uint64_t complex_flow[] = {
        UINT64_C(0xe29000000000000f), // SSY
        UINT64_C(0xe2a000000000000f), // PBK
        UINT64_C(0xe2b000000000000f), // PCNT
        UINT64_C(0xf0f800000007000f), // SYNC
        UINT64_C(0xe34000000007000f), // BRK
        UINT64_C(0xe35000000007000f), // CONT
        UINT64_C(0xe25000000007000f), // BRX
    };
    for (size_t i = 0; i < sizeof complex_flow / sizeof complex_flow[0]; ++i) {
        code[6] = complex_flow[i];
        check(code, STAGE_VERTEX, 1, 1);
    }
    code[6] = nop;
    code[7] = 0;
    check(code, STAGE_VERTEX, 1, 1); // no final EXIT
    puts("forward vertex branches: all synthetic paths passed");
}
