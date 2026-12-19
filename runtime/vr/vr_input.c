// VR controller input: one OpenXR action set whose actions are a virtual pair of Joy-Cons, suggested bindings for
// each supported controller, and the per-frame sample handed to the Joy-Con translator
// (runtime/nvn/vulkan/JoyConTranslator.h). Players can rebind every action in SteamVR's controller bindings.
//
// Default layout, Valve Index (primary):
//   left   thumbstick: stick (move), click: L-stick | trigger: ZL (target) | grip: L | A: Minus | B: Plus
//          trackpad press: d-pad (direction on the pad)
//   right  thumbstick: stick | trigger: ZR | grip: R | A: A | B: B | trackpad press: X
//   Pointing (aim pose) of each hand is that Joy-Con's orientation: swing, thrust, point.
#include "vr.h"

#if !defined(__APPLE__) && !defined(SKYRECOMP_NO_OPENXR) && __has_include(<openxr/openxr.h>) && \
    __has_include(<openxr/openxr_platform.h>)

#include <SDL3/SDL_timer.h>
#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hle.h"
#include "vr_xr.h"
#include "vr_internal.h"
#include "vr_settings.h"
#include "vr_rig.h"
#include "vr_interaction.h"
#include "vr_combat.h"
#include "nvn/vulkan/JoyConTranslator.h"

enum {
    ACT_LEFT_STICK, ACT_RIGHT_STICK, ACT_DPAD,                      // vector2
    ACT_ZL, ACT_ZR, ACT_L, ACT_R,                                   // float
    ACT_A, ACT_B, ACT_X, ACT_PLUS, ACT_MINUS, ACT_LSTICK, ACT_RSTICK, ACT_DPAD_PRESS,  // boolean
    ACT_LEFT_AIM, ACT_RIGHT_AIM,                                    // pose used by the Joy-Con motion emulation
    ACT_LEFT_GRIP, ACT_RIGHT_GRIP,                                  // grip poses: the wrist HUD
    ACT_LEFT_HAPTIC, ACT_RIGHT_HAPTIC,                              // vibration (the settings menu's clicks)
    ACT_COUNT
};

static const struct { const char *name, *label; XrActionType type; uint32_t button; } action_defs[ACT_COUNT] = {
    [ACT_LEFT_STICK] = {"left_stick", "Left stick (move)", XR_ACTION_TYPE_VECTOR2F_INPUT, 0},
    [ACT_RIGHT_STICK] = {"right_stick", "Right stick", XR_ACTION_TYPE_VECTOR2F_INPUT, 0},
    [ACT_DPAD] = {"dpad", "D-pad direction", XR_ACTION_TYPE_VECTOR2F_INPUT, 0},
    [ACT_ZL] = {"zl", "ZL (target)", XR_ACTION_TYPE_FLOAT_INPUT, 0},
    [ACT_ZR] = {"zr", "ZR", XR_ACTION_TYPE_FLOAT_INPUT, 0},
    [ACT_L] = {"l", "L", XR_ACTION_TYPE_FLOAT_INPUT, 0},
    [ACT_R] = {"r", "R", XR_ACTION_TYPE_FLOAT_INPUT, 0},
    [ACT_A] = {"a", "A", XR_ACTION_TYPE_BOOLEAN_INPUT, SKY_JC_A},
    [ACT_B] = {"b", "B", XR_ACTION_TYPE_BOOLEAN_INPUT, SKY_JC_B},
    [ACT_X] = {"x", "X", XR_ACTION_TYPE_BOOLEAN_INPUT, SKY_JC_X},
    [ACT_PLUS] = {"plus", "Plus", XR_ACTION_TYPE_BOOLEAN_INPUT, SKY_JC_PLUS},
    [ACT_MINUS] = {"minus", "Minus", XR_ACTION_TYPE_BOOLEAN_INPUT, SKY_JC_MINUS},
    [ACT_LSTICK] = {"left_stick_click", "Left stick click", XR_ACTION_TYPE_BOOLEAN_INPUT, SKY_JC_LSTICK},
    [ACT_RSTICK] = {"right_stick_click", "Right stick click", XR_ACTION_TYPE_BOOLEAN_INPUT, SKY_JC_RSTICK},
    [ACT_DPAD_PRESS] = {"dpad_press", "D-pad press", XR_ACTION_TYPE_BOOLEAN_INPUT, 0},
    [ACT_LEFT_AIM] = {"left_joycon", "Joy-Con (L) pose", XR_ACTION_TYPE_POSE_INPUT, 0},
    [ACT_RIGHT_AIM] = {"right_joycon", "Joy-Con (R) pose", XR_ACTION_TYPE_POSE_INPUT, 0},
    [ACT_LEFT_GRIP] = {"left_hand", "Left hand grip pose", XR_ACTION_TYPE_POSE_INPUT, 0},
    [ACT_RIGHT_GRIP] = {"right_hand", "Right hand grip pose", XR_ACTION_TYPE_POSE_INPUT, 0},
    [ACT_LEFT_HAPTIC] = {"left_haptic", "Left vibration", XR_ACTION_TYPE_VIBRATION_OUTPUT, 0},
    [ACT_RIGHT_HAPTIC] = {"right_haptic", "Right vibration", XR_ACTION_TYPE_VIBRATION_OUTPUT, 0},
};

typedef struct { int action; const char *path; } Binding;
#define L(p) "/user/hand/left/input/" p
#define R(p) "/user/hand/right/input/" p
#define HAPTICS {ACT_LEFT_HAPTIC, "/user/hand/left/output/haptic"}, {ACT_RIGHT_HAPTIC, "/user/hand/right/output/haptic"}

static const Binding index_bindings[] = {
    {ACT_LEFT_STICK, L("thumbstick")}, {ACT_LSTICK, L("thumbstick/click")}, {ACT_ZL, L("trigger/value")},
    {ACT_L, L("squeeze/value")}, {ACT_MINUS, L("a/click")}, {ACT_PLUS, L("b/click")}, {ACT_DPAD, L("trackpad")},
    {ACT_DPAD_PRESS, L("trackpad/force")}, {ACT_LEFT_AIM, L("aim/pose")}, {ACT_LEFT_GRIP, L("grip/pose")},
    {ACT_RIGHT_STICK, R("thumbstick")}, {ACT_ZR, R("trigger/value")},
    {ACT_R, R("squeeze/value")}, {ACT_A, R("a/click")}, {ACT_B, R("b/click")}, {ACT_X, R("trackpad/force")},
    {ACT_RIGHT_AIM, R("aim/pose")}, {ACT_RIGHT_GRIP, R("grip/pose")}, HAPTICS,
};
static const Binding touch_bindings[] = {
    {ACT_LEFT_STICK, L("thumbstick")}, {ACT_LSTICK, L("thumbstick/click")}, {ACT_ZL, L("trigger/value")},
    {ACT_L, L("squeeze/value")}, {ACT_MINUS, L("x/click")}, {ACT_PLUS, L("y/click")}, {ACT_LEFT_AIM, L("aim/pose")},
    {ACT_LEFT_GRIP, L("grip/pose")},
    {ACT_RIGHT_STICK, R("thumbstick")}, {ACT_X, R("thumbstick/click")}, {ACT_ZR, R("trigger/value")},
    {ACT_R, R("squeeze/value")}, {ACT_A, R("a/click")}, {ACT_B, R("b/click")}, {ACT_RIGHT_AIM, R("aim/pose")},
    {ACT_RIGHT_GRIP, R("grip/pose")}, HAPTICS,
};
static const Binding vive_bindings[] = {
    {ACT_LEFT_STICK, L("trackpad")}, {ACT_LSTICK, L("trackpad/click")}, {ACT_ZL, L("trigger/value")},
    {ACT_L, L("squeeze/click")}, {ACT_PLUS, L("menu/click")}, {ACT_LEFT_AIM, L("aim/pose")}, {ACT_LEFT_GRIP, L("grip/pose")},
    {ACT_RIGHT_STICK, R("trackpad")}, {ACT_A, R("trackpad/click")}, {ACT_ZR, R("trigger/value")},
    {ACT_R, R("squeeze/click")}, {ACT_RIGHT_AIM, R("aim/pose")}, {ACT_RIGHT_GRIP, R("grip/pose")}, HAPTICS,
};
static const Binding wmr_bindings[] = {
    {ACT_LEFT_STICK, L("thumbstick")}, {ACT_LSTICK, L("thumbstick/click")}, {ACT_ZL, L("trigger/value")},
    {ACT_L, L("squeeze/click")}, {ACT_PLUS, L("menu/click")}, {ACT_DPAD, L("trackpad")},
    {ACT_DPAD_PRESS, L("trackpad/click")}, {ACT_LEFT_AIM, L("aim/pose")}, {ACT_LEFT_GRIP, L("grip/pose")},
    {ACT_RIGHT_STICK, R("thumbstick")}, {ACT_ZR, R("trigger/value")},
    {ACT_R, R("squeeze/click")}, {ACT_MINUS, R("menu/click")}, {ACT_A, R("trackpad/click")},
    {ACT_RIGHT_AIM, R("aim/pose")}, {ACT_RIGHT_GRIP, R("grip/pose")}, HAPTICS,
};
static const Binding simple_bindings[] = {
    {ACT_ZL, L("select/click")}, {ACT_PLUS, L("menu/click")}, {ACT_LEFT_AIM, L("aim/pose")}, {ACT_LEFT_GRIP, L("grip/pose")},
    {ACT_A, R("select/click")}, {ACT_MINUS, R("menu/click")}, {ACT_RIGHT_AIM, R("aim/pose")}, {ACT_RIGHT_GRIP, R("grip/pose")}, HAPTICS,
};
#undef L
#undef R

static const struct { const char *profile; const Binding *bindings; uint32_t count; } profiles[] = {
    {"/interaction_profiles/valve/index_controller", index_bindings, sizeof index_bindings / sizeof *index_bindings},
    {"/interaction_profiles/oculus/touch_controller", touch_bindings, sizeof touch_bindings / sizeof *touch_bindings},
    {"/interaction_profiles/htc/vive_controller", vive_bindings, sizeof vive_bindings / sizeof *vive_bindings},
    {"/interaction_profiles/microsoft/motion_controller", wmr_bindings, sizeof wmr_bindings / sizeof *wmr_bindings},
    {"/interaction_profiles/khr/simple_controller", simple_bindings, sizeof simple_bindings / sizeof *simple_bindings},
};

static XrSession session = XR_NULL_HANDLE;
static XrActionSet action_set = XR_NULL_HANDLE;
static XrAction actions[ACT_COUNT];
static XrSpace aim_space[2], grip_space[2];
static _Atomic int g_pointer_hand = -1;   // (menu_input) the hand the menu pointer follows, -1 none
static _Atomic bool g_pointer_held;       // the trigger is being pulled: the pointer stays where it was
static _Atomic uint64_t g_last_space;     // (vr_input_sync) the space hands are located in
static bool locate_hand(XrSpace hand, XrSpace space, XrTime time, SkyVrHand *out);

static bool ok(XrResult r, const char *what) {
    if (XR_SUCCEEDED(r)) return true;
    LOG("[vr] %s failed (%d)\n", what, (int)r);
    return false;
}

static bool suggest(XrInstance instance, uint32_t p) {
    XrActionSuggestedBinding b[32];
    uint32_t n = 0;
    for (uint32_t i = 0; i < profiles[p].count && n < 32; i++) {
        if (!ok(p_xrStringToPath(instance, profiles[p].bindings[i].path, &b[n].binding), profiles[p].bindings[i].path))
            return false;
        b[n++].action = actions[profiles[p].bindings[i].action];
    }
    XrPath profile;
    if (!ok(p_xrStringToPath(instance, profiles[p].profile, &profile), profiles[p].profile)) return false;
    XrInteractionProfileSuggestedBinding sb = {.type = XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING,
                                               .interactionProfile = profile, .countSuggestedBindings = n,
                                               .suggestedBindings = b};
    return ok(p_xrSuggestInteractionProfileBindings(instance, &sb), profiles[p].profile);
}

bool vr_input_create(XrInstance instance, XrSession s) {
    XrActionSetCreateInfo si = {.type = XR_TYPE_ACTION_SET_CREATE_INFO};
    snprintf(si.actionSetName, sizeof si.actionSetName, "joycons");
    snprintf(si.localizedActionSetName, sizeof si.localizedActionSetName, "Joy-Cons (Skyward Sword)");
    if (!ok(p_xrCreateActionSet(instance, &si, &action_set), "xrCreateActionSet")) return false;
    for (int i = 0; i < ACT_COUNT; i++) {
        XrActionCreateInfo ai = {.type = XR_TYPE_ACTION_CREATE_INFO, .actionType = action_defs[i].type};
        snprintf(ai.actionName, sizeof ai.actionName, "%s", action_defs[i].name);
        snprintf(ai.localizedActionName, sizeof ai.localizedActionName, "%s", action_defs[i].label);
        if (!ok(p_xrCreateAction(action_set, &ai, &actions[i]), action_defs[i].name)) return false;
    }
    int suggested = 0;
    for (uint32_t p = 0; p < sizeof profiles / sizeof *profiles; p++) suggested += suggest(instance, p);
    if (!suggested) return false;
    XrSessionActionSetsAttachInfo at = {.type = XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO, .countActionSets = 1,
                                        .actionSets = &action_set};
    if (!ok(p_xrAttachSessionActionSets(s, &at), "xrAttachSessionActionSets")) return false;
    for (int h = 0; h < 2; h++) {
        XrActionSpaceCreateInfo as = {.type = XR_TYPE_ACTION_SPACE_CREATE_INFO,
                                      .poseInActionSpace.orientation.w = 1};
        as.action = actions[h ? ACT_RIGHT_AIM : ACT_LEFT_AIM];
        if (!ok(p_xrCreateActionSpace(s, &as, &aim_space[h]), "xrCreateActionSpace(aim)")) return false;
        as.action = actions[h ? ACT_RIGHT_GRIP : ACT_LEFT_GRIP];
        if (!ok(p_xrCreateActionSpace(s, &as, &grip_space[h]), "xrCreateActionSpace(grip)")) return false;
    }
    session = s;
    LOG("[vr] controller actions ready (%d of %d controller profiles bound)\n", suggested,
        (int)(sizeof profiles / sizeof *profiles));
    return true;
}

void vr_input_destroy(void) {
    sky_joycon_reset();
    for (int h = 0; h < 2; h++) {
        if (aim_space[h] && p_xrDestroySpace) p_xrDestroySpace(aim_space[h]);
        if (grip_space[h] && p_xrDestroySpace) p_xrDestroySpace(grip_space[h]);
        aim_space[h] = grip_space[h] = XR_NULL_HANDLE;
    }
    if (action_set && p_xrDestroyActionSet) p_xrDestroyActionSet(action_set);  // (its actions with it)
    action_set = XR_NULL_HANDLE;
    memset(actions, 0, sizeof actions);
    session = XR_NULL_HANDLE;
}

// A short vibration on one hand (amplitude 0..1).
static void haptic(int hand, float amplitude, float ms) {
    if (!session || !p_xrApplyHapticFeedback) return;
    XrHapticActionInfo hi = {.type = XR_TYPE_HAPTIC_ACTION_INFO, .action = actions[hand ? ACT_RIGHT_HAPTIC : ACT_LEFT_HAPTIC]};
    XrHapticVibration v = {.type = XR_TYPE_HAPTIC_VIBRATION, .duration = (XrDuration)(ms * 1e6f),
                           .frequency = XR_FREQUENCY_UNSPECIFIED, .amplitude = amplitude};
    p_xrApplyHapticFeedback(session, &hi, (const XrHapticBaseHeader *)&v);
}

// The settings menu / name entry on the VR panel (ui/menu.mm), from the controllers (after ShipWright VR):
//  - holding the left stick click 0.6 s opens / closes the settings menu; a tap still reaches the game, as a short
//    press when released (at press time a tap can't be told from the start of a hold);
//  - the pointer is the hand that last pulled its trigger (the right one first); the trigger clicks past 0.55 and
//    lets go under 0.35; that hand's stick scrolls; B closes the menu; a click on the panel buzzes;
//  - whatever is held when the menu closes stays hidden from the game until released (the closing click doesn't
//    swing the sword).
static bool menu_input(SkyVrControllers *s) {
    extern bool menu_is_open(void), menu_input_captured(void);
    extern void menu_vr_close(void), menu_vr_toggle(void);
    extern bool vr_menu_ray(float *u, float *v, bool *click);
    extern _Atomic bool g_vr_right_trigger;   // (vr_controls.c: the menu's click)
    extern _Atomic float g_vr_right_stick_y;  // (vr_controls.c: the menu's scrolling)
    const double now = SDL_GetTicksNS() / 1e9;
    static bool stick_was, stick_pending, b_was;
    static double stick_down_at, pulse_until;
    static VrMenuPointer pointer = {.hand = 1};
    static bool was_captured, refocus, wait_stick;
    static uint32_t latch_buttons;
    static bool latch_trigger[2], latch_grip[2], latch_stick[2];

    // Losing focus during a press is not a tap. Cancel the pending gesture
    // before processing the neutral state and releasing the menu pointer.
    if (!s->active) {
        stick_was = stick_pending = b_was = false;
        pointer = (VrMenuPointer){.hand = 1};
        refocus = wait_stick = true;
        pulse_until = 0;
        atomic_store(&g_pointer_held, false);
    }

    // Left stick click: hold toggles the settings menu, a tap goes to the game on release.
    if (s->active && !(s->buttons & SKY_JC_LSTICK)) wait_stick = false;
    const bool stick = !wait_stick && (s->buttons & SKY_JC_LSTICK) != 0;
    if (stick && !stick_was) stick_pending = true, stick_down_at = now;
#if defined(__ANDROID__)
    static VrShortcut shortcut;
    const bool available = s->active && !refocus && !was_captured && !menu_input_captured();
    extern bool player_eye(float eye[3]), vr_game_paused(void);
    const bool allow_view = available && stick && stick_pending && g_vr_config.view_mode == 1 &&
                            player_eye(NULL) && !vr_game_paused();
    const int key = vr_shortcut_step(&shortcut, available, stick, stick_pending,
                                     (s->buttons & SKY_JC_X) != 0, s->stick[1][0], s->stick[1][1], allow_view);
    if (shortcut.consumed) {
        stick_pending = false;
        pulse_until = 0;
        s->buttons &= ~(uint32_t)SKY_JC_X;
        if (key == 3) {
            bool held = vr_rig_toggle_theatre();
            haptic(0, held ? .55f : .25f, held ? 55 : 25);
        } else if (key) s->buttons |= key == 2 ? SKY_JC_Y : key < 0 ? SKY_JC_LEFT : SKY_JC_RIGHT;
        s->stick[1][0] = s->stick[1][1] = 0;
    } else if (shortcut.ready && stick_pending && stick && fabsf(s->stick[1][0]) > fabsf(s->stick[1][1])) {
        s->stick[1][0] = 0;  // don't smooth-turn on the way to the D-pad threshold
    }
#endif
    if (stick_pending && stick && now - stick_down_at >= 0.6) {
        stick_pending = false;
        menu_vr_toggle();
        haptic(0, 0.4f, 30);
    } else if (stick_pending && !stick) {
        stick_pending = false;
        if (menu_is_open()) menu_vr_close();
        else pulse_until = now + 0.12;  // (over a few game frames: it can't be missed)
    }
    stick_was = stick;
    s->buttons &= ~SKY_JC_LSTICK;
    if (now < pulse_until) s->buttons |= SKY_JC_LSTICK;

    const bool b = (s->buttons & SKY_JC_B) != 0;  // (OpenXR bypasses SDL, where the menu gets its Back)
    if (b && !refocus && !b_was && menu_is_open()) menu_vr_close();
    b_was = b;

    const bool captured = menu_input_captured();
    const float pulls[2] = {s->zl, s->zr};
    const bool tracked[2] = {s->hand[0].tracked, s->hand[1].tracked};
    const bool press = captured && s->active && vr_menu_press(&pointer, pulls, tracked);
    if (!captured) {
        pointer = (VrMenuPointer){.hand = 1};  // the game's panel uses the right hand
        if (was_captured || refocus) {  // held through menu closing or headset resume
            latch_buttons = s->buttons;
            latch_trigger[0] = s->zl > 0.2f, latch_trigger[1] = s->zr > 0.2f;
            latch_grip[0] = s->l > 0.2f, latch_grip[1] = s->r > 0.2f;
            for (int h = 0; h < 2; h++) latch_stick[h] = fabsf(s->stick[h][0]) > 0.25f || fabsf(s->stick[h][1]) > 0.25f;
        }
        latch_buttons &= s->buttons;
        s->buttons &= ~latch_buttons;
        float *trig[2] = {&s->zl, &s->zr}, *grip[2] = {&s->l, &s->r};
        for (int h = 0; h < 2; h++) {
            if (latch_trigger[h]) latch_trigger[h] = *trig[h] > 0.2f, *trig[h] = 0;
            if (latch_grip[h]) latch_grip[h] = *grip[h] > 0.2f, *grip[h] = 0;
            if (latch_stick[h]) {
                latch_stick[h] = fabsf(s->stick[h][0]) > 0.25f || fabsf(s->stick[h][1]) > 0.25f;
                s->stick[h][0] = s->stick[h][1] = 0;
            }
        }
    }
    if (s->active) refocus = false;
    was_captured = captured;
    const int hand = pointer.hand;
    // The pointer is held still while the trigger is being pulled (pulling it tilts the controller: the press would
    // land beside where it aimed), and its small tremor is smoothed: tiny turns are followed gradually, quick ones
    // at once.
    static float aim_q[4];
    static int aim_hand = -1;
    static double last_aim, steady_until;
    const SkyVrHand *ah = &s->hand[hand];
    if (!s->active || !ah->tracked) {
        aim_hand = -1;
        pointer.down = false;
        atomic_store(&g_vr_right_trigger, false);
        atomic_store(&g_vr_right_stick_y, 0.0f);
        atomic_store(&g_pointer_held, false);
        atomic_store(&g_pointer_hand, -1);
        vr_pointer_set_aim(false, ah->orientation, ah->position);
        return captured;
    }
    // Keep the last hover point through the press edge. A held press may
    // drag from the following sample. A hand switch must publish its own ray.
    // A light pull can steer indefinitely. Briefly steady the pointer
    // near the click threshold and allow dragging after the click edge.
    if (!captured || aim_hand != hand || pulls[hand] < 0.35f) steady_until = 0;
    else if (!steady_until) steady_until = now + 0.075;
    const bool held = captured && !pointer.down && (press || now < steady_until) && aim_hand == hand;
    atomic_store(&g_pointer_held, held);
    atomic_store(&g_pointer_hand, hand);
    if (!held) {
        const float *q = ah->orientation;
        if (aim_hand != hand || now - last_aim > 0.15) memcpy(aim_q, q, sizeof aim_q);
        aim_hand = hand;
        float dot = aim_q[0] * q[0] + aim_q[1] * q[1] + aim_q[2] * q[2] + aim_q[3] * q[3];
        const float sign = dot < 0 ? -1.0f : 1.0f;
        dot = fminf(1.0f, fabsf(dot));
        const float angle = 2 * acosf(dot);  // (radians turned since the smoothed aim)
        const float a = vr_pointer_blend(angle, (float)(now - last_aim));
        last_aim = now;
        float l = 0;
        for (int i = 0; i < 4; i++) aim_q[i] += (q[i] * sign - aim_q[i]) * a, l += aim_q[i] * aim_q[i];
        l = sqrtf(l);
        for (int i = 0; i < 4; i++) aim_q[i] /= l;
        vr_pointer_set_aim(true, aim_q, ah->position);
    }
    if (press) {
        float u, v;
        pointer.down = vr_menu_ray(&u, &v, NULL);
        if (pointer.down) haptic(hand, 0.25f, 15);
    }
    atomic_store(&g_vr_right_trigger, captured && pointer.down);
    atomic_store(&g_vr_right_stick_y, captured ? s->stick[hand][1] : 0.0f);
    return captured;
}

// (vr_controls.c, game thread) The pointing hand where it will be at `time` (this session's last space): the menu
// pointer is placed per game frame, not from whichever render-thread sample happens to be latest.
bool vr_input_pointer_at(int64_t time, float q[4], float p[3]) {
    const int hand = atomic_load(&g_pointer_hand);
    const XrSpace space = (XrSpace)(uintptr_t)atomic_load(&g_last_space);
    if (!session || !space || hand < 0 || hand > 1 || time <= 0 || atomic_load(&g_pointer_held)) return false;
    SkyVrHand h;
    locate_hand(aim_space[hand], space, (XrTime)time, &h);
    if (!h.tracked) return false;
    memcpy(q, h.orientation, 4 * sizeof(float));
    memcpy(p, h.position, 3 * sizeof(float));
    return true;
}

static bool get_bool(int a) {
    XrActionStateGetInfo gi = {.type = XR_TYPE_ACTION_STATE_GET_INFO, .action = actions[a]};
    XrActionStateBoolean st = {.type = XR_TYPE_ACTION_STATE_BOOLEAN};
    return XR_SUCCEEDED(p_xrGetActionStateBoolean(session, &gi, &st)) && st.isActive && st.currentState;
}

static float get_float(int a) {
    XrActionStateGetInfo gi = {.type = XR_TYPE_ACTION_STATE_GET_INFO, .action = actions[a]};
    XrActionStateFloat st = {.type = XR_TYPE_ACTION_STATE_FLOAT};
    return XR_SUCCEEDED(p_xrGetActionStateFloat(session, &gi, &st)) && st.isActive ? st.currentState : 0.0f;
}

static XrVector2f get_vec2(int a) {
    XrActionStateGetInfo gi = {.type = XR_TYPE_ACTION_STATE_GET_INFO, .action = actions[a]};
    XrActionStateVector2f st = {.type = XR_TYPE_ACTION_STATE_VECTOR2F};
    if (XR_SUCCEEDED(p_xrGetActionStateVector2f(session, &gi, &st)) && st.isActive) return st.currentState;
    return (XrVector2f){0, 0};
}

static bool locate_hand(XrSpace hand, XrSpace space, XrTime time, SkyVrHand *out) {
    XrSpaceVelocity vel = {.type = XR_TYPE_SPACE_VELOCITY};
    XrSpaceLocation loc = {.type = XR_TYPE_SPACE_LOCATION, .next = &vel};
    memset(out, 0, sizeof *out);
    if (!hand || XR_FAILED(p_xrLocateSpace(hand, space, time, &loc))) return false;
    const XrSpaceLocationFlags valid = XR_SPACE_LOCATION_ORIENTATION_VALID_BIT | XR_SPACE_LOCATION_POSITION_VALID_BIT;
    if ((loc.locationFlags & valid) != valid) return false;
    const XrSpaceLocationFlags live = XR_SPACE_LOCATION_ORIENTATION_TRACKED_BIT | XR_SPACE_LOCATION_POSITION_TRACKED_BIT;
    const bool measured = (loc.locationFlags & live) == live;
    const XrQuaternionf q = loc.pose.orientation;
    const XrVector3f p = loc.pose.position;
    if (!(fabsf(q.x*q.x + q.y*q.y + q.z*q.z + q.w*q.w - 1) < .02f) ||
        !isfinite(p.x) || !isfinite(p.y) || !isfinite(p.z)) return false;
    out->tracked = true;
    out->orientation[0] = loc.pose.orientation.x; out->orientation[1] = loc.pose.orientation.y;
    out->orientation[2] = loc.pose.orientation.z; out->orientation[3] = loc.pose.orientation.w;
    out->position[0] = loc.pose.position.x; out->position[1] = loc.pose.position.y; out->position[2] = loc.pose.position.z;
    const XrSpaceVelocityFlags both = XR_SPACE_VELOCITY_LINEAR_VALID_BIT | XR_SPACE_VELOCITY_ANGULAR_VALID_BIT;
    out->velocity_valid = measured && (vel.velocityFlags & both) == both;
    out->linear_velocity[0] = vel.linearVelocity.x; out->linear_velocity[1] = vel.linearVelocity.y;
    out->linear_velocity[2] = vel.linearVelocity.z;
    out->angular_velocity[0] = vel.angularVelocity.x; out->angular_velocity[1] = vel.angularVelocity.y;
    out->angular_velocity[2] = vel.angularVelocity.z;
    return measured;
}

void vr_input_sync(XrSpace space, XrTime time, const float reference[7]) {
    SkyVrControllers s = {.reference = {0, 0, 0, 1}};
    if (session && space && time > 0) {
        XrActiveActionSet active = {.actionSet = action_set};
        XrActionsSyncInfo sync = {.type = XR_TYPE_ACTIONS_SYNC_INFO, .countActiveActionSets = 1, .activeActionSets = &active};
        // XR_SESSION_NOT_FOCUSED is a positive status with inactive actions.
        s.active = p_xrSyncActions(session, &sync) == XR_SUCCESS;
    }
    atomic_store(&g_last_space, s.active ? (uint64_t)(uintptr_t)space : 0);
    extern bool vr_game_paused(void);
    const bool paused = s.active && vr_game_paused();
    bool aim_live[2] = {false, false}, occupied[2] = {false, false};
    if (s.active) {
        s.time_ns = time;
        if (reference) memcpy(s.reference, reference, sizeof s.reference);
        // (+ / − open the Gear menu and the map: not while a menu already pauses the game - pressed there, they
        // invoked the menu again; B closes it)
        for (int a = ACT_A; a <= ACT_RSTICK; a++)
            if (get_bool(a) && !(paused && (a == ACT_PLUS || a == ACT_MINUS))) s.buttons |= action_defs[a].button;
        if (get_bool(ACT_DPAD_PRESS)) {  // the pressed trackpad's direction as one d-pad button
            const XrVector2f d = get_vec2(ACT_DPAD);
            if (d.x * d.x + d.y * d.y > 0.09f)
                s.buttons |= fabsf(d.x) > fabsf(d.y) ? (d.x > 0 ? SKY_JC_RIGHT : SKY_JC_LEFT)
                                                     : (d.y > 0 ? SKY_JC_UP : SKY_JC_DOWN);
        }
        s.zl = get_float(ACT_ZL);
        s.zr = get_float(ACT_ZR);
        s.l = get_float(ACT_L);
        s.r = get_float(ACT_R);
        const XrVector2f ls = get_vec2(ACT_LEFT_STICK), rs = get_vec2(ACT_RIGHT_STICK);
        s.stick[0][0] = ls.x; s.stick[0][1] = ls.y;
        { extern float g_door_stick; g_door_stick = sqrtf(ls.x * ls.x + ls.y * ls.y); }  // (hle/door.c trace)
        s.stick[1][0] = rs.x; s.stick[1][1] = rs.y;
        for (int h = 0; h < 2; h++) aim_live[h] = locate_hand(aim_space[h], space, time, &s.hand[h]);
    }
    const bool captured = menu_input(&s);
    {   // The item ray belongs to active play. The menu has its own pointer.
        const SkyVrHand *r = &s.hand[1];
        const float pose[7] = {r->orientation[0], r->orientation[1], r->orientation[2], r->orientation[3],
                               r->position[0], r->position[1], r->position[2]};
        vr_rig_set_aim(aim_live[1] && !captured && !paused, pose);
    }
    if (captured) {
        // The overlay has already sampled its pointer and scroll input.
        // Stop local gestures too, before the game-thread input filter.
        s.buttons = 0;
        s.zl = s.zr = s.l = s.r = 0;
        memset(s.stick, 0, sizeof s.stick);
    }
    extern bool player_eye(float eye[3]);
    const bool in_world = s.active && !captured && !paused && player_eye(NULL);
    const bool first = g_vr_config.view_mode == 1;
    VrRigAnchor follow;
    const bool theatre = in_world && first && (vr_rig_settling() || vr_rig_follow_anchor(&follow));
    VrStickRoute route = vr_stick_route(in_world, first, theatre, g_vr_config.turn_mode);
    static VrWalkHandoff walk;
    if (vr_walk_held(&walk, in_world && first, theatre, s.stick[0][0], s.stick[0][1]))
        s.stick[0][0] = s.stick[0][1] = 0;
    static VrRightStick right;
    const bool right_used = fabsf(s.stick[1][0]) > 0.25f || fabsf(s.stick[1][1]) > 0.25f;
    VrStickOutput intent = vr_stick_step(&right, s.stick[1][0], s.stick[1][1], time,
        route.mode, g_vr_config.snap_turn_angle,
        g_vr_config.smooth_turn_speed, !s.active || captured);
    if (intent.dpad) s.buttons |= intent.dpad > 0 ? SKY_JC_UP : SKY_JC_DOWN;
    s.stick[1][0] = intent.camera;
    s.stick[1][1] = 0;
    if (intent.degrees != 0) {
        extern void vr_turn(float radians);
        vr_turn(intent.degrees * (float)(M_PI / 180.0));
    }
    {   // The game walks Link relative to its own camera; in the headset the player looks around with the head.
        // During gameplay the left stick is turned by how far the eyes look from the game camera: forward walks
        // (and turns Link) where the player looks. Not in menus or cutscenes (the stick picks there).
        // SKYRECOMP_VR_STICK_FOLLOWS=camera: the game's own (as before).
        static int mode = -1;
        if (mode < 0) { const char *e = getenv("SKYRECOMP_VR_STICK_FOLLOWS"); mode = e && !strcmp(e, "camera") ? 0 : 1; }
        extern float vr_rig_view_yaw(void);
        if (mode && route.rotate_walk) {
            // VR Options > Movement Direction: the head, or where the left / right controller points (the head
            // while that controller points too steeply up or down, or isn't tracked)
            extern bool vr_rig_pointing_yaw(const float reference[4], const float q[4], float *yaw);
            float yaw = vr_rig_view_yaw();
            const int h = g_vr_config.move_direction - 1;
            if (h >= 0 && h <= 1 && s.hand[h].tracked) vr_rig_pointing_yaw(s.reference, s.hand[h].orientation, &yaw);
            const float phi = -yaw;  // (toward the right: positive)
            const float c = cosf(phi), sn = sinf(phi), x = s.stick[0][0], y = s.stick[0][1];
            s.stick[0][0] = x * c + y * sn;
            s.stick[0][1] = -x * sn + y * c;
        }
        // (a menu over the live world - Gear, map: the left stick walked Link behind it; menus pick with the pointer)
        extern bool vr_world_menu_active(void);
        if (paused && vr_world_menu_active()) s.stick[0][0] = s.stick[0][1] = 0;
        // A door grab starts on a fresh squeeze near a handle. Twist to
        // unlatch, then swing about the hinge. Ownership ends on release.
        {
            extern int player_action(void);
            static int hand = -1;
            static bool opening, turned, rattled, a0_set;
            static float q0[4], p0[3], best_turn, best_pull;
            static int64_t loose_since;
            static bool squeezed[2], consumed[2];
            extern bool door_at(void);
            const bool interactive = s.active && !captured && !paused;
            const bool at_door = interactive && door_at();
            const bool gesture = interactive && g_vr_config.door_mode != 2;
            const float threshold = g_vr_config.door_turn_degrees * (float)(M_PI / 180.0);
            {   // (diagnostics) Link's action as it changes, and each grip squeeze
                static int last_action = -2;
                static bool last_grip[2];
                const int action = player_action();
                if (action != last_action) LOG("[door] action %#x\n", action), last_action = action;
                const float g[2] = {s.l, s.r};
                for (int h = 0; h < 2; h++)
                    if ((g[h] > 0.6f) != last_grip[h]) {
                        last_grip[h] = g[h] > 0.6f;
                        LOG("[door] %s grip %s (%.2f) at door %d, tracked %d\n", h ? "right" : "left",
                            last_grip[h] ? "squeezed" : "released", g[h], at_door, s.hand[h].tracked);
                    }
            }
            if ((!at_door && !opening) || !gesture) hand = -1;
            if (hand < 0) opening = false;
            const float grip[2] = {s.l, s.r};
            // the handle (hle/door.c): a hand within reach of it hovers (a light tick), and only such a hand grabs
            extern bool door_handle(float w[3]);
            extern bool vr_rig_controller_world(int side, float w[3]);
            extern float vr_rig_units_per_metre(void);
            float handle[3] = {0}, cw[3] = {0};
            const bool have_handle = (at_door || opening) && gesture && door_handle(handle);
            if (!have_handle) hand = -1, opening = false;
            const float units = vr_rig_units_per_metre();
            const float reach = g_vr_config.door_reach_cm * 0.01f * units;
            bool near[2] = {false, false}, fresh[2];
            float distance2[2] = {INFINITY, INFINITY};
            static bool hovering[2];
            float near_face[2] = {0, 0};  // (which of the door's two handles each hand is nearer - either can be held)
            extern bool door_handle_on(float face, float w[3]);
            for (int h = 0; h < 2; h++) {
                const bool tracked = interactive && aim_live[h] && isfinite(grip[h]);
                fresh[h] = tracked && !squeezed[h] && grip[h] >= 0.55f;
                if (!tracked || fresh[h]) squeezed[h] = true;
                else if (grip[h] < 0.20f) squeezed[h] = false;
                if (have_handle && tracked && vr_rig_controller_world(h, cw)) {
                    float best = 1e30f;
                    for (int f = 0; f < 2; f++) {
                        float hw[3];
                        const float face = f ? 1.0f : -1.0f;
                        if (!door_handle_on(face, hw)) continue;
                        const float dx = cw[0] - hw[0], dy = cw[1] - hw[1], dz = cw[2] - hw[2], d2 = dx * dx + dy * dy + dz * dz;
                        if (d2 < best) best = d2, near_face[h] = face;
                    }
                    distance2[h] = best;
                    // A small exit margin avoids buzzing at the boundary.
                    const float radius = reach + (hovering[h] ? 0.04f * units : 0.0f);
                    near[h] = best < radius * radius;
                }
                {   // (diagnostics) every half second at a door: the handle, each controller and its distance
                    static uint64_t next[2];
                    const uint64_t t = SDL_GetTicksNS();
                    if (at_door && t >= next[h]) {
                        next[h] = t + 500000000ull;
                        const bool cok = vr_rig_controller_world(h, cw);
                        LOG("[door] %s: handle %d (%.0f %.0f %.0f) controller %d (%.0f %.0f %.0f) reach %.0f\n",
                            h ? "right" : "left", have_handle, handle[0], handle[1], handle[2], cok, cw[0], cw[1], cw[2], reach);
                    }
                }
                if (near[h] && have_handle && !hovering[h] && hand < 0) haptic(h, 0.15f, 10);
                hovering[h] = near[h] && have_handle;
                {   // (vr_rig.c) hovering: the hand shown on the handle in the holding pose - it can be taken
                    extern void vr_rig_door_hover(int side, float face);
                    vr_rig_door_hover(h, hovering[h] && hand < 0 ? near_face[h] : 0.0f);
                }
            }
            if (at_door && gesture && hand < 0) {
                const int h = vr_handle_pick(near, distance2, fresh);
                if (h >= 0) {
                    extern float door_open(void);
                    extern void door_set_handle_face(float face);
                    door_set_handle_face(near_face[h]);
                    hand = h;
                    turned = fabsf(door_open()) > 0.01f;
                    rattled = a0_set = false;
                    loose_since = 0;
                    best_turn = best_pull = 0;
                    memcpy(q0, s.hand[h].orientation, sizeof q0);
                    memcpy(p0, s.hand[h].position, sizeof p0);
                    haptic(h, 0.3f, 20);
                }
            } else if (hand >= 0 && vr_handle_release(&loose_since, (int64_t)SDL_GetTicksNS(),
                                                       grip[hand], aim_live[hand])) {
                LOG("[door] let go: turned %.0f deg, pulled %.0f cm\n", best_turn * 57.2958f, best_pull * 100);
                hand = -1;
                opening = false;
            } else if (hand >= 0 && !loose_since) {
                const float turn = vr_handle_twist(q0, s.hand[hand].orientation);
                // a locked door: the handle turns, the door does not - the game's locked rattle, once per turn (turned back
                // near the start, it can rattle again)
                extern bool door_locked(void);
                const bool locked = door_locked();
                if (locked && !rattled && turn >= threshold) {
                    extern void door_sound_locked(void);
                    LOG("[door] locked: the handle turns, the door stays shut\n");
                    door_sound_locked(), haptic(hand, 0.9f, 60), rattled = true;
                } else if (rattled && turn < threshold * 0.4f) rattled = false;
                if (!locked && !turned && turn >= threshold) turned = true, haptic(hand, 0.5f, 30);
                // turned: the door follows the hand about its origin (hle/door.c) - the angle that keeps the
                // handle under it, measured as atan2(-z, x) in the door's closed frame; open wide enough, the game's
                // own sequence takes over (the next room loads)
                extern bool door_local(const float p[3], float l[3]);
                extern void door_set_open(float radians);
                float hl[3];
                // (from where the hand is once the turn is done: grabbed up to 40 cm off the handle, and moved by the
                // turn itself, the hand alone read as the door already well open)
                static float a0, open0;
                extern float door_open(void);
                extern float door_hinge_x(void);
                if (!locked && turned && have_handle && vr_rig_controller_world(hand, cw) && door_local(cw, hl)) {
                    // (about the hinge, not the door's middle; carried on from the angle it already had)
                    const float hx = hl[0] - door_hinge_x();
                    if (!a0_set) a0 = atan2f(-hl[2], hx), open0 = door_open(), a0_set = true;
                    float d = atan2f(-hl[2], hx) - a0;
                    while (d > (float)M_PI) d -= 2 * (float)M_PI;
                    while (d < -(float)M_PI) d += 2 * (float)M_PI;
                    // (gain - ShipWright VR's door used 1.75, raised to 3: a comfortable arm arc swings the full leaf - the hand's own
                    // arc about the hinge is too small to keep up)
                    const float a = open0 + 3.0f * d;
                    const float lim = 90.0f * (float)(M_PI / 180);
                    door_set_open(fmaxf(-lim, fminf(lim, a)));
                    // as it starts to open, the room beyond is activated (hle/door.c - no door event: the door stays in
                    // the hand), so beyond the opening is never void
                    if (!opening && fabsf(a) > 3.0f * (float)(M_PI / 180)) {
                        extern void door_request_room(void);
                        LOG("[door] swung open %.0f deg: activating the room beyond\n", a * 57.2958f);
                        extern void door_sound(bool open);
                        if (fabsf(open0) < 0.01f) door_sound(true);  // (not again for a door grabbed already open)
                        door_request_room();
                        opening = true, haptic(hand, 0.6f, 40);
                    }
                }
                // Diagnostics only. The actual swing uses the angle about the hinge.
                const float *pp = s.hand[hand].position;
                const float pull = sqrtf((pp[0] - p0[0]) * (pp[0] - p0[0]) + (pp[2] - p0[2]) * (pp[2] - p0[2]));
                best_turn = fmaxf(best_turn, turn), best_pull = fmaxf(best_pull, pull);
            }
            {   // (vr_rig.c) the hand holding the handle is drawn on it
                extern void vr_rig_door_grab(int side);
                vr_rig_door_grab(have_handle ? hand : -1);
            }
            if (g_vr_config.door_mode == 1 && have_handle) s.buttons &= ~(uint32_t)SKY_JC_A;  // (gesture only)
            // (open wide, Link walks through the doorway by himself - hle/door.c door_step_tick - and it shuts behind him;
            // otherwise the door stays as it was left until he is far from it)
            vr_handle_consume(consumed, hand, grip, s.active && !captured);
            for (int h = 0; h < 2; h++) occupied[h] = consumed[h];
            if (consumed[0]) s.l = 0;
            if (consumed[1]) s.r = 0;
        }
    }
    // The game's motion sensors follow the aim poses (where each controller points); the grip poses (the controller
    // in the palm) place the wrist HUD.
    SkyVrHand grip[2] = {0};
    bool live[2] = {false, false};
    for (int h = 0; h < 2; h++) {
        if (s.active) live[h] = locate_hand(grip_space[h], space, time, &grip[h]);
        if (captured || paused || occupied[h]) s.hand[h].velocity_valid = false;
    }
    sky_joycon_update(&s);
    // Mark active motion input for Auto mode.
    static bool motion_ready;
    const bool ready = s.active && !captured && s.hand[0].tracked && s.hand[1].tracked;
    float speed = 0.0f;
    for (int h = 0; h < 2; h++)
        if (s.hand[h].velocity_valid)
            for (int i = 0; i < 3; i++) speed += fabsf(s.hand[h].linear_velocity[i]) + .12f * fabsf(s.hand[h].angular_velocity[i]);
    const bool used = right_used || s.buttons || s.zl > .2f || s.zr > .2f || s.l > .2f || s.r > .2f ||
                      fabsf(s.stick[0][0]) > .25f || fabsf(s.stick[0][1]) > .25f ||
                      fabsf(s.stick[1][0]) > .25f || fabsf(s.stick[1][1]) > .25f || speed > .35f;
    if (ready && (!motion_ready || used)) {
        extern void motion_select_input(bool joycon);
        motion_select_input(true);
    }
    motion_ready = ready;
    float pose[2][7];
    for (int h = 0; h < 2; h++) {
        memcpy(pose[h], grip[h].orientation, 4 * sizeof(float));
        memcpy(pose[h] + 4, grip[h].position, 3 * sizeof(float));
    }
    vr_set_grip_poses(s.active && grip[0].tracked, pose[0], s.active && grip[1].tracked, pose[1]);

    // Cosmetic pose retention must never extend a physical swing. Publish
    // the grip and its velocity from the same controller sample.
    extern bool vr_aim_item_active(void);
    const bool blade = in_world && first && !theatre && live[1] && !occupied[1] && !vr_aim_item_active();
    float velocity[3];
    const bool measured = blade && grip[1].velocity_valid &&
        vr_tip_velocity(grip[1].orientation, grip[1].linear_velocity, grip[1].angular_velocity, velocity);
    vr_rig_set_blade(time, SDL_GetTicksNS(), blade, measured ? velocity : NULL);
}

#endif
