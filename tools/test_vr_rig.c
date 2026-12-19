// VR camera rig math (runtime/vr/vr_rig.c): anchors, eye views, level horizon.
// clang -std=c11 -Iruntime -Iruntime/vr tools/test_vr_rig.c runtime/vr/vr_rig.c -o build/test_vr_rig -lm
#include "vr_rig.h"
#include "vr_rig_internal.h"
#include "vr_settings.h"
#include "vr_arms.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

// ---- what vr_rig.c links against in the game
VRConfig g_vr_config = {.world_scale = 100.0f, .level_horizon = true};
static uint64_t frame;
static bool missing, beetle, boss_lock, provisional;
bool player_eye_provisional(void) { return provisional; }
static float feet_gap = NAN;
static float point[3] = {0, 150, 0};
bool player_eye(float eye[3]) {
    if (!missing && eye) memcpy(eye, point, sizeof point);
    return !missing;
}
void player_trace_tick(uint64_t f) { (void)f; }
void dispatch_trace_tick(uint64_t f) { (void)f; }
void door_track(void) {}
bool door_matrix(float m[12]) { (void)m; return false; }
bool door_at(void) { return false; }
bool vr_sword_out(void) { return false; }
bool player_beetle_flying(void) { return beetle; }
bool player_boss_lock(void) { return boss_lock; }
void vr_aim_slingshot_seen(void) {}
float door_open(void) { return 0; }
float door_hinge_x(void) { return 0; }
bool door_handle_hand(float w[3]) { (void)w; return false; }
bool door_handle_pose(float f, float p[3], float *s, float a[9]) {
    (void)f; (void)p; (void)s; (void)a; return false;
}
bool player_yaw(float *y) { (void)y; return false; }
bool player_feet_y(float *y) {
    if (!isfinite(feet_gap)) return false;
    *y = point[1] - feet_gap;
    return true;
}
bool sky_vr_camera_with_view(const float *m, const float *g, const float *v, const float *f, float n, float *o) {
    (void)m; (void)g; (void)v; (void)f; (void)n; (void)o; return false;
}
bool sky_vr_camera_direct(const float *m, const float *v, const float *f, float n, float *o) {
    (void)m; (void)v; (void)f; (void)n; (void)o; return false;
}
bool sky_vr_is_scene_camera(const float *u, uint64_t b) { (void)u; (void)b; return false; }
bool sky_vr_is_scene_projection(const float *u, uint64_t b) { return u && b >= 28 * sizeof(float); }
bool game_camera_view(float v[12]) {
    if (g_rig.have_game_view && v) memcpy(v, g_rig.game_view, sizeof g_rig.game_view);
    return g_rig.have_game_view;
}
uint64_t renderer_present_count(void) { return frame; }

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)
static bool near(float a, float b, float e) { return fabsf(a - b) < e; }
static const float DEG = 3.14159265f / 180.0f;

// world point through a view (row-major 3x4)
static void apply(const float v[12], const float p[3], float out[3]) {
    for (int r = 0; r < 3; r++) out[r] = v[r * 4] * p[0] + v[r * 4 + 1] * p[1] + v[r * 4 + 2] * p[2] + v[r * 4 + 3];
}
// OpenXR orientation: rotation about an axis
static void axis_angle(float q[4], float x, float y, float z, float degrees) {
    const float h = degrees * DEG * 0.5f;
    q[0] = x * sinf(h); q[1] = y * sinf(h); q[2] = z * sinf(h); q[3] = cosf(h);
}

// Orbit the game camera around the actor. Supply the same view to the previous draw and snapshot.
static VrRigAnchor step(float yaw, float pitch, float distance) {
    float c = cosf(yaw * DEG), s = sinf(yaw * DEG), u = cosf(pitch * DEG), v = sinf(pitch * DEG);
    float m[12] = {c, 0, s, 0, -v * s, u, v * c, 0, -u * s, -v, u * c, -distance};
    for (int r = 0; r < 3; r++)
        for (int k = 0; k < 3; k++) m[4 * r + 3] -= m[4 * r + k] * point[k];
    memcpy(g_rig.game_view, m, sizeof m);
    g_rig.have_game_view = true;
    frame++;
    vr_rig_begin_frame();
    VrRigAnchor a;
    vr_rig_current_anchor(&a, m);
    return a;
}

static void test_head_tracking(const float ref[7]) {
    float block[28] = {0}, bones[110 * 12] = {0};
    unsigned char mesh[96] = {4};
    g_vr_config.view_mode = 1;
    for (int i = 0; i < 5; i++) {
        step(0, 0, 0);
        CHECK(vr_rig_settling());
        CHECK(vr_rig_is_link_draw(block, sizeof block, bones, sizeof bones, 1200, (uintptr_t)mesh, sizeof mesh));
    }
    step(0, 0, 0);
    CHECK(!vr_rig_settling());
    step(0, 0, 0);  // Body no longer drawn. Spawn fade must not restart.
    CHECK(!vr_rig_settling());

    // A full forward roll plus a game turn. Only real headset tilt reaches either eye.
    VrRigAnchor a;
    for (int i = 0; i <= 24; i++) {
        point[0] += 2;
        a = step(i * 5, i * 15, 400);
        CHECK(g_rig.mode == 1);
        for (int k = 0; k < 3; k++) CHECK(near(a.origin[k], point[k], .001f));
        // The animated face moves around the body while the actor advances.
        float t = 15 * i * DEG, face[3] = {point[0], point[1] + 65 * (cosf(t) - 1), 65 * sinf(t)}, pos[3];
        cam_point(g_rig.game_view, face, pos);
        for (int j = 0; j < 44; j++)
            for (int k = 0; k < 3; k++) bones[12 * j + 4 * k + 3] = pos[k];
        CHECK(vr_rig_is_link_draw(block, sizeof block, bones, 44 * 48, 500, (uintptr_t)mesh, sizeof mesh));
        for (int side = -1; side <= 1; side += 2) {
            float eye[7] = {0, 0, 0, 1, side * .032f, 1.6f, 0}, view[12];
            for (int tilt = 0; tilt <= 30; tilt += 30) {
                axis_angle(eye, 0, 0, 1, tilt);
                CHECK(vr_rig_view(&a, ref, eye, 100, view));
                CHECK(near(view[0], cosf(tilt * DEG), 1e-5f) && near(view[1], sinf(tilt * DEG), 1e-5f));
                CHECK(near(view[8], 0, 1e-5f) && near(view[9], 0, 1e-5f) && near(view[10], 1, 1e-5f));
            }
        }
    }
    a = step(120, 0, 400);
    CHECK(near(a.origin[0], point[0], .001f));
    missing = true;
    point[0] += 10;
    for (int i = 0; i < 3; i++) {
        VrRigAnchor held = step(90, 0, 400);
        CHECK(g_rig.mode == 1 && near(held.origin[0], a.origin[0], .001f));
        CHECK(near(held.rotation[0], 1, 1e-5f));
        float eye[7] = {0}, v[12];
        axis_angle(eye, 1, 0, 0, 10 * i);
        eye[5] = ref[5];
        CHECK(vr_rig_view(&held, ref, eye, 100, v) && near(v[9], -sinf(10 * i * DEG), 1e-5f));
    }
    missing = false;
    a = step(90, 0, 400);
    CHECK(g_rig.mode == 1 && near(a.origin[0], point[0], .001f) && near(a.rotation[0], 1, 1e-5f));
    CHECK(!vr_rig_settling());

    for (int i = 0; i < 4; i++) step(90, 0, 1800);
    CHECK(g_rig.mode == 1);
    step(90, 0, 1800);
    CHECK(g_rig.mode == 0);
    for (int i = 0; i < 8; ++i) step(90, 0, 400);
    CHECK(g_rig.mode == 0);
    step(-30, 0, 850);
    for (int i = 0; i < 9; ++i) a = step(90, 0, 400);
    CHECK(g_rig.mode == 1 && near(a.rotation[0], 1, 1e-5f));
    // Load with an actor but no normal eye yet, a wide shot, a cut-in,
    // another pan, then a handoff without adopting the cinematic yaw.
    provisional = true;
    for (int i = 0; i < 45; ++i) step(5, 0, 400);
    CHECK(g_rig.mode == 1);
    for (int i = 0; i < 5; ++i) step(-45, 0, 630);
    CHECK(g_rig.mode == 0 && !vr_rig_settling());
    // A slow close-up lasts longer than the stationary return delay.
    for (int i = 0; i < 90; ++i) {
        step(125 + i * .025f, 0, 296 + i * .05f);
        CHECK(g_rig.mode == 0);
    }
    CHECK(g_rig.mode == 0);
    step(55, 0, 2300);
    missing = true;
    step(55, 0, 400);
    missing = false;
    for (int i = 0; i < 50; ++i) step(-120, 0, 785);
    CHECK(g_rig.mode == 0);
    for (int i = 0; i < 36; ++i) step(0, 0, 400);
    CHECK(g_rig.mode == 1);  // motionless load without a first step
    for (int i = 0; i < 5; ++i) step(0, 0, 700);
    CHECK(g_rig.mode == 0);
    provisional = false;
    for (int i = 0; i < 9; ++i) a = step(70, 0, 590);
    CHECK(g_rig.mode == 1 && near(a.rotation[0], 1, 1e-5f));
    CHECK(vr_rig_toggle_theatre());
    for (int i = 0; i < 12; ++i) step(-120, 0, 400);
    CHECK(g_rig.mode == 0 && g_vr_config.view_mode == 1);
    CHECK(!vr_rig_toggle_theatre());
    a = step(-120, 0, 400);
    CHECK(g_rig.mode == 1 && near(a.rotation[0], 1, 1e-5f));
    vr_rig_recenter();
    a = step(90, 0, 400);
    CHECK(near(a.rotation[2], -1, 1e-5f));
    vr_rig_toggle_view();
    step(0, 0, 400);
    CHECK(g_rig.mode == 0);
    vr_rig_toggle_view();
    a = step(0, 0, 400);
    CHECK(g_rig.mode == 1 && near(a.rotation[0], 1, 1e-5f));
}

static VrRigAnchor swim_step(float gap, bool draw) {
    feet_gap = gap;
    VrRigAnchor a = step(60, 0, 400);
    if (draw) {
        float camera[28] = {0}, body[110 * 12] = {0};
        unsigned char mesh[96] = {4};
        for (int i = 0; i < 110; i++) body[12 * i + 11] = -400;
        CHECK(vr_rig_is_link_draw(camera, sizeof camera, body, sizeof body, 1200, (uintptr_t)mesh, sizeof mesh));
    }
    return a;
}

static void test_campaign_cameras(void) {
    step(0, 0, 400);  // seed yaw before any automatic camera transitions
    // Scenery far away is not required for the Beetle or a boss lock. Absorb four bad reads.
    for (int i = 0; i < 170 && vr_rig_settling(); ++i) step(0, 0, 400);
    CHECK(!vr_rig_settling());
    for (int i = 0; i < 2; ++i) {
        beetle = i == 0;
        boss_lock = !beetle;
        step(60, 0, 400);
        CHECK(g_rig.mode == 0);
        beetle = boss_lock = false;
        for (int j = 0; j < 4; j++) {
            step(60, 0, 400);
            CHECK(g_rig.mode == 0);
        }
        VrRigAnchor a = step(60, 0, 400);
        CHECK(g_rig.mode == 1 && near(a.rotation[0], 1, 1e-5f));
    }
    beetle = true;
    for (int i = 0; i < 20; i++) step(60, 0, 1800);
    beetle = false;
    for (int i = 0; i < 5; i++) step(60, 0, 1800);
    CHECK(g_rig.mode == 0);  // a far cinematic still owns the camera
    for (int i = 0; i < 9; ++i) step(0, 0, 400);
    CHECK(g_rig.mode == 1);

    // A long drop alone, or even surface-like heights without a player body, cannot initiate a dive.
    for (int i = 0; i < 16; i++) swim_step(290, true);
    swim_step(180, true);  // a single frame at a surface-like height
    for (int i = 0; i < 5; i++) swim_step(290, true);
    swim_step(150, false);
    for (int i = 0; i < 16; i++) swim_step(180, false);
    for (int i = 0; i < 5; i++) swim_step(290, false);
    CHECK(g_rig.mode == 1);
    for (int i = 0; i < 16; i++) swim_step(i & 1 ? 154 : 196, true);
    VrRigAnchor a = swim_step(196, true);
    CHECK(near(a.origin[1], point[1]+12, .001f));
    swim_step(260, false);
    swim_step(270, false);
    CHECK(g_rig.mode == 1);
    swim_step(215, false);
    for (int i = 0; i < 3; i++) swim_step(260, false);
    VrRigAnchor follow;
    CHECK(g_rig.mode == 0 && vr_rig_follow_anchor(&follow));
    missing = true;
    swim_step(190, false);
    missing = false;
    swim_step(NAN, false);
    swim_step(320, false);
    CHECK(g_rig.mode == 0 && !vr_rig_settling());
    for (int i = 0; i < 3; i++) swim_step(195, false);
    CHECK(g_rig.mode == 0);
    swim_step(215, false);
    for (int i = 0; i < 4; i++) a = swim_step(195, false);
    CHECK(g_rig.mode == 1 && near(a.origin[1], point[1]+12, .001f));
    CHECK(near(a.rotation[0], 1, 1e-5f));  // no inherited camera yaw
    swim_step(150, false);
    for (int i = 0; i < 5; i++) swim_step(290, false);
    CHECK(g_rig.mode == 1);
    for (int i = 0; i < 10; i++) swim_step(180, true);
    swim_step(280, false);
    swim_step(280, false);
    missing = true;
    swim_step(280, false);  // the cached eye must never start a dive
    missing = false;
    for (int i = 0; i < 5; i++) swim_step(280, false);
    CHECK(g_rig.mode == 1);
    for (int i = 0; i < 18; i++) swim_step(180, true);
    point[1] += 100;  // a different level
    for (int i = 0; i < 16; i++) swim_step(290, false);
    CHECK(g_rig.mode == 1);
    feet_gap = NAN;
}

static void test_tracked_arms(const float ref[7]) {
    static VrArmVertex mesh[3162];
    static float bones[359*12];
    const VrArmVertex *v;
    VrArmPalette p;
    float l[7] = {0,0,0,1,-.032f,1.6f,0}, r[7] = {0,0,0,1,.032f,1.6f,0};
    float grip[7] = {0,0,0,1,.23f,1.28f,-.5f}, fov[4] = {-.8f,.8f,.8f,-.8f};
    for (int i = 0; i < 6; ++i) {
        mesh[i].slot = i < 3 ? 3 : 5;
        mesh[i].p[0] = 14+i;
    }
    step(0,0,400);
    for (int i = 0; i < 300 && vr_rig_settling(); ++i) step(0,0,400);
    CHECK(!vr_rig_settling());
    vr_rig_set_grips(false, NULL, true, grip);
    vr_rig_update_cull(ref, l, fov, r, fov);
    // The stub ignores final projection but still runs the eye-camera
    // path that makes physical controller poses available to the game.
    float mono[28] = {0}, out[28], o[3], d[3], tip[3] = {4,0,0};
    memcpy(mono+16, g_rig.game_view, 12*sizeof(float));
    VrBladeSample blade = {0};
    uint64_t ns = 1000000000;
    vr_rig_set_aim(true, grip);
    vr_rig_set_blade(100, ns, true, tip);
    vr_rig_eye_camera(mono, ref, l, fov, out);
    CHECK(vr_rig_controller_aim(o, d));
    CHECK(vr_rig_blade_sample(ns, &blade) && blade.measured && near(blade.velocity[0], 4, .001f));
    // A fresh pose in the same present must move the aim ray even
    // when the camera and frame number are identical.
    const float ox = o[0];
    grip[4] += .1f;
    vr_rig_set_aim(true, grip);
    vr_rig_eye_camera(mono, ref, l, fov, out);
    CHECK(vr_rig_controller_aim(o, d) && near(o[0]-ox, 10, .001f));
    grip[4] -= .1f;
    unsigned epoch = blade.epoch;
    vr_rig_set_aim(false, NULL);
    CHECK(!vr_rig_controller_aim(o, d));
    vr_rig_set_blade(100, ns+90000000, true, tip);
    vr_rig_eye_camera(mono, ref, l, fov, out);
    CHECK(!vr_rig_blade_sample(ns+110000000, &blade)); // duplicate time cannot renew a strike
    vr_rig_set_blade(101, ++ns, false, NULL);
    vr_rig_set_grips(false, NULL, false, NULL);
    vr_rig_eye_camera(mono, ref, l, fov, out);
    CHECK(!vr_rig_blade_sample(ns, &blade));
    CHECK(vr_rig_controller_pose(1, out));  // cosmetic hand still present
    vr_rig_set_grips(false, NULL, true, grip);
    vr_rig_set_blade(102, ++ns, true, NULL);
    vr_rig_eye_camera(mono, ref, l, fov, out);
    CHECK(vr_rig_blade_sample(ns, &blade) && blade.epoch != epoch && !blade.measured);
    float head[7] = {0};
    axis_angle(head, 0,1,0,90);
    vr_rig_set_blade(103, ++ns, true, tip);
    vr_rig_eye_camera(mono, ref, head, fov, out);
    CHECK(vr_rig_blade_sample(ns, &blade) && near(blade.velocity[2], 4, .001f));
    vr_rig_recenter();
    CHECK(!vr_rig_blade_sample(ns, &blade));
    bones[3*12+3] = 7;
    CHECK(vr_rig_arm_draw(mesh,3162,bones,sizeof bones,&p,&v) == 6);
    // Untracked left side uses the game joint. The tracked right wrist
    // lands on the grip plus the hand offset, independent of eye separation.
    CHECK(near(p.position[VR_ARM_STEPS][3], 7, .001f));
    float *end = p.position[VR_ARM_SLOTS-1];
    float wrist[3] = {23,-32,-444.5f};
    for (int i = 0; i < 3; ++i)
        CHECK(near(end[4*i+3] + (VR_UPPER+VR_LOWER)*end[4*i], wrist[i], .001f));
    g_rig.mode = 0;
    CHECK(!vr_rig_arm_draw(mesh,3162,bones,sizeof bones,&p,&v));
}

int main(void) {
    const float ref[7] = {0, 0, 0, 1, 0, 1.6f, 0};  // head at 1.6 m, facing -z
    float eye[7] = {0, 0, 0, 1, 0, 1.6f, 0};
    float view[12], p[3];
    VrRigAnchor a;

    // ---- 3rd person: the eye at the reference reproduces the game camera; an IPD offset shifts it as before
    const float game[12] = {1, 0, 0, -10, 0, 1, 0, -20, 0, 0, 1, -30};  // camera at (10, 20, 30), facing -z
    vr_rig_anchor_camera(&a, game, false, 0, 0);
    CHECK(vr_rig_view(&a, ref, eye, 100, view));
    for (int i = 0; i < 12; i++) CHECK(near(view[i], game[i], 1e-4f));
    eye[4] = 0.032f;  // right eye: 32 mm right
    CHECK(vr_rig_view(&a, ref, eye, 100, view));
    CHECK(near(view[3], game[3] - 3.2f, 1e-3f) && near(view[7], game[7], 1e-3f) && near(view[11], game[11], 1e-3f));
    eye[4] = 0;

    // ---- the reference keeps only its yaw: a head tilted down at the start does not tilt the world
    float tilted[7] = {0, 0, 0, 1, 0, 1.6f, 0};
    axis_angle(tilted, 1, 0, 0, -20);
    CHECK(vr_rig_view(&a, tilted, eye, 100, view));
    for (int i = 0; i < 12; i++) CHECK(near(view[i], game[i], 1e-4f));

    // ---- level horizon: a camera pitched 30 degrees down keeps its yaw and position, loses the pitch
    float pitched[12];
    {
        const float c = cosf(-30 * DEG), s = sinf(-30 * DEG);  // camera rotation about x (camera -> world)
        const float rc[9] = {1, 0, 0, 0, c, -s, 0, s, c};
        const float pos[3] = {10, 20, 30};
        for (int r = 0; r < 3; r++) {  // view = [Rc^T | -Rc^T pos]
            for (int k = 0; k < 3; k++) pitched[r * 4 + k] = rc[k * 3 + r];
            pitched[r * 4 + 3] = -(rc[0 * 3 + r] * pos[0] + rc[1 * 3 + r] * pos[1] + rc[2 * 3 + r] * pos[2]);
        }
    }
    vr_rig_anchor_camera(&a, pitched, true, 0, 0);
    CHECK(vr_rig_view(&a, ref, eye, 100, view));
    for (int i = 0; i < 12; i++) CHECK(near(view[i], game[i], 1e-4f));  // (level = the unpitched camera)
    // offsets: 10 up, 50 back
    vr_rig_anchor_camera(&a, game, true, 10, 50);
    CHECK(near(a.origin[0], 10, 1e-4f) && near(a.origin[1], 30, 1e-4f) && near(a.origin[2], 80, 1e-4f));

    // ---- 1st person: anchored at a point facing +x (yaw 90): a point 50 ahead is straight in front of the eye
    const float anchor_pos[3] = {100, 150, 200};
    vr_rig_anchor_point(&a, anchor_pos, 90 * DEG);
    CHECK(vr_rig_view(&a, ref, eye, 100, view));
    apply(view, (const float[3]){150, 150, 200}, p);
    CHECK(near(p[0], 0, 1e-3f) && near(p[1], 0, 1e-3f) && near(p[2], -50, 1e-3f));
    // +z is then on the right (facing +x, y up: right = facing - 90 degrees)
    apply(view, (const float[3]){100, 150, 230}, p);
    CHECK(p[0] > 29 && near(p[2], 0, 1e-3f));
    // stepping 0.5 m forward in the room moves the eye 50 units along +x
    eye[6] = -0.5f;
    CHECK(vr_rig_view(&a, ref, eye, 100, view));
    apply(view, (const float[3]){150, 150, 200}, p);
    CHECK(near(p[2], 0, 1e-3f));
    eye[6] = 0;
    CHECK(near(vr_rig_camera_yaw(view), 90 * DEG, 1e-4f));

    // ---- yaw_only
    float q[4], y[4];
    axis_angle(q, 1, 0, 0, 35);  // pitch only
    vr_rig_yaw_only(y, q);
    CHECK(near(y[0], 0, 1e-5f) && near(y[1], 0, 1e-5f) && near(y[2], 0, 1e-5f) && near(fabsf(y[3]), 1, 1e-5f));

    // ---- Link draw identity: proximity may confirm a large player skeleton, never an item or rigid draw. Once
    // confirmed, the same mesh stays hidden through an animation that moves every bone away from the eye.
    g_rig.mode = 1;
    g_rig.have_game_view = true;
    g_rig.link[0] = g_rig.link[1] = g_rig.link[2] = 0;
    memset(g_rig.game_view, 0, sizeof g_rig.game_view);
    g_rig.game_view[0] = g_rig.game_view[5] = g_rig.game_view[10] = 1;
    float camera[28] = {0}, small[5 * 12] = {0}, body[26 * 12] = {0};
    unsigned char item_mesh[96] = {1}, body_mesh[192] = {2}, other_mesh[192] = {3};
    CHECK(!vr_rig_is_link_draw(camera, sizeof camera, small, sizeof small, 100, (uint64_t)(uintptr_t)item_mesh,
                               sizeof item_mesh));
    CHECK(!vr_rig_is_link_draw(camera, sizeof camera, NULL, 0, 100, (uint64_t)(uintptr_t)item_mesh, sizeof item_mesh));
    CHECK(vr_rig_is_link_draw(camera, sizeof camera, body, sizeof body, 1000, (uint64_t)(uintptr_t)body_mesh,
                              sizeof body_mesh));
    // Outside the recognition radius but still inside the 500-unit
    // rejection distance for unrelated characters using a shared mesh.
    for (int i = 0; i < 26; i++) body[i * 12 + 3] = 200;
    CHECK(vr_rig_is_link_draw(camera, sizeof camera, body, sizeof body, 1000, (uint64_t)(uintptr_t)body_mesh,
                              sizeof body_mesh));
    CHECK(!vr_rig_is_link_draw(camera, sizeof camera, body, sizeof body, 1000, (uint64_t)(uintptr_t)other_mesh,
                               sizeof other_mesh));

    // Once seen far away it must be visible, also on returning to 200.
    for (int i = 0; i < 26; i++) body[i * 12 + 3] = body[i * 12 + 7] = body[i * 12 + 11] = 1000;
    CHECK(!vr_rig_is_link_draw(camera, sizeof camera, body, sizeof body, 1000, (uint64_t)(uintptr_t)body_mesh,
                               sizeof body_mesh));
    for (int i = 0; i < 26; i++) {
        body[i * 12 + 3] = 200;
        body[i * 12 + 7] = body[i * 12 + 11] = 0;
    }
    CHECK(!vr_rig_is_link_draw(camera, sizeof camera, body, sizeof body, 1000, (uint64_t)(uintptr_t)body_mesh,
                               sizeof body_mesh));

    // Use the effective camera mode, including automatic third-person
    // sequences while the user still prefers first person.
    g_vr_config.view_mode = 1;
    VrRigAnchor follow;
    g_rig.mode = 1;
    CHECK(!vr_rig_follow_anchor(&follow));
    g_rig.mode = 0;
    CHECK(vr_rig_follow_anchor(&follow));
    g_rig.have_game_view = false;
    CHECK(!vr_rig_follow_anchor(&follow));

    test_head_tracking(ref);
    test_tracked_arms(ref);
    test_campaign_cameras();
    if (failures) return EXIT_FAILURE;
    printf("vr_rig: 3rd person = game camera, IPD, yaw-only reference, level horizon, offsets, 1st person anchor, "
           "room-scale steps and head tracking through rolls, dives, Beetle and boss locks OK\n");
    return EXIT_SUCCESS;
}
