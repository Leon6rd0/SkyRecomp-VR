#pragma once
#include <stdbool.h>
#include <stdint.h>

int rt_frame_rate(void);
uint64_t rt_frame_period_ns(void);
float rt_frame_scale(void);
bool rt_headset_paced(void);  // VR at a high frame rate: OpenXR's frame wait paces frames, not the game's limiter
extern _Atomic int g_rt_headset_hz;   // (vr.c) the headset's nominal refresh rate while a session runs, else 0
// Quest can report two 90 Hz startup predictions before settling at 72 Hz.
// Ignore single-period glitches and frame divisors below the display range.
typedef struct { int candidate, samples; } RtDisplayClock;
static inline int rt_display_sample(RtDisplayClock *clock, int64_t period_ns) {
    int hz = period_ns > 1000000 ? (int)(1e9 / (double)period_ns + 0.5) : 0;
    if (hz < 60 || hz > 144) {
        *clock = (RtDisplayClock){0};
        return 0;
    }
    if (clock->candidate != hz) *clock = (RtDisplayClock){hz, 0};
    if (clock->samples < 3) ++clock->samples;
    return clock->samples >= 3 ? hz : 0;
}

float rt_sky_frame_step(float original);
float rt_sky_frame_ms(float original);
// The game's own swap interval, as its frame timer reads it (runtime/hle/framepace.c): 1 = 60 Hz, 2 = the game's
// own 30 fps mode (its frame timer advances two world steps per frame then). On a console the compositor holds
// each present that many vsyncs; here the present pacer (hle/framepace.c rt_present_pace) does, so the world keeps real-time
// speed - without it a 30 fps mode presents at 60 and every animation runs twice as fast.
void rt_game_interval_seen(uint32_t interval);
uint32_t rt_game_interval(void);
