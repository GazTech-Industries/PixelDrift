// A headlight whose Running colour is off (a lamp only used for high beams) stays dark when the lights
// come on and go off. The other headlights still fade up past their Running colour and settle.
#include "driving.h"

int main() {
    for (int hid = 1; hid >= 0; hid--) {
        printf("HID-style headlights %s\n", hid ? "on" : "off");
        drivingDefaults();
        config.features.hidHeadlights = hid;
        config.lamps[RF_HEAD].running = pixeldrift::COL_OFF;
        headlightFade = HEADLIGHTS_OFF;
        boot();

        int lit = 0, brightest = 0, other = 0;
        const auto watch = [&](uint16_t lights) {
            for (int i = 0; i < 300; i++) {   // 3 s
                drive(0.01, MID, MID, lights);
                const CRGB& c = carleds[RF_HEAD];
                lit += bool(c);
                brightest = std::max<int>(brightest, std::max(c.r, std::max(c.g, c.b)));
                other = std::max<int>(other, carleds[LF_HEAD].b);
            }
        };
        watch(SWITCH_ON);
        printf("      lights on: the lamp was lit in %d of 300 looks, brightest %d\n", lit, brightest);
        CHECK("Running off: dark while the lights come on", lit == 0);
        CHECK("the other headlight fades up and settles", shows(LF_HEAD, pixeldrift::COL_HEADLIGHT) &&
                                                          other > (hid ? 240 : 140));
        drive(0.1, MID, MID, SWITCH_ON);
        for (int i = 0; i < 20; i++) {
            gti::SbusData d = {};
            for (auto& c : d.ch) c = MID;
            d.ch[AUX1] = d.ch[AUX2] = SWITCH_ON;
            Sbus_rx.feed(d);
            pass();
        }
        CHECK("high beams: lit", shows(RF_HEAD, pixeldrift::COL_HIGHBEAM));
        drive(0.1, MID, MID, SWITCH_ON);
        lit = 0;
        watch(SWITCH_OFF);
        CHECK("dark while the lights go off", lit == 0 && !carleds[LF_HEAD]);
    }
    return done();
}
