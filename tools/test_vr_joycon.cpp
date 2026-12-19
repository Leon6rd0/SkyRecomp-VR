// Standalone, no headset or game data required. Run from the repository root with default tuning.
// clang++ -std=c++17 -Iruntime/nvn/vulkan tools/test_vr_joycon.cpp runtime/nvn/vulkan/JoyConTranslator.cpp -pthread -o /tmp/test_vr_joycon
#include "JoyConTranslator.h"

#include <cassert>
#include <cmath>
#include <cstdio>

using skyrecomp::vr::JoyConTranslator;

static bool spatial;
extern "C" bool vr_sword_spatial(void) { return spatial; }

static constexpr int64_t Frame = 16666667;
static constexpr float Gravity = 9.80665f;
static constexpr float TwoPi = 6.28318530718f;

static SkyVrControllers sample() {
    SkyVrControllers s{};
    s.active = true;
    s.time_ns = 1000000000;
    s.reference[3] = 1;
    for (auto &h : s.hand) {
        h.tracked = h.velocity_valid = true;
        h.orientation[3] = 1;
    }
    return s;
}

static SkyJoyConSensor readSensor(const JoyConTranslator &t, int hand) {
    SkyJoyConSensor out{};
    const bool tracked = t.sensor(hand, out);
    assert(tracked);
    return out;
}

static void near(float actual, float expected) {
    assert(std::abs(actual - expected) < 0.0001f);
}

static void neutral(const SkyJoyConSensor &s, float angle = 0) {
    assert(s.delta_ns == 0);
    for (int i = 0; i < 3; ++i) {
        near(s.gyro[i], 0);
        near(s.accel[i], -s.direction[3 * i + 2]);
        near(s.angle[i], i == 0 ? angle : 0);
    }
}

static void rates(int hz) {
    JoyConTranslator t;
    auto s = sample();
    const auto start = s.time_ns;
    s.hand[1].angular_velocity[0] = TwoPi / 2;
    t.update(s);
    neutral(readSensor(t, 1));
    for (int i = 1; i <= hz / 3; ++i) {
        s.time_ns = start + std::llround(1e9 * i / hz);
        const float seconds = float(i) / hz;
        s.hand[0].linear_velocity[2] = -Gravity * seconds;  // forward shield push at 1 g
        t.update(s);
        near(readSensor(t, 0).accel[1], std::exp2(-60 * seconds) - 1);
        const auto r = readSensor(t, 1);
        near(r.gyro[0], 0.5f);
        near(r.angle[0], 0.5f * seconds);
    }
}

static void discontinuities() {
    JoyConTranslator t;
    auto s = sample();
    auto &r = s.hand[1];
    t.update(s);
    s.time_ns += Frame;
    r.linear_velocity[0] = Gravity / 60;
    r.angular_velocity[0] = TwoPi;
    t.update(s);
    const auto before = readSensor(t, 1);
    near(before.accel[0], -0.5f);
    near(before.angle[0], 1.f / 60);

    r.linear_velocity[0] = 20;  // conflicting duplicate must not poison next difference
    s.buttons = SKY_JC_A;
    t.update(s);
    neutral(readSensor(t, 1), before.angle[0]);
    assert(t.state().buttons == SKY_JC_A);
    s.time_ns += Frame;
    r.linear_velocity[0] = Gravity / 60;
    t.update(s);
    const auto after = readSensor(t, 1);
    near(after.accel[0], -0.25f);
    near(after.angle[0], 2.f / 60);

    for (int64_t delta : {500000, 100000000, 2000000000, -16666667}) {
        s.time_ns += delta;
        r.linear_velocity[0] += 3;
        t.update(s);
        neutral(readSensor(t, 1), after.angle[0]);
    }
    s.time_ns += Frame;
    t.update(s);
    near(readSensor(t, 1).accel[0], 0);
    near(readSensor(t, 1).angle[0], 3.f / 60);
    s.time_ns = 0;
    t.update(s);
    neutral(readSensor(t, 1), 3.f / 60);
    s.time_ns = Frame;
    t.update(s);
    neutral(readSensor(t, 1), 3.f / 60);
    s.active = false;
    t.update(s);
    SkyJoyConSensor out{};
    assert(!t.sensor(1, out) && t.state().buttons == 0);
    s.active = true;
    t.update(s);
    neutral(readSensor(t, 1));
}

static void loss() {
    for (int fault = 0; fault < 7; ++fault) {
        JoyConTranslator t;
        auto s = sample();
        auto &r = s.hand[1];
        t.update(s);
        s.time_ns += Frame;
        r.linear_velocity[2] = -1;
        t.update(s);
        assert(readSensor(t, 1).accel[1] < -2);
        s.time_ns += Frame;
        s.hand[0].angular_velocity[0] = TwoPi;
        r.orientation[0] = r.orientation[3] = std::sqrt(0.5f); // tilted 90 degrees
        switch (fault) {
        case 0: r.tracked = false; break;
        case 1: r.orientation[1] = NAN; break;
        case 2: r.orientation[0] = r.orientation[3] = 0; break;
        case 3: r.position[2] = INFINITY; break;
        case 4: r.linear_velocity[2] = NAN; break;
        case 5: r.angular_velocity[0] = INFINITY; break;
        case 6: r.velocity_valid = false; break; // overlay
        }
        t.update(s);
        near(readSensor(t, 0).gyro[0], 1); // sword tracking never silences the shield
        if (fault < 4) {
            SkyJoyConSensor out{};
            assert(!t.sensor(1, out));
        } else {
            const auto tilted = readSensor(t, 1);
            neutral(tilted);
            near(tilted.accel[1], -1);
        }
        s.time_ns += Frame;
        r = sample().hand[1];
        r.linear_velocity[2] = 2;
        r.angular_velocity[0] = TwoPi;
        t.update(s);
        neutral(readSensor(t, 1));
        s.time_ns += Frame;
        t.update(s);
        near(readSensor(t, 1).gyro[0], 1);
        near(readSensor(t, 1).accel[1], 0);
    }
}

static void sword() {
    spatial = true;
    JoyConTranslator t;
    auto s = sample();
    t.update(s);
    for (auto &h : s.hand) {
        h.linear_velocity[0] = 0.8f;
        h.angular_velocity[2] = 3; // twist should not count as a slash
    }
    s.time_ns += Frame;
    t.update(s);
    near(readSensor(t, 1).gyro[2], -1 / TwoPi);
    near(readSensor(t, 1).gyro[1], 0);
    near(readSensor(t, 0).gyro[2], 0);
    near(readSensor(t, 0).gyro[1], -3 / TwoPi);
    auto &r = s.hand[1];
    r.linear_velocity[0] = 0;
    r.linear_velocity[1] = 0.8f;
    s.time_ns += Frame;
    t.update(s);
    near(readSensor(t, 1).gyro[0], 1 / TwoPi);
    r.linear_velocity[1] = 0;
    r.linear_velocity[2] = -1;
    s.time_ns += Frame;
    t.update(s);
    const auto thrust = readSensor(t, 1);
    for (float g : thrust.gyro) near(g, 0);
    assert(thrust.accel[1] < -2);
    spatial = false;
}

int main() {
    for (int hz : {30, 45, 60, 72, 90, 120}) rates(hz);
    discontinuities();
    loss();
    sword();
    std::puts("Joy-Con motion regressions passed (30/45/60/72/90/120 Hz, gaps, loss, shield, sword)");
}
