// Learning the throttle centre when the brake end point is turned down on the transmitter, so the
// throttle's range is lopsided and a centred stick isn't near the middle of it.
#include "receiver.h"

static void powerUp(uint8_t protocol, uint16_t low, uint16_t high) {
    config.rc.protocol = protocol;
    config.rc.low[THROTTLE] = low;
    config.rc.high[THROTTLE] = high;
    boot();
}

int main() {
    pixeldrift::configBegin(Terminal);
    char what[80];
    for (int brake : {100, 50, 35, 30, 20, 13}) {
        powerUp(pixeldrift::RC_PROTO_SBUS, 992 - 8 * brake, 1792);
        sbus(60, {992, 992});
        snprintf(what, sizeof what, "SBUS, brake end point %d %%, sticks at rest", brake);
        CHECK(what, throttlePercent == 0 && carState[THROTTLE] == IDLING);
    }
    sbus(5, {992, uint16_t(992 - 8 * 13)});
    CHECK("full brake still reads -100 %", throttlePercent == -100);
    powerUp(pixeldrift::RC_PROTO_SANWA, 1350, 2000);
    sanwa(60, 1500, 1500);
    CHECK("Sanwa, brake end point 30 %, sticks at rest", throttlePercent == 0);
    powerUp(pixeldrift::RC_PROTO_SANWA, 258, 1325);
    sanwa(60, 1500, 772);
    CHECK("Sanwa radio from the decoder library's capture (258..1325, rests at 772)", throttlePercent == 0);

    // A held stick still isn't taken as the centre
    powerUp(pixeldrift::RC_PROTO_SBUS, 192, 1792);
    sbus(60, {992, 1500});
    sbus(5, {992, 992});
    CHECK("SBUS, throttle held at power-up, then let go", throttlePercent == 0);
    return done();
}
