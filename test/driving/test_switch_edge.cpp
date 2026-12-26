// A switch channel resting right on the edge between two positions, with the few us of jitter a PWM
// receiver has: a 3-position switch in the middle on a channel set as 2 positions (the default).
#include "driving.h"

// 20 ms pulses for a while; how many times the lights or the switch position changed
static int changes(int pulses, uint16_t aux1, int jitter) {
    int n = 0;
    for (int i = 0; i < pulses; i++) {
        Pwm_rx.pulse(1, 1500);
        Pwm_rx.pulse(0, 1500);
        Pwm_rx.pulse(2, jitter ? aux1 - jitter + rand() % (2 * jitter + 1) : aux1);
        for (int k = 0; k < 7; k++) {
            const uint16_t was = auxVal[0];
            pass();
            n += auxVal[0] != was;
        }
    }
    return n;
}

int main() {
    drivingDefaults();
    config.rc.protocol = pixeldrift::RC_PROTO_PWM;
    boot();
    char what[90];
    changes(100, 1000, 3);
    CHECK("switch down: lights off", !mainLightsOn());
    for (int jitter : {1, 3, 5, 10}) {
        changes(50, 1000, 0);
        const int n = changes(500, 1500, jitter);
        snprintf(what, sizeof what, "middle, +-%d us, 10 s: changed %d times, lights on", jitter, n);
        CHECK(what, n == 1 && mainLightsOn());
    }
    CHECK("up: lights on", changes(100, 2000, 3) == 0 && mainLightsOn());
    CHECK("back to the middle: still on", changes(500, 1500, 5) == 0 && mainLightsOn());
    CHECK("down: lights off", changes(100, 1000, 3) == 1 && !mainLightsOn());

    // Every switch size, up and down through its positions: each still reads as itself
    for (int positions = 2; positions <= 9; positions++) {
        config.rc.aux[0].positions = positions;
        changes(20, 1000, 0);
        bool right = true;
        for (int i = 0; i < 2 * positions - 1; i++) {
            const int p = i < positions ? i : 2 * positions - 2 - i;
            changes(20, 1000 + 1000 * p / (positions - 1), 3);
            right &= auxVal[0] == p;
        }
        snprintf(what, sizeof what, "%d positions: all read right, both ways", positions);
        CHECK(what, right);
    }
    return done();
}
