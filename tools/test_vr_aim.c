// clang -std=gnu11 -O2 -Iruntime tools/test_vr_aim.c runtime/hle/vr_aim.c -lm -o build/test_vr_aim
// Exercise the real motion override with synthetic camera, controller and reticle samples.
#include "vr/vr_hud.h"
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>

VRHUDConfig g_vr_hud_config = {.aim_with_controller = true};
static uint64_t frame;
static bool paused, beetle, lock, tracked = true;
static float dx = .3f;
uint64_t renderer_present_count(void) { return frame; }
bool vr_game_paused(void) { return paused; }
bool player_beetle_flying(void) { return beetle; }
bool player_boss_lock(void) { return lock; }
bool vr_slingshot_on(void) { return tracked; }
int vr_slingshot_path(float (*p)[3], int n, float far) { (void)p; (void)n; (void)far; return 0; }
int nvn_window_origin(void) { return 0; }
bool game_camera_view(float v[12]) {
    for (int i = 0; i < 12; i++) v[i] = i % 5 == 0;
    return true;
}
bool vr_rig_controller_aim(float o[3], float d[3]) {
    o[0] = o[1] = o[2] = d[1] = 0;
    d[0] = dx;
    d[2] = -sqrtf(1 - dx * dx);
    return tracked;
}

void vr_aim_camera(int eye, const float block[28], const float game[28]);
void vr_aim_center(float x, float y);
void vr_aim_slingshot_seen(void);
bool vr_aim_item_active(void);
bool vr_aim_pointer(float *u, float *v, float gyro[3]);
int vr_aim_probe(int slot, float u[], float v[], int max, bool flip, bool minus_one);
void vr_aim_result(int slot, const float scene[], int n);
bool vr_aim_marker(float p[3]);

static void check_input(bool owns_hand, bool pointer, bool hold) {
    float u = -1, v = -1, gyro[3] = {1, 2, 3};
    assert(vr_aim_item_active() == owns_hand);
    assert(vr_aim_pointer(&u, &v, gyro) == pointer);
    for (int i = 0; i < 3; i++) assert(gyro[i] == (hold ? 0 : i + 1));
    if (hold) assert(u == .5f && v == .5f);
    else if (pointer) assert(dx > 0 ? u > .5f : u < .5f);
    else assert(u == -1 && v == -1);
}

int main(void) {
    float block[28] = {0};
    block[0] = block[5] = block[16] = block[21] = block[26] = 1;
    block[14] = -1;
    vr_aim_camera(0, block, block);
    check_input(false, false, false);  // no reticle on boot, even at frame 0
    for (int sling = 0; sling < 2; ++sling) {
        uint64_t start = frame;
        if (sling) vr_aim_slingshot_seen();
        else vr_aim_center(0, 0);
        for (unsigned age = 0; age <= 11; age++) {
            frame = start + age;
            check_input(age <= 2, age <= 2, sling && age <= 2);
        }
    }

    vr_aim_slingshot_seen();
    vr_aim_center(0, 0);
    check_input(true, true, true);
    bool *blocked[] = {&paused, &beetle, &lock};
    for (int i = 0; i < 3; ++i) {
        *blocked[i] = true;
        check_input(true, false, false);
        *blocked[i] = false;
    }
    tracked = false;
    check_input(true, false, false);
    tracked = true;
    g_vr_hud_config.aim_with_controller = false;
    check_input(true, false, false);  // native aiming still excludes independent sword swings
    g_vr_hud_config.aim_with_controller = true;
    frame++;
    vr_aim_center(0, 0);  // a new item within the old slingshot window
    check_input(true, true, false);

    // The next rendering pass cannot replace the projection of the reticle
    // already published to the game thread.
    block[0] = -1;
    vr_aim_camera(0, block, block);
    check_input(true, true, false);
    block[0] = 1;
    frame += 10;
    vr_aim_camera(0, block, block);
    vr_aim_slingshot_seen();
    float u[8], v[8], z[8] = {0}, p[3];
    assert(vr_aim_probe(0, u, v, 8, false, false) == 8);
    vr_aim_result(0, z, 8);
    assert(vr_aim_marker(p) && p[0] > 0);
    frame += 3;
    dx = -.3f;
    vr_aim_center(0, 0);
    check_input(true, true, false);  // stale depth on the right cannot steer a new shot on the left
    frame += 7;
    vr_aim_slingshot_seen();
    assert(vr_aim_marker(p));  // ten-frame depth fallback for drawing
    frame++;
    assert(!vr_aim_marker(p));
    frame += 8;
    vr_aim_camera(0, block, block);
    vr_aim_center(0, 0);
    assert(vr_aim_probe(1, u, v, 8, false, false) == 8);
    frame += 5;
    dx = .3f;
    vr_aim_center(0, 0);
    vr_aim_result(1, z, 8);  // a readback arriving after a switch must keep its original age
    check_input(true, true, false);
    frame = 0;
    check_input(false, false, false);  // stale readings from before a clock reset
    puts("vr_aim: item/sword handoff, gyro, menus, tracking, Beetle, lock and depth passed");
    return 0;
}
