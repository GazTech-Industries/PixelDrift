#pragma once
// Just enough of FastLED to run main.cpp's lamp code on a PC. The colours are a plain HSV to RGB, not
// FastLED's rainbow, so compare a lamp with CRGB(cfgColour(...)), not with numbers from a real strip.
#include <Arduino.h>

struct CHSV {
    union { uint8_t hue; uint8_t h; };
    union { uint8_t sat; uint8_t s; };
    union { uint8_t val; uint8_t v; };
    CHSV() : hue(0), sat(0), val(0) {}
    CHSV(uint8_t h_, uint8_t s_, uint8_t v_) : hue(h_), sat(s_), val(v_) {}
};

inline uint8_t scale8(uint8_t i, uint8_t scale) { return (uint16_t(i) * (1 + uint16_t(scale))) >> 8; }

struct CRGB {
    enum Named { Black = 0 };
    uint8_t r = 0, g = 0, b = 0;
    CRGB() {}
    CRGB(Named) {}
    CRGB(uint8_t r_, uint8_t g_, uint8_t b_) : r(r_), g(g_), b(b_) {}
    CRGB(const CHSV& c) {
        const uint8_t low = c.val - scale8(c.val, c.sat);
        const uint8_t part = c.hue % 85, up = low + (c.val - low) * part / 85, down = low + (c.val - low) * (85 - part) / 85;
        switch (c.hue / 85) {
            case 0:  r = down; g = up; b = low; break;
            case 1:  r = low; g = down; b = up; break;
            default: r = up; g = low; b = down; break;
        }
    }
    explicit operator bool() const { return r || g || b; }
    bool operator==(const CRGB& o) const { return r == o.r && g == o.g && b == o.b; }
    bool operator!=(const CRGB& o) const { return !(*this == o); }
};

inline void fill_solid(CRGB* leds, int n, const CRGB& c) { for (int i = 0; i < n; i++) leds[i] = c; }
inline CRGB blend(const CRGB& a, const CRGB& b, uint8_t amount) {
    const auto mix = [amount](int x, int y) { return uint8_t(x + (y - x) * amount / 255); };
    return CRGB(mix(a.r, b.r), mix(a.g, b.g), mix(a.b, b.b));
}
inline uint16_t beat88(uint16_t bpm88) { return (millis() * bpm88 * 280) >> 16; }
inline uint8_t beat8(uint16_t bpm, uint32_t = 0) { return beat88(bpm << 8) >> 8; }
inline uint8_t beatsin8(uint16_t bpm, uint8_t lo = 0, uint8_t hi = 255) {
    const uint8_t t = beat8(bpm);
    return lo + scale8(t < 128 ? t * 2 : (255 - t) * 2, hi - lo);
}

// Runs its block at most once every n ms, as FastLED's does
struct EveryMs {
    uint32_t last, period;
    explicit EveryMs(uint32_t n) : last(millis()), period(n) {}
    bool ready() {
        if (millis() - last < period) return false;
        last = millis();
        return true;
    }
};
#define EVERY_JOIN2(a, b) a##b
#define EVERY_JOIN(a, b) EVERY_JOIN2(a, b)
#define EVERY_N_MILLISECONDS(n)                  \
    static EveryMs EVERY_JOIN(every, __LINE__)(n); \
    if (EVERY_JOIN(every, __LINE__).ready())
