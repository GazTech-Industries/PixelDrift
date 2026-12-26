// PixelDrift PCB, PWM receiver, "Learn the centre at power-up" switched off: moving the second wire
// back to steering must use the saved centre too, not measure it from whatever the wheel is doing.
#define PWM_TWO_WIRES
#include "receiver.h"

int main() {
    pixeldrift::configBegin(Terminal);
    config.rc.protocol = pixeldrift::RC_PROTO_PWM;
    boot();
    pwm(60, 1500, 1510);
    CHECK("learned at power-up and saved", pwmCh[PWM_STEERING].neutralUs == 1510 && testNvs["n2s"] == 1510);

    config.rc.learnCentre = false;
    pageChange("{\"rc\":{\"pwmWire2\":\"aux1\"}}");
    pwm(10, 1500, 1000);
    pageChange("{\"rc\":{\"pwmWire2\":\"steering\"}}");
    pwm(60, 1500, 1590);   // the wheel held a little to the right
    CHECK("learning off: the saved centre is used", pwmCh[PWM_STEERING].neutralUs == 1510);
    CHECK("learning off: the saved centre isn't replaced", testNvs["n2s"] == 1510);

    config.rc.learnCentre = true;
    pageChange("{\"rc\":{\"pwmWire2\":\"aux1\"}}");
    pwm(10, 1500, 1000);
    pageChange("{\"rc\":{\"pwmWire2\":\"steering\"}}");
    pwm(60, 1500, 1490);
    CHECK("learning on: measured again", pwmCh[PWM_STEERING].neutralUs == 1490);
    return done();
}
