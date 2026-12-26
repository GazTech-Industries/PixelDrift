// The LED power switch with the lights off: off to save the battery, but on for whatever should still
// show: a turn signal, or a lamp with a Dark colour.
#include "driving.h"

int main() {
    drivingDefaults();
    boot();
    drive(3, MID, MID, SWITCH_ON);
    CHECK("lights on: headlights lit", mainLightsOn() && seen(LF_HEAD) && shows(LF_HEAD, pixeldrift::COL_HEADLIGHT));
    drive(3, MID, MID, SWITCH_OFF);
    CHECK("lights off: LED power off", !mainLightsOn() && !ledPower);

    drive(0.5, RIGHT, MID, SWITCH_OFF);
    CHECK("turning with the lights off: signal seen", seen(RF_TURN) && seen(RR_TURN) && !seen(LF_TURN));
    int switches = 0;
    for (int i = 0, last = ledPower; i < 20; i++, last = ledPower) {
        drive(0.25, RIGHT, MID, SWITCH_OFF);
        switches += ledPower != last;
    }
    CHECK("LED power stays on between flashes", switches == 0 && ledPower);
    drive(1, MID, MID, SWITCH_OFF);
    CHECK("straight again: LED power off", !ledPower);

    for (auto& l : config.lamps) {
        if (l.kind == TURN_RIGHT) l.kind = OTHER;
    }
    drive(1, RIGHT, MID, SWITCH_OFF);
    CHECK("no lamps to signal with: LED power stays off", !ledPower);

    config.lamps[LF_SIDE].dark = pixeldrift::COL_SIDELIGHT;
    drive(1, MID, MID, SWITCH_OFF);
    CHECK("a lamp's Dark colour is seen", seen(LF_SIDE));
    config.lamps[LF_SIDE].dark = pixeldrift::COL_OFF;
    drive(1, MID, MID, SWITCH_OFF);
    CHECK("Dark colour off again: LED power off", !ledPower);

    ledPowerPin = pixeldrift::PIN_NONE;   // a board with no LED power switch
    ledPower = 1;
    drive(1, MID, MID, SWITCH_OFF);
    CHECK("no power switch: left alone", ledPower);
    return done();
}
