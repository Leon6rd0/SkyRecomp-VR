// Pure, per-sample policies for the OpenXR controls. Times are nanoseconds.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <math.h>

typedef struct {
    int axis;  // -1 down, 1 up, 2 horizontal
    int mode;
    bool wait_center;
    int64_t last;
} VrRightStick;

typedef struct {
    float degrees;
    int dpad;
    float camera;
} VrStickOutput;

typedef struct {
    int mode;
    bool rotate_walk;
} VrStickRoute;

// Theatre uses the game's camera and movement frame even when the player
// chose native camera control for first person. Keep D-pad gestures available.
static inline VrStickRoute vr_stick_route(bool in_world, bool first_person, bool theatre, int turn_mode) {
    bool free_walk = in_world && !theatre;
    return (VrStickRoute){.mode = free_walk && first_person ? turn_mode : 2,
                          .rotate_walk = free_walk};
}

// A held direction from a camera-relative sequence must not suddenly
// walk in the headset's direction. Leave steering alone during the sequence.
typedef struct { bool following, wait; } VrWalkHandoff;
static inline bool vr_walk_held(VrWalkHandoff *s, bool active, bool following, float x, float y) {
    if (!active) {
        *s = (VrWalkHandoff){0};
        return false;
    }
    if (s->following && !following) s->wait = true;
    s->following = following;
    if (following || (fabsf(x) < .2f && fabsf(y) < .2f)) s->wait = false;
    return s->wait;
}

// A single gesture owns the stick until it returns to centre. Modes 0/1
// turn the VR reference, 2 passes horizontal input to the game's camera.
static inline VrStickOutput vr_stick_step(VrRightStick *s, float x, float y, int64_t now,
                                        int mode, float angle, float speed, bool blocked) {
    VrStickOutput out = {0};
    if (blocked || !isfinite(x) || !isfinite(y) || now <= 0) {
        *s = (VrRightStick){.wait_center = true};
        return out;
    }
    float ax = fabsf(x), ay = fabsf(y);
    int64_t dt = s->last && now >= s->last ? now - s->last : 0;
    if (s->last && (s->mode != mode || now < s->last || dt > 120000000))
        s->wait_center = true;
    s->mode = mode;
    s->last = now;
    if (s->wait_center) {
        s->axis = 0;
        if (ax < 0.25f && ay < 0.25f) s->wait_center = false;
        return out;
    }
    if (s->axis == 2 && ax < 0.25f && ay < 0.25f) s->axis = 0;
    if (s->axis == 1 || s->axis == -1) {
        if (s->axis * y < 0.4f) {
            s->axis = 0;
            s->wait_center = ax >= 0.3f || ay >= 0.4f;
            return out;
        }
    } else if (!s->axis && ay > 0.6f && ay > ax) {
        s->axis = y > 0 ? 1 : -1;
    }
    if (s->axis == 1 || s->axis == -1) {
        out.dpad = s->axis;
    } else if (mode == 2) {
        if (ax > 0.4f && ax > ay) s->axis = 2;
        out.camera = x;
    } else if (mode == 0) {
        if (!s->axis && ax > 0.7f && ax > ay) {
            s->axis = 2;
            out.degrees = copysignf(angle, x);
        }
    } else if (ax > 0.18f && ax > ay) {
        if (ax > 0.4f) s->axis = 2;
        float t = fminf(1.0f, (ax - 0.18f) / 0.82f);
        out.degrees = copysignf(t * speed * fminf(0.05f, (float)dt * 1e-9f), x);
    }
    return out;
}

// Touch lacks three dedicated buttons. Press the left stick first,
// then click the right stick (Y) or deflect it horizontally (D-pad).
// A turn already in progress cannot become a shortcut. After a shortcut
// both controls must return to neutral before either resumes its own job.
typedef struct {
    bool ready, consumed;
    int key;  // -1 left, 1 right, 2 Y, 3 temporary theatre
} VrShortcut;

static inline int vr_shortcut_step(VrShortcut *s, bool live, bool left, bool pending,
                                   bool click, float x, float y, bool allow_view) {
    const bool centre = !click && fabsf(x) < .25f && fabsf(y) < .25f;
    if (!live || !isfinite(x) || !isfinite(y)) {
        *s = (VrShortcut){0};
        return 0;
    }
    if (s->consumed) {
        if (!left && centre) *s = (VrShortcut){.ready = true};
        else if (!left || s->key == 3 || (s->key == 2 ? !click : s->key*x < .4f)) s->key = 0;
        return s->key;
    }
    if (!left || !pending) {
        s->ready = centre;
        return 0;
    }
    if (!s->ready) {
        s->ready = centre;
        return 0;
    }
    if (click) s->key = 2;
    else if (fabsf(x) > .7f && fabsf(x) > fabsf(y)) s->key = x < 0 ? -1 : 1;
    else if (allow_view && y < -.6f && -y > fabsf(x)) s->key = 3;
    else if (fabsf(y) > .6f) s->ready = false;
    s->consumed = s->key != 0;
    return s->key;
}

// Preserve the 60 Hz small-motion response over different frame rates.
static inline float vr_pointer_blend(float angle, float seconds) {
    if (angle >= 0.035f || !(seconds > 0.0f) || seconds > 0.15f) return 1.0f;
    float a = fmaxf(0.12f, angle / 0.035f);
    return 1.0f - powf(1.0f - a, 60.0f * seconds);
}

typedef struct {
    int hand;
    bool active, down, blocked[2], light[2];
} VrMenuPointer;

// A light squeeze selects the pointing hand. A firm press may click once.
// Keep ownership through a drag. Don't transfer a held click between hands.
static inline bool vr_menu_press(VrMenuPointer *p, const float pull[2], const bool tracked[2]) {
    bool fresh[2], press[2];
    for (int h = 0; h < 2; h++) {
        if (!p->active || !tracked[h] || !isfinite(pull[h])) p->blocked[h] = true;
        if (tracked[h] && pull[h] < 0.35f) p->blocked[h] = false;
        const bool light = tracked[h] && pull[h] > (p->light[h] ? 0.08f : 0.15f);
        fresh[h] = light && !p->light[h] && !p->blocked[h];
        p->light[h] = light;
        press[h] = !p->blocked[h] && pull[h] > 0.55f;
    }
    p->active = true;
    if (!tracked[p->hand] || !(pull[p->hand] >= 0.35f)) p->down = false;
    int other = 1 - p->hand;
    if (!p->down && !press[p->hand] && tracked[other] &&
        (!tracked[p->hand] || press[other] || fresh[other])) p->hand = other;
    for (int h = 0; h < 2; h++) if (press[h]) p->blocked[h] = true;
    return press[p->hand] && !p->down;
}

// Quaternions q and -q represent the same pose. Measure only the shortest
// twist about local Z. A pure half turn about a transverse axis has no twist.
static inline float vr_handle_twist(const float start[4], const float q[4]) {
    const float w = start[3]*q[3] + start[0]*q[0] + start[1]*q[1] + start[2]*q[2];
    const float z = start[3]*q[2] - start[2]*q[3] - start[0]*q[1] + start[1]*q[0];
    if (!(w*w + z*z > 1e-8f)) return 0;
    return 2.0f * atan2f(fabsf(z), fabsf(w));
}

static inline bool vr_handle_release(int64_t *since, int64_t now, float grip, bool tracked) {
    if (!tracked || !isfinite(grip)) { *since = 0; return true; }
    if (grip >= 0.20f) { *since = 0; return false; }
    if (!*since || now < *since) *since = now;
    return now - *since >= 90000000;
}

static inline int vr_handle_pick(const bool near[2], const float distance2[2],
                                 const bool squeeze[2]) {
    bool left = near[0] && squeeze[0], right = near[1] && squeeze[1];
    if (left && right) return distance2[1] < distance2[0] ? 1 : 0;
    return left ? 0 : right ? 1 : -1;
}

// Capture a grip only on a successful grab. If the handle disappears,
// wait for a real release before sending that grip to the game again.
// An inactive or overlay-captured frame supplies synthetic zeroes.
static inline void vr_handle_consume(bool consumed[2], int hand, const float grip[2], bool live) {
    for (int h = 0; h < 2; h++) {
        if (h == hand) consumed[h] = true;
        else if (live && isfinite(grip[h]) && grip[h] < 0.20f) consumed[h] = false;
    }
}
