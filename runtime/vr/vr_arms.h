// First-person sleeves and forearms. All triangles, attributes and materials
// come from the live player draw. No replacement model is stored here.
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

enum { VR_ARM_STEPS = 16, VR_ARM_SLOTS = 2 * (VR_ARM_STEPS + 1), VR_ARM_VERTICES = 3162 };
typedef struct {
    uint32_t slot;
    float p[3], n[3];
    uint32_t rgba;
    float uv[2];
} VrArmVertex;
typedef struct {
    float position[VR_ARM_SLOTS][12];
    float normal[VR_ARM_SLOTS][12];
} VrArmPalette;

#define VR_UPPER 29.0f
#define VR_LOWER 26.5f
#define VR_SHOULDER 17.692f

// Only for a draw already attributed to the player. Civilian shirt, then
// knight outfit forearms, tunic and mail. Each material has its own palette.
static inline int vr_arm_part(uint64_t vertices, uint64_t bones) {
    if (vertices == 3162 && bones == 359) return 0;
    if (vertices == 1662 && bones == 135) return 1;
    if (vertices == 1860 && bones == 320) return 2;
    if (vertices == 1284 && bones == 300) return 3;
    return -1;
}

// Rigid vertices are joint-local. Weighted vertices are in the model's
// bind pose (+X left). Convert both to the same shoulder-local frame,
// +X along the limb. Keep the original UV, vertex colour and normals.
static inline int vr_arm_vertex(VrArmVertex *v, unsigned bones) {
    if (v->slot >= bones) return -1;
    for (int i = 0; i < 3; ++i)
        if (!isfinite(v->p[i]) || !isfinite(v->n[i])) return -1;
    int side;
    if (v->slot >= 2 && v->slot <= 5) {
        side = v->slot >= 4;
        if (v->slot & 1) v->p[0] += VR_UPPER;
    } else if (v->slot >= 19) {
        side = v->p[0] < 0;
        float sign = side ? -1.f : 1.f;
        float y = v->p[1], ny = v->n[1];
        v->p[0] = fabsf(v->p[0]) - VR_SHOULDER;
        v->p[1] = v->p[2];
        v->p[2] = (138.816f - y) * sign;
        v->n[0] *= sign;
        v->n[1] = v->n[2];
        v->n[2] = -ny * sign;
    } else return -1;
    if (v->p[0] < 19.f - VR_SHOULDER || v->p[0] > 77.f - VR_SHOULDER ||
        fabsf(v->p[1]) > 12.f || fabsf(v->p[2]) > 17.f) return -1;
    float t = fminf(1, fmaxf(0, (v->p[0] - VR_UPPER + 7) / 14));
    t = t * t * (3 - 2 * t);
    v->slot = side * (VR_ARM_STEPS + 1) + (unsigned)(t * VR_ARM_STEPS + 0.5f);
    return side;
}

// Never retain a triangle crossing the chest, or one with just a single
// corner on a sleeve. The compact stream uses the game's original shader.
static inline unsigned vr_arm_filter(VrArmVertex *out, unsigned capacity, const void *src,
                                     unsigned count, unsigned bones) {
    if (!src || !out || count > capacity || count % 3) return 0;
    unsigned kept = 0, sides = 0;
    for (unsigned i = 0; i < count; i += 3) {
        VrArmVertex t[3];
        memcpy(t, (const uint8_t *)src + i * sizeof *t, sizeof t);
        int side = vr_arm_vertex(t, bones);
        if (side < 0 || vr_arm_vertex(t + 1, bones) != side || vr_arm_vertex(t + 2, bones) != side) continue;
        memcpy(out + kept, t, sizeof t);
        kept += 3;
        sides |= 1u << side;
    }
    return sides == 3 ? kept : 0;
}

static inline float arm_dot(const float a[3], const float b[3]) {
    return a[0]*b[0] + a[1]*b[1] + a[2]*b[2];
}
static inline void arm_cross(const float a[3], const float b[3], float out[3]) {
    const float v[3] = {a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]};
    memcpy(out, v, sizeof v);
}
static inline bool arm_unit(float a[3]) {
    float len = sqrtf(arm_dot(a, a));
    if (!(len > 1e-4f) || !isfinite(len)) return false;
    for (int i = 0; i < 3; ++i) a[i] /= len;
    return true;
}

// Solve in world space. A downward, outward elbow pole bends both arms
// away from the chest. The hand stays at its exact tracked wrist even
// beyond the model's reach. Only the longitudinal axis stretches.
static inline bool vr_arm_solve(const float shoulder[3], const float outward[3], const float hand[12],
                                float upper[12], float lower[12]) {
    float d[3], pole[3];
    for (int i = 0; i < 3; ++i) {
        d[i] = hand[4*i+3] - shoulder[i];
        pole[i] = 0.62f * outward[i] - (i == 1);
    }
    float len = sqrtf(arm_dot(d,d));
    if (!isfinite(len)) return false;
    if (!arm_unit(d)) { d[0] = d[1] = 0; d[2] = 1; }
    float along = arm_dot(pole, d);
    for (int i = 0; i < 3; ++i) pole[i] -= along*d[i];
    if (!arm_unit(pole)) {
        arm_cross(d, outward, pole);
        if (!arm_unit(pole)) return false;
    }
    // Equalise the segment lengths as the wrist reaches the shoulder.
    float delta = 0.5f * (VR_UPPER - VR_LOWER) * fminf(1, len*len / 144.f);
    float a = (VR_UPPER + VR_LOWER)*0.5f + delta, b = VR_UPPER + VR_LOWER - a;
    float along_arm = len >= a + b ? len * (a / (a+b)) :
                      len < 0.001f ? len * 0.5f : (len*len + a*a - b*b) / (2*len);
    float height = sqrtf(fmaxf(0, a*a - along_arm*along_arm));
    float elbow[3], x[2][3], y[3], z[3] = {hand[2],hand[6],hand[10]};
    for (int i = 0; i < 3; ++i) {
        elbow[i] = shoulder[i] + d[i]*along_arm + pole[i]*height;
        x[0][i] = elbow[i] - shoulder[i];
        x[1][i] = hand[4*i+3] - elbow[i];
    }
    // Align the forearm with the palm, then carry that twist over the elbow.
    // A palm axis parallel to the forearm needs a second reference axis.
    for (int k = 1; k >= 0; --k) {
        float *out = k ? lower : upper;
        float axis[3];
        memcpy(axis, x[k], sizeof axis);
        if (!arm_unit(axis)) return false;
        arm_cross(z, axis, y);
        if (!arm_unit(y)) {
            const float ref[3] = {hand[1],hand[5],hand[9]};
            arm_cross(axis, ref, z);
            if (!arm_unit(z)) return false;
            arm_cross(z, axis, y);
        }
        arm_cross(axis, y, z);
        for (int i = 0; i < 3; ++i) {
            out[4*i] = x[k][i] / (k ? VR_LOWER : VR_UPPER);
            out[4*i+1] = y[i];
            out[4*i+2] = z[i];
            out[4*i+3] = k ? elbow[i] : shoulder[i];
        }
    }
    return true;
}

// Both inputs are in game camera space. The normal transform must not
// contain translation or the axial stretch used to meet a distant hand.
static inline void vr_arm_palette(VrArmPalette *dst, int side, const float upper[12], const float lower[12]) {
    float lengths[2];
    for (int i = 0; i < 2; i++) {
        const float *x = i ? lower : upper;
        lengths[i] = fmaxf(1e-4f, sqrtf(x[0]*x[0] + x[4]*x[4] + x[8]*x[8]));
    }
    for (int i = 0; i <= VR_ARM_STEPS; i++) {
        int slot = side * (VR_ARM_STEPS+1) + i;
        float t = (float)i / VR_ARM_STEPS;
        for (int j = 0; j < 12; j++) {
            int col = j % 4;
            float a = upper[j], b = lower[j];
            if (col == 3) b -= VR_UPPER * lower[j-3];
            dst->position[slot][j] = a + (b-a)*t;
            if (col == 0) { a /= lengths[0]; b /= lengths[1]; }
            dst->normal[slot][j] = col == 3 ? 0 : a + (b-a)*t;
        }
    }
}

unsigned vr_rig_arm_draw(const void *src, uint64_t count, const float *bones, uint64_t bone_bytes,
                         VrArmPalette *palette, const VrArmVertex **vertices);
