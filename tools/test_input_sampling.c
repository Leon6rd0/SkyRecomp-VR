#include <assert.h>
#include <stdint.h>
static uint64_t test_time;
uint64_t test_now_ns(void) { return test_time; }
#define plat_now_ns test_now_ns
#define vr_joycon_state test_vr_state
#define menu_input_captured test_menu_captured
#include "../runtime/hle/input.c"
#undef plat_now_ns
#undef vr_joycon_state
#undef menu_input_captured

static bool captured, tracked;
static uint32_t buttons;
bool test_menu_captured(void) { return captured; }
bool test_vr_state(VrJoyConState *out) {
    *out = (VrJoyConState){.buttons = buttons};
    return tracked;
}

int main(void) {
    uint64_t state[5] = {0}; uint32_t id = 0;
    Cpu c = {0}; c.x[0] = (uintptr_t)state; c.x[1] = (uintptr_t)&id;
    g_is_skyward = true; g_settings.free_cam = false;
    test_time = 400000000; script_buttons = 1;
    fill_state(&c, 1); assert(state[0] == 101 && state[1] == 1);
    fill_state(&c, 1); assert(state[0] == 101 && state[1] == 1);
    test_time += 3999999; fill_state(&c, 1); assert(state[0] == 101 && state[1] == 1);
    test_time++; fill_state(&c, 1); assert(state[0] == 102 && state[1] == 1);
    script_buttons = 0; test_time += 4000000;
    fill_state(&c, 1); assert(state[0] == 103 && !state[1]);
    // A paired controller reports both halves. Losing focus or opening
    // settings must not leak a movie skip into the guest.
    tracked = true;
    buttons = 1u << BTN_PLUS;
    fill_state(&c, 0x15);
    assert(state[1] == buttons && state[4] == 0x15);
    assert(input_buttons_now() == buttons);
    captured = true;
    assert(!input_buttons_now());
    fill_state(&c, 0x15);
    assert(!state[1]);
    captured = tracked = false;
    assert(!input_buttons_now());
    puts("HID sampling: steady clock preserves repeated samples and advances without a rendered frame");
}
