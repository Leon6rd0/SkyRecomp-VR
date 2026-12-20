#pragma once

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

typedef struct {
    uint64_t stage;
    uint16_t entry;
    float eye[3];
    bool seen, frozen;
} PlayerEyeHistory;

// A changed eye always supersedes the prior sample. A stationary player
// in the same room does not trigger the cross-room check.
static inline bool player_eye_frozen(PlayerEyeHistory *last, uint64_t stage, uint16_t entry, const float eye[3]) {
    if (!last->seen || memcmp(last->eye, eye, sizeof last->eye)) {
        last->frozen = false;
        memcpy(last->eye, eye, sizeof last->eye);
    } else if (last->stage != stage || last->entry != entry) {
        last->frozen = true;
    }
    last->seen = true;
    last->stage = stage;
    last->entry = entry;
    return last->frozen;
}

// Allow two eye heights of horizontal motion. In water the eye can remain
// on the surface while the player dives, so vertical distance is irrelevant.
static inline bool player_eye_near(const float eye[3], const float *position) {
    return position && fabsf(eye[0] - position[0]) <= 300.0f && fabsf(eye[2] - position[2]) <= 300.0f;
}
