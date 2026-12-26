// The transmitter is switched off or goes out of range. An SBUS receiver then sends its failsafe
// positions with the failsafe flag set. Those aren't the driver's sticks, so nothing may follow them.
#include "receiver.h"

int main() {
    pixeldrift::configBegin(Terminal);
    boot();
    sbus(60, {992, 992, 992, 1792});
    CHECK("sticks at rest, lights switch on", carState[THROTTLE] == IDLING && auxFn.lights == ON);

    // Failsafe positions: steering full right, throttle full brake, lights switch off
    sbus(1, {1792, 192, 992, 192}, true, true);
    CHECK("first failsafe frame: no brake, no turn", carState[THROTTLE] == IDLING && carState[STEERING] == NOT_TURNING);
    CHECK("first failsafe frame: lights stay on", auxFn.lights == ON);
    sbus(100, {1792, 192, 992, 192}, true, true);
    CHECK("0.9 s of failsafe: the signal is lost", rcSignalLost);
    CHECK("0.9 s of failsafe: the lights switch kept its last position", auxFn.lights == ON);

    // The transmitter comes back, a few frames still flagged lost
    sbus(3, {992, 992, 992, 1792}, true, false);
    CHECK("back from failsafe doesn't look like a misused lost-frame flag", !rcLink.lostFlagIgnored);
    sbus(3, {992, 1392, 992, 1792});
    CHECK("the sticks work again", !rcSignalLost && throttlePercent > 40);
    sbus(20, {992, 192, 992, 1792}, true, false);
    CHECK("a short dropout holds the last real sticks", throttlePercent > 40);
    sbus(2, {992, 992, 992, 192});
    CHECK("the lights switch works again", throttlePercent == 0 && auxFn.lights == OFF);

    // A receiver that flags live frames as lost still works (its flag gets ignored)
    sbus(3, {992, 992}, true);
    sbus(10, {992, 1392}, true);
    CHECK("a misused lost-frame flag is still spotted", rcLink.lostFlagIgnored && throttlePercent > 40);
    return done();
}
