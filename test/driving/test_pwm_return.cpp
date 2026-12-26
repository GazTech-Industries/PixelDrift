// A PWM receiver's signal coming back with the lights switch on Aux 1 (CH3). Its pulses arrive one
// channel after the other, so the throttle's comes a few ms before Aux 1's: the lights mustn't blink.
#include "driving.h"

static int litPasses, darkPasses;

// Frames of 21 ms: steering, throttle, then Aux 1, 3 ms apart. throttle 0 = the receiver isn't sending.
static void frames(int n, uint16_t throttle, uint16_t aux1) {
    litPasses = darkPasses = 0;
    for (int i = 0; i < n * 7; i++) {
        if (throttle && i % 7 == 0) Pwm_rx.pulse(1, 1500);
        if (throttle && i % 7 == 1) Pwm_rx.pulse(0, throttle);
        if (throttle && aux1 && i % 7 == 2) Pwm_rx.pulse(2, aux1);
        pass();
        (mainLightsOn() ? litPasses : darkPasses)++;
    }
}

int main() {
    drivingDefaults();
    config.rc.protocol = pixeldrift::RC_PROTO_PWM;
    boot();
    frames(100, 1500, 1000);
    frames(50, 1700, 1000);
    CHECK("driving, lights switched off", !mainLightsOn());
    frames(50, 0, 0);
    CHECK("signal lost: still off", rcSignalLost && litPasses == 0);
    frames(50, 1500, 1000);
    CHECK("signal back: no blink on", !rcSignalLost && litPasses == 0);

    frames(3500, 1500, 2000);
    CHECK("parked 70 s, lights switched on: hazards", mainLightsOn() && hazardsActive);
    frames(50, 0, 0);
    CHECK("signal lost: lights and hazards carry on", rcSignalLost && darkPasses == 0 && hazardsActive);
    frames(50, 1500, 2000);
    CHECK("signal back: no blink off", !rcSignalLost && darkPasses == 0);
    CHECK("signal back: hazards carry on", hazardsActive);

    frames(50, 0, 0);
    frames(50, 1500, 0);
    CHECK("back without the Aux 1 wire: no longer a switch", !auxFn.lightsFitted);
    return done();
}
