// Comfort vignette driven by the game's camera anchor, before head tracking.
// One update per stereo frame. All times are in nanoseconds.
#pragma once

#include <math.h>
#include <stddef.h>
#include "vr_rig.h"

typedef struct {
    VrRigAnchor last;
    uint64_t time;
    float amount;
    bool following;
} VrVignette;

static inline float vr_motion_ramp(float speed, float low, float high) {
    float t = fminf(1.0f, fmaxf(0.0f, (speed - low) / (high - low)));
    return t * t * (3.0f - 2.0f * t);
}

// A null anchor means first person. Hide immediately for non-world layers
// (menus, movies and loading) and discard history across tracking gaps.
static inline float vr_vignette_step(VrVignette *v, const VrRigAnchor *anchor, uint64_t time,
                                     float units, bool scene, float strength) {
    if (!scene || !time || !(units > 0) || !(strength > 0)) {
        *v = (VrVignette){0};
        return 0;
    }
    if (!v->time || time <= v->time || time - v->time > 250000000ull) {
        *v = (VrVignette){.time = time, .following = anchor != NULL};
        if (anchor) v->last = *anchor;
        return 0;
    }
    const float dt = (time - v->time) * 1e-9f;
    float target = 0;
    if (anchor && v->following) {
        float translation2 = 0, rotation2 = 0;
        for (int i = 0; i < 3; i++) {
            float d = anchor->origin[i] - v->last.origin[i];
            translation2 += d * d;
        }
        // Rotation matrix differences avoid a discontinuity at +/- pi.
        // The chord length approximates radians for small frame deltas.
        for (int i = 0; i < 9; i++) {
            float d = anchor->rotation[i] - v->last.rotation[i];
            rotation2 += d * d;
        }
        const float metres = sqrtf(translation2) / units;
        const float turn = sqrtf(rotation2 * 0.5f);
        if (metres < 3.0f && turn < 1.0f) {  // ignore single-frame cuts
            target = fmaxf(vr_motion_ramp(metres / dt, 0.06f, 1.2f),
                           vr_motion_ramp(turn / dt, 0.035f, 0.65f));
        }
    }
    v->time = time;
    v->following = anchor != NULL;
    if (anchor) v->last = *anchor;
    const float tau = target > v->amount ? 0.085f : anchor ? 0.26f : 0.095f;
    v->amount += (target - v->amount) * (1.0f - expf(-dt / tau));
    if (target == 0 && v->amount < 0.005f) v->amount = 0;
    return v->amount * fminf(1.0f, strength);
}

// present.vert maps UV to tangent space. Each eye has its own asymmetric
// frustum, so straight ahead need not be at the midpoint of the image.
static inline void vr_vignette_params(float pc[8], float amount, float left, float right, float up, float down) {
    float inner = 1.02f - 0.48f * amount;
    float outer = 1.50f - 0.56f * amount;
    pc[0] = 0;
    pc[1] = inner * inner;
    pc[2] = outer * outer;
    pc[3] = amount;
    pc[4] = tanf(left);
    pc[5] = tanf(up);
    pc[6] = tanf(right) - pc[4];
    pc[7] = tanf(down) - pc[5];
}
