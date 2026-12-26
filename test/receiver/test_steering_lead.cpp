// PWM receiver: the steering lead comes off (or its wire breaks) in a turn, while the throttle lead
// keeps working. The turn signal must not stay on for the rest of the run.
#include "receiver.h"

int main() {
    pixeldrift::configBegin(Terminal);
    config.rc.protocol = pixeldrift::RC_PROTO_PWM;
    boot();
    pwm(60, 1500, 1500);
    pwm(10, 1500, 1900);
    CHECK("full right", carState[STEERING] == TURNING_RIGHT);
    pwm(10, 1500, 0);
    CHECK("0.2 s without steering pulses: held", carState[STEERING] == TURNING_RIGHT);
    pwm(20, 1500, 0);
    CHECK("0.6 s without steering pulses: straight", carState[STEERING] == NOT_TURNING);
    pwm(10, 1800, 0);
    CHECK("the throttle still works", throttlePercent > 40);
    pwm(5, 1500, 1100);
    CHECK("plugged back in, full left", carState[STEERING] == TURNING_LEFT);
    return done();
}
