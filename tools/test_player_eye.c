#include <assert.h>
#include <stdio.h>
#include "../runtime/hle/player_eye.h"

int main(void) {
    PlayerEyeHistory a = {0}, b = {0};
    float eye[3] = {1, 150, 0}, player[3] = {1, -5000, 0};
    assert(!player_eye_frozen(&a, 1, 0, eye));
    assert(!player_eye_frozen(&a, 1, 0, eye));
    assert(player_eye_frozen(&a, 2, 0, eye));
    assert(player_eye_frozen(&a, 2, 0, eye));
    assert(!player_eye_frozen(&b, 2, 0, eye));
    assert(!player_eye_near(eye, NULL));
    assert(player_eye_near(eye, player));
    player[0] = 301;
    assert(player_eye_near(eye, player));
    player[0] = 302;
    assert(!player_eye_near(eye, player));
    player[0] = 1;
    player[2] = -10000;
    assert(!player_eye_near(eye, player));
    eye[2] = player[2];
    assert(!player_eye_frozen(&a, 2, 0, eye));
    assert(player_eye_frozen(&a, 2, 1, eye));
    eye[1] += 1;
    assert(!player_eye_frozen(&a, 2, 1, eye));
    eye[0] = NAN;
    assert(!player_eye_near(eye, player));
    puts("PASS room changes, stationary samples and diving");
    return 0;
}
