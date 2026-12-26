// The turbo flame on the exhaust lamps: it follows the Exhaust colour, an Exhaust colour with no
// brightness means no flame, and it runs at the same pace however long a loop takes.
#include <Arduino.h>
// Arduino's map() as the ESP32 core has it: -1 when the input range is empty
inline long esp32Map(long x, long inMin, long inMax, long outMin, long outMax) {
    return inMax == inMin ? -1 : (x - inMin) * (outMax - outMin) / (inMax - inMin) + outMin;
}
#define map esp32Map
#include "driving.h"

struct Flame { int brightest = 0; double red = 0, green = 0; };

// Full throttle for 3 s
static Flame burn(pixeldrift::Hsv exhaust) {
    config.colours[pixeldrift::COL_EXHAUST] = exhaust;
    turboCounter = 0;
    throttlePercent = 100;
    Flame f;
    double r = 0, g = 0, b = 0;
    for (int i = 0; i < 1000; i++) {
        testMillis += 3;
        serviceTurboMode();
        const CRGB& c = carleds[EXHAUST_1];
        f.brightest = std::max<int>(f.brightest, std::max(c.r, std::max(c.g, c.b)));
        r += c.r, g += c.g, b += c.b;
    }
    if (!f.brightest) {
        printf("      exhaust [%d, %d, %d]: dark\n", exhaust.h, exhaust.s, exhaust.v);
        return f;
    }
    f.red = r / (r + g + b);
    f.green = g / (r + g + b);
    printf("      exhaust [%d, %d, %d]: brightest %d, %.0f%% red, %.0f%% green, %.0f%% blue\n", exhaust.h, exhaust.s,
           exhaust.v, f.brightest, 100 * f.red, 100 * f.green, 100 * (1 - f.red - f.green));
    return f;
}

// Seconds for the flame to burn and go dark once, on average, with loops this long
static double cycle(double loopMs) {
    config.colours[pixeldrift::COL_EXHAUST] = {20, 255, 50};
    turboCounter = 0;
    int cycles = 0;
    uint16_t last = 0;
    const uint32_t start = testMillis;
    for (double t = 0; t < 120000; t += loopMs) {
        testMillis = start + uint32_t(t);
        serviceTurboMode();
        cycles += turboCounter < last;
        last = turboCounter;
    }
    const double s = 120.0 / std::max(cycles, 1);
    printf("      %.1f ms loops: a flame every %.1f s\n", loopMs, s);
    return s;
}

int main() {
    drivingDefaults();
    boot();
    srand(1);
    Flame f = burn({20, 255, 50});
    CHECK("default Exhaust colour: a bright, mostly red flame", f.brightest > 200 && f.red > 0.6);
    CHECK("Exhaust brightness 0: no flame", burn({20, 255, 0}).brightest == 0);
    CHECK("Exhaust black: no flame", burn({0, 0, 0}).brightest == 0);
    CHECK("Exhaust green: a green flame", burn({96, 255, 50}).green > 0.6);
    const double fast = cycle(0.8), slow = cycle(3);
    CHECK("the same pace with 0.8 ms and 3 ms loops", fabs(fast / slow - 1) < 0.1);
    return done();
}
