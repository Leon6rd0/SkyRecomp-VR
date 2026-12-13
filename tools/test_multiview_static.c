// Compile with -D__ANDROID__ to exercise the Quest path on the host.
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include "multiview.h"

int main(void) {
    const char *shader =
        "#version 450\n"
        "layout(std140, set = 0, binding = 3) uniform CB3 { uvec4 cb3[8]; };\n"
        "layout(set = 0, binding = 32) uniform sampler2D t0;\n"
        "void main() {\n"
        "  gl_Position = uintBitsToFloat(cb3[7]) + textureLod(t0, vec2(0), 0.0);\n"
        "}\n";
    char *s = vk_multiview_glsl(shader);
    assert(s && strstr(s, "cb3_v[2];") && strstr(s, "sampler2D t0_v[2];"));
#ifdef __ANDROID__
    assert(strstr(s, "cb3_v[0].d[7]) + textureLod(t0_v[0],"));
    assert(strstr(s, "cb3_v[1].d[7]) + textureLod(t0_v[1],"));
    assert(strstr(s, "if (gl_ViewIndex == 0) leftEye(); else rightEye();"));
    assert(!strstr(s, "[gl_ViewIndex]"));
#else
    assert(strstr(s, "cb3_v[gl_ViewIndex].d[7]"));
    assert(strstr(s, "textureLod(t0_v[gl_ViewIndex],"));
#endif
    free(s);
    s = vk_multiview_glsl("#version 450\nvoid main() { gl_Position = vec4(0.0); }\n");
    assert(s && !strstr(s, "leftEye"));
    free(s);
    assert(!vk_multiview_glsl(NULL));
    assert(!vk_multiview_glsl("void main() {}"));
    return 0;
}
