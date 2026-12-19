// clang -O1 tools/test_motion.c -lm -o build/test_motion && build/test_motion
#include <assert.h>
#include "../runtime/hle/motion.h"
#include "../runtime/hle/motion.c"

// Drive the actual guest sensor calls without a runtime, a headset or game files.
static VrJoyConSensor hands[2];
static bool captured;
bool menu_input_captured(void) { return captured; }
bool vr_joycon_sensor(int device, VrJoyConSensor *out) {
    assert(!captured);
    *out = hands[device];
    return true;
}
static bool session_running = true, session_available;
bool vr_running(void) { return session_running; }
bool vr_available(void) { return session_available; }
bool vr_requested(void) { return false; } // no startup calibration
uint64_t rt_frame_period_ns(void) { return 16666667; }
static uint64_t test_frame;
bool g_is_skyward_100;
uint64_t renderer_present_count(void) { return test_frame; }
void input_controller_style_changed(void) {}
void vr_pointer_direction(float u, float v, float out[9]) { (void)u; (void)v; (void)out; }
GuestFn dispatch_lookup(uint64_t addr) { (void)addr; return NULL; }
void hle_override(uint64_t addr, HostFn fn, const char *name) { (void)addr; (void)fn; (void)name; }

static bool near(float a, float b) { return fabsf(a - b) < 1e-3f; }

static SensorState sensor(uint8_t device) {
    SensorHandle handle = {.style_index = STYLE_INDEX_JOY_DUAL, .device = device};
    SensorState state;
    Cpu c = {0};
    c.x[0] = (uintptr_t)&state;
    c.x[1] = (uintptr_t)&handle;
    hid_get_sixaxis_state(&c);
    return state;
}

static void overlay(void) {
    SensorState before[2];
    for (int i = 0; i < 2; ++i) {
        const float q[4] = {i ? 0.5f : -0.5f, 0.5f, 0.5f, 0.5f};
        hands[i] = (VrJoyConSensor){.accel = {3, -2, 4}, .gyro = {2, 3, 1}, .angle = {0.2f, 0.3f, 0.1f},
                                    .delta_ns = 12000000};
        motion_dir_from_q(q, hands[i].direction);
        before[i] = sensor(i);
        assert(before[i].gyro[0] == 2 && before[i].accel[0] == 3);
    }
    captured = true;
    const float level[4] = {0, 0, 0, 1};
    for (int i = 0; i < 2; ++i) motion_dir_from_q(level, hands[i].direction);
    for (int i = 0; i < 2; ++i) {
        for (int frame = 0; frame < 3; ++frame) {
            const SensorState held = sensor(i);
            assert(!memcmp(held.direction, before[i].direction, sizeof held.direction));
            assert(!memcmp(held.angle, before[i].angle, sizeof held.angle));
            for (int j = 0; j < 3; ++j) {
                assert(held.gyro[j] == 0);
                assert(near(held.accel[j], -before[i].direction[j * 3 + 2]));
            }
            assert(held.delta_ns == (int64_t)rt_frame_period_ns());
        }
    }
    captured = false;
    for (int i = 0; i < 2; ++i) {
        hands[i].gyro[0] = -1;
        const SensorState live = sensor(i);
        assert(live.gyro[0] == -1 && live.direction[8] == 1);
    }
}

int main(void) {
    assert(forced_mode() == 1);
    session_running = false;
    session_available = true;
#ifdef __ANDROID__
    assert(forced_mode() == 1);
#else
    assert(forced_mode() == -1);
#endif
    session_available = false;
    assert(forced_mode() == -1);
    session_running = true;
    assert(forced_mode() == 1);
    // Only the active, settled calibration can inject a confirmation.
    atomic_store(&cal_in_run,true);
    atomic_store(&cal_state,2);
    atomic_store(&cal_last_call,45);
    atomic_store(&cal_warm_start,1);
    atomic_store(&cal_run_start,1);
    test_frame=44;
    assert(motion_auto_buttons()==0);
    test_frame=45;
    assert(motion_auto_buttons()==8);
    test_frame=47;
    assert(motion_auto_buttons()==0);
    atomic_store(&cal_in_run,false);
    atomic_store(&cal_state,0);
    test_frame=0;
    // a quarter turn about z (90 degrees / s for 1 s, 100 steps)
    float q[4] = {0, 0, 0, 1}, w[3] = {0, 0, 0.25f}, d[9];
    for (int i = 0; i < 100; i++) motion_integrate(q, w, 0.01f);
    assert(near(q[0], 0) && near(q[1], 0) && near(q[2], sinf((float)M_PI / 4)) && near(q[3], cosf((float)M_PI / 4)));
    motion_dir_from_q(q, d);  // the controller's x axis now points along the world's y
    assert(near(d[0], 0) && near(d[1], 1) && near(d[2], 0));

    // direction matrix and back (both signs of q are the same rotation); the last ones have a negative trace
    const float turns[][3] = {{0.1f, 0, 0}, {0, -0.3f, 0.2f}, {0.4f, 0.4f, -0.4f},
                              {0, 0, 0.5f}, {0.5f, 0, 0}, {0, 0.5f, 0}, {0.3f, -0.4f, 0},
                              {0, 0.49999f, 0}, {0, 0.50001f, 0}};
    for (unsigned i = 0; i < sizeof turns / sizeof turns[0]; i++) {
        float p[4] = {0, 0, 0, 1}, r[4];
        motion_integrate(p, turns[i], 1.0f);
        motion_dir_from_q(p, d);
        SensorState state = {0};
        memcpy(state.direction, d, sizeof d);
        Cpu c = {0};
        c.x[0] = (uintptr_t)&state;
        c.x[1] = (uintptr_t)r;
        hid_sixaxis_quat(&c);
        float sign = p[0] * r[0] + p[1] * r[1] + p[2] * r[2] + p[3] * r[3] < 0 ? -1.0f : 1.0f;
        for (int k = 0; k < 4; k++) assert(near(p[k], sign * r[k]));
    }
    float id[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}, r[4];  // at rest (the no-gyro state): the identity quaternion
    motion_q_from_dir(id, r);
    assert(r[0] == 0 && r[1] == 0 && r[2] == 0 && r[3] == 1);

    overlay();

    // the default map: SDL's up is the Switch's z, toward the player is -y
    MotionMap m;
    assert(motion_parse_map("x,-z,y", &m));
    float up[3] = {0, 9.80665f, 0}, back[3] = {0, 0, 1}, sw[3];
    motion_map(&m, up, sw);
    assert(sw[0] == 0 && sw[1] == 0 && near(sw[2], 9.80665f));
    motion_map(&m, back, sw);
    assert(sw[0] == 0 && sw[1] == -1 && sw[2] == 0);
    assert(motion_parse_map("+y,x,-z", &m) && !motion_parse_map("x,y", &m) && !motion_parse_map("a,b,c", &m) &&
           !motion_parse_map("x,y,z,", &m));
}
