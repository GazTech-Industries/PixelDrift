// Switching the receiver type between SBUS and iBUS on the RC page. They send different units, so
// the saved ranges have to follow, or a car at rest reads as full brake and hard left.
#include "receiver.h"

static void ibus(int frames, uint16_t steer, uint16_t throttle) {
    for (int f = 0; f < frames; f++) {
        gti::IbusData d = {};
        for (auto& c : d.ch) c = 1500;
        d.ch[0] = steer;
        d.ch[1] = throttle;
        Ibus_rx.feed(d);
        testMillis += 7;
        loopOnce();
    }
}

int main() {
    pixeldrift::configBegin(Terminal);
    config.rc.low[THROTTLE] = 172;   // learned on the RC page
    config.rc.high[THROTTLE] = 1811;
    config.rc.low[STEERING] = 352;
    config.rc.high[STEERING] = 1696;
    boot();
    sbus(60, {992, 992});
    CHECK("SBUS at rest", throttlePercent == 0);

    pageChange("{\"rc\":{\"protocol\":\"IBUS\"}}");
    sbus(60, {992, 992});
    CHECK("iBUS picked, not rebooted yet: SBUS still at rest", throttlePercent == 0 && carState[STEERING] == NOT_TURNING);
    boot();   // the reboot the page asks for
    ibus(60, 1500, 1500);
    CHECK("iBUS at rest", throttlePercent == 0 && carState[STEERING] == NOT_TURNING);
    ibus(3, 1100, 2000);
    CHECK("iBUS full left, full throttle", throttlePercent > 95 && steeringAngle < -85);

    pageChange("{\"rc\":{\"protocol\":\"SBUS\"}}");
    ibus(60, 1500, 1500);
    CHECK("SBUS picked, not rebooted yet: iBUS still at rest", throttlePercent == 0 && carState[STEERING] == NOT_TURNING);
    boot();   // the reboot the page asks for
    sbus(60, {992, 992});
    CHECK("SBUS again, at rest", throttlePercent == 0 && carState[STEERING] == NOT_TURNING);
    printf("SBUS ranges after the round trip: steering %u..%u, throttle %u..%u\n", config.rc.low[STEERING],
           config.rc.high[STEERING], config.rc.low[THROTTLE], config.rc.high[THROTTLE]);
    CHECK("the learned SBUS ranges came back", abs(config.rc.low[THROTTLE] - 172) <= 1 && abs(config.rc.high[THROTTLE] - 1811) <= 1 &&
                                               abs(config.rc.low[STEERING] - 352) <= 1 && abs(config.rc.high[STEERING] - 1696) <= 1);

    pageChange("{\"rc\":{\"protocol\":\"IBUS\",\"cal\":[[1100,1900],[1050,1950]]}}");
    CHECK("ranges sent with the type (a profile, an import) are used as they are",
          config.rc.low[STEERING] == 1100 && config.rc.high[THROTTLE] == 1950);
    return done();
}
