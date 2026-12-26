// The underglow's Steering dimmer: right brightens, left dims, at the same pace however long a loop
// takes, and it leaves the brightness to the underglow knob when that sets it.
#include "driving.h"

static void start(uint8_t level, uint8_t limit) {
    config.underglowMaxBrightness = limit;
    config.underglow.brightness = ugLevel = level;
    steeringAngle = 0;
    testMillis += 3;
    serviceUnderglow(pixeldrift::UGFX_DIMMER);
}
static void steer(float angle, uint32_t ms, uint32_t loopMs = 3) {
    steeringAngle = angle;
    for (uint32_t t = 0; t < ms; t += loopMs) {
        testMillis += loopMs;
        serviceUnderglow(pixeldrift::UGFX_DIMMER);
    }
}
static bool showing(uint8_t level) { return ugleds[0] == CRGB(ugKnobColour(level)); }

// Seconds from dark to the limit, with loops this long
static double sweep(float angle, uint32_t loopMs) {
    start(0, 100);
    const uint32_t from = testMillis;
    while (ugLevel < 100) steer(angle, loopMs, loopMs);
    printf("      %.0f degrees, %u ms loops: dark to full in %.2f s\n", angle, loopMs, (testMillis - from) / 1000.0);
    return (testMillis - from) / 1000.0;
}

int main() {
    drivingDefaults();
    boot();
    config.colours[pixeldrift::COL_UNDERGLOW_MAN] = {64, 255, 100};

    CHECK("gentle steering: same pace with 1 ms and 3 ms loops", fabs(sweep(20, 1) / sweep(20, 3) - 1) < 0.1);
    CHECK("hard steering: same pace with 1 ms and 3 ms loops", fabs(sweep(45, 1) / sweep(45, 3) - 1) < 0.1);

    start(50, 100);
    steer(20, 340);
    CHECK("right brightens", ugLevel > 55 && showing(ugLevel));
    const uint8_t level = ugLevel;
    steer(0, 30);
    CHECK("saved once the steering is let go", config.underglow.brightness == level);
    steer(-20, 5000);
    CHECK("left dims to dark", ugLevel == 0 && !ugleds[0]);

    start(100, 100);
    int dark = 0, full = 0;
    for (int i = 0; i < 1000; i++) {
        steer(45, 3);
        dark += !ugleds[0];
        full += showing(100);
    }
    CHECK("blinks at the limit", dark > 300 && full > 300 && ugLevel == 100);
    steer(-45, 200);   // a flick from right to left, without a reading in the middle
    CHECK("flicked to the left: shows the new brightness, no blinking", ugLevel < 100 && showing(ugLevel));

    start(200, 60);   // a saved brightness over the limit
    steer(-20, 200);
    CHECK("brightness over the limit: dims straight away", showing(ugLevel) && ugLevel < 60 && ugLevel > 45);

    start(80, 100);   // the underglow knob, set to turn the brightness, at 20 %
    config.underglow.knobBrightness = auxFn.hueFitted = true;
    auxFn.hue = 51;
    steer(0, 3);
    const CRGB knob = ugleds[0];
    int changed = 0;
    for (int i = 0; i < 2000; i++) {
        steer(45, 3);
        changed += ugleds[0] != knob;
    }
    steer(-45, 300);
    steer(0, 3);
    printf("      underglow changed in %d of 2000 looks, saved brightness 80 -> %d\n", changed, config.underglow.brightness);
    CHECK("knob sets the brightness: steering changes nothing", !changed && config.underglow.brightness == 80);
    return done();
}
