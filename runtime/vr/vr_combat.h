// Timing and direction rules shared by the controller sampler and the game hooks.
// All times below are monotonic nanoseconds. No game memory or OpenXR dependency.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <math.h>

#define VR_MOTION_GAP 100000000ull
#define VR_REARM_NS 40000000ull
#define VR_CHARGE_NS 120000000ull

static inline float vr_speed2(const float v[3]) {
    return v[0]*v[0] + v[1]*v[1] + v[2]*v[2];
}

// The held blade and the hit line use the same grip -Z. The tip moves with
// the hand plus the angular velocity crossed with the hilt-to-tip vector.
static inline bool vr_tip_velocity(const float q[4], const float v[3], const float w[3], float out[3]) {
    const float x = q[0], y = q[1], z = q[2], s = q[3];
    if (!(fabsf(x*x + y*y + z*z + s*s - 1) < .02f)) return false;
    const float b[3] = {-1.6f*(x*z + s*y), -1.6f*(y*z - s*x), -.8f*(1 - 2*(x*x + y*y))};
    out[0] = v[0] + w[1]*b[2] - w[2]*b[1];
    out[1] = v[1] + w[2]*b[0] - w[0]*b[2];
    out[2] = v[2] + w[0]*b[1] - w[1]*b[0];
    return isfinite(vr_speed2(out));
}

typedef struct {
    uint16_t bit, angle;
} VrSlash;

// Eye axes: right, up, back. Leave thrusts and withdrawals to the game.
static inline VrSlash vr_slash(const float v[3]) {
    const float across = v[0]*v[0] + v[1]*v[1], total = vr_speed2(v);
    if (!isfinite(total) || !(across > 0 && across >= .36f*total)) return (VrSlash){0};
    const int k = ((int)lroundf(atan2f(-v[0], v[1]) * 1.273239545f) + 8) % 8;
    return (VrSlash){(uint16_t)(1u << ((k + 4) & 7)), (uint16_t)(k * 0x2000)};
}

typedef struct {
    uint64_t last, quiet;
    bool armed;
    VrSlash stroke;
} VrSwing;

typedef enum { VR_IDLE, VR_START, VR_CONTINUE } VrSwingAction;

// One chance per stroke. A native attack or axial motion consumes that
// chance too. Do not start a slash on a fast first sample after a gap.
static inline VrSwingAction vr_swing_step(VrSwing *s, uint64_t ns, const float v[3],
                                          float threshold, bool enabled, bool native) {
    const float speed2 = vr_speed2(v);
    if (!ns || !enabled || !(threshold > 0) || !isfinite(speed2)) {
        *s = (VrSwing){0};
        return VR_IDLE;
    }
    if (ns < s->last || ns - s->last > VR_MOTION_GAP) *s = (VrSwing){0};
    if (native) {
        *s = (VrSwing){.last = ns};
        return VR_IDLE;
    }
    if (ns == s->last) return s->stroke.bit ? VR_CONTINUE : VR_IDLE;
    s->last = ns;
    if (speed2 < .36f*threshold*threshold) {
        s->stroke = (VrSlash){0};
        if (!s->quiet) s->quiet = ns;
        if (ns - s->quiet >= VR_REARM_NS) s->armed = true;
        return VR_IDLE;
    }
    s->quiet = 0;
    const VrSlash dir = vr_slash(v);
    if (s->stroke.bit) {
        // Keep the initial sector through small changes in the arc. Never
        // drag the same hit into a pullback or a reversal.
        unsigned delta = (unsigned)(dir.angle - s->stroke.angle) & 0xffffu;
        if (dir.bit && (delta <= 0x2000u || delta >= 0xe000u)) return VR_CONTINUE;
        s->stroke = (VrSlash){0};
    }
    if (!s->armed || speed2 <= threshold*threshold) return VR_IDLE;
    s->armed = false;
    if (!dir.bit) return VR_IDLE;
    s->stroke = dir;
    return VR_START;
}

typedef struct {
    uint64_t since, last;
    unsigned epoch;
    bool held;
} VrCharge;

// Allow jitter compensation only after a steady hold. A slash releases
// immediately, even when it starts inside the upward cone.
static inline bool vr_charge_step(VrCharge *s, uint64_t ns, unsigned epoch, bool sword,
                                  float up, float speed2, const float gyro[3], float impulse2) {
    if (s->epoch != epoch || ns < s->last || ns - s->last > VR_MOTION_GAP) *s = (VrCharge){0};
    if (!ns || !sword || !(up >= (s->held ? .72f : .80f) && speed2 < .35f*.35f &&
                           vr_speed2(gyro) < .12f*.12f && impulse2 < .25f*.25f)) {
        *s = (VrCharge){0};
        return false;
    }
    if (!s->since) s->since = ns;
    s->last = ns;
    s->epoch = epoch;
    s->held = ns - s->since >= VR_CHARGE_NS;
    return s->held;
}
