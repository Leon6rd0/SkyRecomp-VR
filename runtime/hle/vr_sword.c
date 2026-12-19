// VR: the sword's hits follow the blade in your hand (VR Options > Sword Hits Follow Your Hand; [VR] sword_hitbox).
//
// The game keeps Link's sword as a swept line inside his actor, at +0x66e4 (his actor: the pointer at main+0x18299d0):
// four world positions - the blade's tip (80 units along the sword model's +X from its hilt), a point near its base
// (12 units along), and both of last frame's. A slash's hits are the three attack colliders the update builds from it
// (SWORD_COLLIDER below). Link's update (main+0xab7cf4) writes both every frame; it is called through his vtable, so it
// can be wrapped (hle_override). Right after it runs, while VR runs in 1st person with the right controller tracked and
// the sword drawn, the line and the colliders become the blade held by the right controller: along the grip's forward
// axis (-z, the way a held sword points), this update's and the last one's. The game still decides when Link swings
// (its motion controls); where the blade is when it does - what it hits - is now your hand's, Z-targeting or not.
//
// Swings of their own (VR Options > Swings Hit on Their Own; [VR] sword_free_swings): the colliders only hit while
// Link's update hands them to the collision manager (cCcS, the pointer at main+0x2c24548) for that frame - Set
// (main+0xfd5f7c: into its attack list, if the attack bit, bit 0 of the collider's first word, is set) and its priority
// list (main+0xfd3ddc on manager +0x6068) - which it does only during its own slash. So when the blade in your hand moves
// fast and the game isn't slashing, the hook does it itself, every update until the blade slows down: the swing starts
// like the game's own (main+0xa6d158: the attack's direction, damage and radius, its hits on targets reset), and each
// update registers the three colliders. The direction is the blade's initial velocity across your view, one of the game's eight
// (a bit in +0x0c of each collider and Link +0x41e, 0x1 down, then counter-clockwise: 0x2 down-right, 0x4 right ...
// 0x80 down-left; with an angle in +0x0e, 0 = up, 0x4000 = left), so guarding enemies see the swing you made.
// Native attacks keep their own direction and take priority. Found headset-free: a slash's collider dumped update by update (the direction and angle
// written at its start, the radius 20 -> 45, the swept vector), the registration read off Link's slash code, and a
// collider armed by hand outside a slash processed by the manager only once it is Set (its bounds follow it).
//
// Drawn or sheathed comes from the game's own line: sheathed, its base point sits 19-20 units from Link's eye point
// (main+0x1829a30, runtime/hle/player.c) on his back; drawn, further out in his hand. (Measured in the original
// implementation: the hilt on his back is ~25 units from his head, held 40 or more.)
//
// Found with a memory search for positions that keep their place in the drawn hilt's own frame while the sword swings,
// and the update by watching who writes them (marclemieux64/SkyRecomp PR; first done in a separate VR build:
// "sword hit line"). Diagnostics: SKYRECOMP_SWORD_LOG=1 logs what is written every 120 frames.
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL_timer.h>

#include "../hle.h"
#include "../vr/vr_rig.h"
#include "../vr/vr_combat.h"
#include "../vr/vr_settings.h"

#define PLAYER_UPDATE (MAIN_BASE + 0xab7cf4)
#define PLAYER_ACTOR_REF (MAIN_BASE + 0x18299d0)
#define PLAYER_EYE (MAIN_BASE + 0x1829a30)
#define SWORD_LINE 0x66e4
#define SWORD_TRAIL_ON 0x3bc  // (in the line's structure: u32, the slash trail drawn while set)
#define BASE_AT 12.0f   // game units along the blade from the grip: the game's own base point
#define TIP_AT 80.0f    // ... and its tip
#define DRAWN_AT 30.0f  // the line's base further than this from Link's eye point: drawn (sheathed: 19-20)
#define SHEATHED_AT 25.0f
#define DRAWN_MAX 200.0f
// Swings of their own only once play has settled: Link's own eye point (not a cached one), the 1st-person view placed,
// the game not paused, and the sword in your hand this many updates. (Allowed from the start, one fired while the game
// was still spawning him - a slash started on him then: the hands were learned the wrong way round, the HUD yellow.)
#define FREE_READY_UPDATES 60
// The sword's three attack colliders (capsules, 0x1f0 apart from Link +0x12c8): what a slash actually hits with. Each
// holds its capsule's two ends in the world at +0x178 and +0x184 (radius ~45): the first from the blade's base to a point
// REACH out along it, the second from last update's end point to this one's, the third from the base to last update's
// end - together the arc the blade swept. The game builds them from its own sword during Link's update and takes their
// bounds from them only afterwards (the bounds read one update behind right after it), so ends written after the
// update are the ones its hits use. Measured headset-free: moving them 2 m up keeps a bush in front of Link whole
// through three slashes; moving only the line at +0x66e4 doesn't (it has already been read by then).
#define SWORD_COLLIDER 0x12c8
#define SWORD_COLLIDER_STRIDE 0x1f0
#define CAPSULE_START 0x178
#define CAPSULE_END 0x184
#define REACH_DEFAULT 128.0f  // the game's own: its first capsule ~128 units from the base along the blade
// Swings of their own (see the top). The collider objects start 0x40 before SWORD_COLLIDER (their vtables).
#define SWORD_OBJECT (SWORD_COLLIDER - 0x40)
#define CC_MANAGER_REF (MAIN_BASE + 0x2c24548)
#define CC_SET (MAIN_BASE + 0xfd5f7c)       // (manager, collider)
#define CC_PRIORITY (MAIN_BASE + 0xfd3ddc)  // (manager + CC_PRIORITY_AT, collider, 1)
#define CC_PRIORITY_AT 0x6068
#define CC_AT_COUNT 0x5a08                  // u16; the attack list's pointers from +0x8 (at most 0x200)
#define SWORD_ATTACK_START (MAIN_BASE + 0xa6d158)  // (Link, 0, direction; s0 60, s1 45: the game's slash)
#define LINK_ATTACK_DIR 0x41e               // u16, the attack's direction bit (also each collider +0x0c; angle +0x0e)
extern bool vr_running(void);
extern uint64_t renderer_present_count(void);

static GuestFn g_player_update;
static _Atomic bool g_spatial;  // (the sword out in 1st person: the Joy-Con's turn is the blade's - JoyConTranslator)
bool vr_sword_spatial(void) { return atomic_load(&g_spatial); }
static _Atomic bool g_out;  // the sword drawn in 1st person, in your hand (vr_rig.c: the view doesn't follow his slashes)
bool vr_sword_out(void) { return atomic_load(&g_out); }
static float g_shift[3];
static bool g_shift_on;

static bool sword_drawn(const float *line, const float *e) {
    static bool drawn;
    static int count;
    const float d[3] = {line[3] - e[0], line[4] - e[1], line[5] - e[2]};
    const float dist = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    // (a margin, and some patience: a swing past the head doesn't sheathe it. Farther than DRAWN_MAX: not a sword in
    // his hand but a line not set up yet - spawning, loading)
    const bool want = dist < DRAWN_MAX && (drawn ? !(dist < SHEATHED_AT) : dist > DRAWN_AT);
    if (want != drawn) {
        if (++count >= (drawn ? 10 : 3)) drawn = want, count = 0;
    } else count = 0;
    return drawn;
}

static void set_direction(uint64_t pl, uint16_t bit, uint16_t angle) {
    *(uint16_t *)(uintptr_t)(pl + LINK_ATTACK_DIR) = bit;
    for (int k = 0; k < 3; k++) {
        uint8_t *col = (uint8_t *)(uintptr_t)(pl + SWORD_COLLIDER + SWORD_COLLIDER_STRIDE * k);
        *(uint16_t *)(col + 0x0c) = bit;
        *(uint16_t *)(col + 0x0e) = angle;
    }
}

// The game handed the colliders to the manager this update (its own slash).
static bool game_registered(uint64_t pl) {
    const uint64_t m = *(const uint64_t *)(uintptr_t)CC_MANAGER_REF;
    if (!m) return false;
    const unsigned n = *(const uint16_t *)(uintptr_t)(m + CC_AT_COUNT);
    for (unsigned i = 0; i < n && i < 0x200; i++) {
        const uint64_t p = *(const uint64_t *)(uintptr_t)(m + 8 + 8 * i);
        if (p >= pl + SWORD_OBJECT && p < pl + SWORD_OBJECT + 3 * SWORD_COLLIDER_STRIDE) return true;
    }
    return false;
}

static void guest_calls_start(Cpu *c, uint64_t saved[31], uint64_t *sp, uint64_t *pc) {
    memcpy(saved, c->x, 31 * sizeof(uint64_t)), *sp = c->sp, *pc = c->pc;
}
static void guest_calls_end(Cpu *c, const uint64_t saved[31], uint64_t sp, uint64_t pc) {
    memcpy(c->x, saved, 31 * sizeof(uint64_t)), c->sp = sp, c->pc = pc;
}

// The game's slash start, with the direction swung (resets the hits: one swing hits each target once).
static void free_swing_start(Cpu *c, uint64_t pl, uint16_t bit) {
    uint64_t saved[31], sp, pc;
    const __uint128_t v0 = c->v[0], v1 = c->v[1];
    guest_calls_start(c, saved, &sp, &pc);
    c->x[0] = pl, c->x[1] = 0, c->x[2] = bit;
    c->v[0] = 0x42700000u, c->v[1] = 0x42340000u;  // (60, 45: as the game passes them)
    guest_call(c, SWORD_ATTACK_START);
    c->v[0] = v0, c->v[1] = v1;
    guest_calls_end(c, saved, sp, pc);
}

static void free_swing_register(Cpu *c, uint64_t pl) {
    const uint64_t m = *(const uint64_t *)(uintptr_t)CC_MANAGER_REF;
    if (!m) return;
    uint64_t saved[31], sp, pc;
    guest_calls_start(c, saved, &sp, &pc);
    for (int k = 0; k < 3; k++) {
        const uint64_t obj = pl + SWORD_OBJECT + SWORD_COLLIDER_STRIDE * k;
        *(uint32_t *)(uintptr_t)(pl + SWORD_COLLIDER + SWORD_COLLIDER_STRIDE * k) |= 1u;  // (the attack bit)
        c->x[0] = m, c->x[1] = obj;
        guest_call(c, CC_SET);
        c->x[0] = m + CC_PRIORITY_AT, c->x[1] = obj, c->x[2] = 1;
        guest_call(c, CC_PRIORITY);
    }
    guest_calls_end(c, saved, sp, pc);
}

static void player_update_hook(Cpu *c) {
    const uint64_t pl = c->x[0];
    g_player_update(c);
    // (only in play, not the title screen's Link the update also serves: his eye point is valid then. Compared with
    // the actor main+0x18299d0 points to, the hook never acted: in play the update is called with another pointer,
    // and that one read 0 at the time)
    // (his eye point - read as the game has it; failing that, as the other actors' updates saw it this frame,
    // runtime/hle/vr_slingshot.c. With VR off this build's player pointer and eye point read 0)
    extern bool player_eye(float eye[3]), vr_player_eye_cached(float eye[3]);
    float eye[3];
    const bool live_eye = player_eye(eye);
    static bool have_last;
    static int ready_updates;
    static unsigned epoch;
    static uint64_t last_ns;
    static VrSwing swing;
    if (!live_eye && !vr_player_eye_cached(eye)) {
        have_last = false;
        ready_updates = 0;
        atomic_store(&g_spatial, false);
        atomic_store(&g_out, false);
        return;
    }
    static int said;
    if (!said++) LOG("[sword] Link's update in play (called with %llx)\n", (unsigned long long)pl);
    float *line = (float *)(uintptr_t)(pl + SWORD_LINE);  // tip, base, last tip, last base
    float *cap[3];  // the three capsules' ends: start xyz, end xyz
    for (int k = 0; k < 3; k++) cap[k] = (float *)(uintptr_t)(pl + SWORD_COLLIDER + SWORD_COLLIDER_STRIDE * k + CAPSULE_START);
    if (g_shift_on) {  // (test: the game's own hits moved by that much - a slash then misses what's in front of Link)
        for (int p = 0; p < 4; p++) for (int i = 0; i < 3; i++) line[p * 3 + i] += g_shift[i];
        for (int k = 0; k < 3; k++) for (int i = 0; i < 6; i++) cap[k][i] += g_shift[i % 3];
        return;
    }
    static float last[6], last_end[3];
    extern bool vr_game_paused(void), menu_input_captured(void);
    const bool drawn = g_vr_config.view_mode == 1 && vr_running() && sword_drawn(line, eye);
    atomic_store(&g_out, drawn);
    // Keep the original spawn guard, but don't make a tracked hand wait a
    // second after every brief occlusion. A new epoch starts at rest.
    if (!drawn || !live_eye || vr_rig_settling()) ready_updates = 0;
    else if (ready_updates < FREE_READY_UPDATES) ready_updates++;
    VrBladeSample sample;
    const bool on = drawn && live_eye && g_vr_config.sword_hitbox && !vr_game_paused() &&
                    !menu_input_captured() && vr_rig_blade_sample(SDL_GetTicksNS(), &sample);
    atomic_store(&g_spatial, on && g_vr_config.sword_swing_hits);
    if (!on) { have_last = false; return; }
    if (!have_last || sample.epoch != epoch || sample.ns < last_ns || sample.ns - last_ns > VR_MOTION_GAP) {
        swing = (VrSwing){0};
        have_last = false;
    }
    last_ns = sample.ns;
    epoch = sample.epoch;
    const float *grip = sample.grip;
    float blade[6];  // tip, base: along the grip's -z
    for (int i = 0; i < 3; i++) {
        blade[i] = grip[i * 4 + 3] - grip[i * 4 + 2] * TIP_AT;
        blade[3 + i] = grip[i * 4 + 3] - grip[i * 4 + 2] * BASE_AT;
    }
    if (!have_last) memcpy(last, blade, sizeof last);
    float game_tip[3];  // (the game's own tip, for the log: how far the blade in your hand is from it)
    memcpy(game_tip, line, sizeof game_tip);
    memcpy(line, blade, sizeof blade);
    memcpy(line + 6, last, sizeof last);
    // The slash's trail (the white swoosh) is drawn from this line's structure - a history of the blade's points
    // further in (+0x90, +0x144..+0x168, +0x228) - while its word at +0x3bc is set (1 during a slash). Cleared after
    // the update, no trail is drawn; the rest of the slash (its sounds, its hits) is untouched. Found headset-free,
    // screenshots mid-slash: moving the line 3 m changed nothing, collapsing the history thinned the trail to a streak,
    // and clearing the structure's last 12 bytes, then only +0x3bc, left none. SKYRECOMP_VR_SWORD_TRAIL=1 keeps it.
    static int trail = -1;
    if (trail < 0) trail = getenv("SKYRECOMP_VR_SWORD_TRAIL") != NULL;
    if (!trail) *(uint32_t *)((uint8_t *)line + SWORD_TRAIL_ON) = 0;
    {   // the hits: the three capsules from the blade in your hand, the game's own reach along it
        static float reach = REACH_DEFAULT;
        const float gx = cap[0][3] - cap[0][0], gy = cap[0][4] - cap[0][1], gz = cap[0][5] - cap[0][2];
        const float g = sqrtf(gx * gx + gy * gy + gz * gz);  // (the game's own, while it slashes)
        if (g > 60.0f && g < 250.0f) reach = g;
        float end[3];
        for (int i = 0; i < 3; i++) end[i] = blade[3 + i] - grip[i * 4 + 2] * reach;
        if (!have_last) memcpy(last_end, end, sizeof end);
        memcpy(cap[0], blade + 3, 3 * sizeof(float)), memcpy(cap[0] + 3, end, sizeof end);
        memcpy(cap[1], last_end, sizeof end), memcpy(cap[1] + 3, end, sizeof end);
        memcpy(cap[2], blade + 3, 3 * sizeof(float)), memcpy(cap[2] + 3, last_end, sizeof end);
        memcpy(last_end, end, sizeof end);
    }
    // The game's own slashes come from its motion controls: while the sword is out the right Joy-Con's turn the game
    // reads is the blade's turn in space (g_spatial; runtime/nvn/vulkan/JoyConTranslator.cpp), the arm's swing
    // included, rather than the wrist's. Swings of their own (below) hit without one.
    const bool enabled = sample.measured && ready_updates >= FREE_READY_UPDATES && g_vr_config.sword_free_swings;
    const bool native = enabled && game_registered(pl);
    const VrSwingAction action = vr_swing_step(&swing, sample.ns, sample.velocity,
                                                g_vr_config.sword_swing_speed, enabled, native);
    if (action != VR_IDLE) {
        if (action == VR_START) {
            free_swing_start(c, pl, swing.stroke.bit);
            static int trace = -1;
            if (trace < 0) trace = getenv("SKYRECOMP_SWORD_LOG") != NULL;
            if (trace) LOG("[sword] physical slash %.1f m/s, direction %#x (angle %#06x)\n",
                           sqrtf(vr_speed2(sample.velocity)), swing.stroke.bit, swing.stroke.angle);
        }
        set_direction(pl, swing.stroke.bit, swing.stroke.angle);
        free_swing_register(c, pl);
    }
    memcpy(last, blade, sizeof last);
    have_last = true;
    static int log = -1;
    static uint64_t logged;
    if (log < 0) log = getenv("SKYRECOMP_SWORD_LOG") != NULL;
    if (log && renderer_present_count() >= logged + 120) {
        logged = renderer_present_count();
        const float gx = blade[0] - game_tip[0], gy = blade[1] - game_tip[1], gz = blade[2] - game_tip[2];
        LOG("[sword] hit line from the right controller: tip %.1f %.1f %.1f, base %.1f %.1f %.1f; the game's tip %.1f %.1f %.1f "
            "(%.0f away); his eye point %.1f %.1f %.1f\n", blade[0], blade[1], blade[2], blade[3], blade[4], blade[5],
            game_tip[0], game_tip[1], game_tip[2], sqrtf(gx * gx + gy * gy + gz * gz), eye[0], eye[1], eye[2]);
    }
}

void vr_sword_init(void) {  // (main.c, after the game code is loaded)
    const char *s = getenv("SKYRECOMP_SWORD_SHIFT");  // (test) "x y z": the game's own line moved by that much instead
    g_shift_on = s && sscanf(s, "%f %f %f", &g_shift[0], &g_shift[1], &g_shift[2]) == 3;
    g_player_update = dispatch_lookup(PLAYER_UPDATE);
    if (g_player_update) hle_override(PLAYER_UPDATE, player_update_hook, "vr_sword_player_update");
    LOG("[sword] Link's update %s%s\n", g_player_update ? "hooked" : "not found (the sword's hits stay the game's)",
        g_shift_on ? "; test: his sword's hit line moved" : "");
}
