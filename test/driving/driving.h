#pragma once
// The driving logic and lamp code under test, on top of the receiver code (see run.py).
// Strip: the usual front and back lamps (LAMPS below), 8 underglow LEDs, 5 spectator LEDs.
#include "receiver.h"
#include "fastled.h"

// main.cpp's globals and functions that the lamp code uses
CRGB carleds[pixeldrift::MAX_LAMPS], ugleds[pixeldrift::MAX_UNDERGLOW], specleds[pixeldrift::MAX_SPECTATOR];
uint16_t carLedCount = 0, ugLedCount = 8, specLedCount = 5;
const CHSV offColor(0, 0, 0);
const uint8_t UG_BRIGHTNESS = 100;
uint8_t ledPowerPin = 4;
bool pageShowingLeds = false;
int ledPower = 0;   // the LED power switch pin's level
#define HIGH 1
#define LOW 0
inline void digitalWrite(uint8_t, int level) { ledPower = level; }
inline long random(long lo, long hi) { return lo >= hi ? lo : lo + rand() % (hi - lo); }
using std::max;
using std::min;
inline int min(int a, int b) { return a < b ? a : b; }
namespace pixeldrift {
void webSetUnderglowBrightness(uint8_t v) { config.underglow.brightness = v; }
}

#include "lamp_code.inc"

enum { LF_TURN, LF_HEAD, LF_SIDE, RF_SIDE, RF_HEAD, RF_TURN, RR_TURN, RR_BRAKE, RR_REVERSE, LR_BRAKE, LR_TURN, EXHAUST_1, NUM_LAMPS };
static const pixeldrift::Lamp LAMPS[NUM_LAMPS] = {
    {"LF_TURN", TURN_LEFT, pixeldrift::COL_OFF, pixeldrift::COL_TURN, pixeldrift::COL_OFF},
    {"LF_HEAD", HEADLIGHT, pixeldrift::COL_HEADLIGHT, pixeldrift::COL_HIGHBEAM, pixeldrift::COL_OFF},
    {"LF_SIDE", SIDELIGHT, pixeldrift::COL_SIDELIGHT, pixeldrift::COL_DRL, pixeldrift::COL_OFF},
    {"RF_SIDE", SIDELIGHT, pixeldrift::COL_SIDELIGHT, pixeldrift::COL_DRL, pixeldrift::COL_OFF},
    {"RF_HEAD", HEADLIGHT, pixeldrift::COL_HEADLIGHT, pixeldrift::COL_HIGHBEAM, pixeldrift::COL_OFF},
    {"RF_TURN", TURN_RIGHT, pixeldrift::COL_OFF, pixeldrift::COL_TURN, pixeldrift::COL_OFF},
    {"RR_TURN", TURN_RIGHT, pixeldrift::COL_OFF, pixeldrift::COL_TURN, pixeldrift::COL_OFF},
    {"RR_BRAKE", BRAKELIGHT, pixeldrift::COL_BRAKE_DIM, pixeldrift::COL_BRAKE, pixeldrift::COL_OFF},
    {"RR_REVERSE", REVERSELIGHT, pixeldrift::COL_OFF, pixeldrift::COL_REVERSE, pixeldrift::COL_OFF},
    {"LR_BRAKE", BRAKELIGHT, pixeldrift::COL_BRAKE_DIM, pixeldrift::COL_BRAKE, pixeldrift::COL_OFF},
    {"LR_TURN", TURN_LEFT, pixeldrift::COL_OFF, pixeldrift::COL_TURN, pixeldrift::COL_OFF},
    {"EXHAUST_1", EXHAUST, pixeldrift::COL_OFF, pixeldrift::COL_EXHAUST, pixeldrift::COL_OFF},
};

// config.json as main.cpp's factory defaults have it, for the settings these tests use
inline void drivingDefaults() {
    using namespace pixeldrift;
    configBegin(Terminal);
    for (int i = 0; i < NUM_LAMPS; i++) config.lamps[i] = LAMPS[i];
    config.lampCount = carLedCount = NUM_LAMPS;
    config.outputs[OUT_CAR_RGB].count = NUM_LAMPS;
    const struct { uint8_t slot; Hsv c; } colours[] = {
        {COL_HEADLIGHT, {171, 150, 150}}, {COL_HIGHBEAM, {171, 150, 255}}, {COL_SIDELIGHT, {171, 45, 128}},
        {COL_DRL, {32, 255, 128}}, {COL_REVERSE, {128, 0, 75}}, {COL_TURN, {64, 255, 145}},
        {COL_HAZARD_FRONT, {20, 255, 255}}, {COL_HAZARD_REAR, {20, 255, 80}}, {COL_BRAKE, {0, 255, 255}},
        {COL_BRAKE_DIM, {0, 255, 55}}, {COL_EXHAUST, {20, 255, 50}}, {COL_UNDERGLOW_1, {140, 255, 100}},
        {COL_SPEC_IDLE, {160, 255, 150}}, {COL_SPEC_THROTTLE, {96, 255, 150}}, {COL_SPEC_BRAKE, {0, 255, 150}}};
    for (auto& c : colours) config.colours[c.slot] = c.c;
    config.features.neons = config.features.spectator = config.features.hidHeadlights = true;
    config.features.hazardLamps = {true, false, true};
    Timings& t = config.timings;
    t.hazardIdleMs = 30000;
    t.hazardBlinkMs = 500;
    t.turnBlinkMs = 1000;
    t.lightsIdleOffMs = 60000;
    t.specFullPct = 80;
    t.specTurboPct = 95;
    t.specFlashMs = 60;
    config.rc.aux[1] = {AUX_FN_HIGH_BEAM, 2};
    config.rc.aux[2] = {AUX_FN_NONE, 2};
    config.rc.aux[3] = {AUX_FN_NONE, 2};
    config.rc.aux[4] = {AUX_FN_NONE, 2};
    config.underglow.noSwitch = UGFX_SOLID1;
}

// One pass of loop(), 3 ms after the last: the receiver, the car's state, then the lamps
inline void pass() {
    testMillis += 3;
    loopOnce();
    serviceSignalLamps();
}

// SBUS: hold the sticks for a while. 992 is centred and 192 / 1792 the ends; AUX1 (CH4) is the lights switch.
constexpr uint16_t MID = 992, LEFT = 192, RIGHT = 1792, BRAKE = 192, GO = 1792, SWITCH_OFF = 192, SWITCH_ON = 1792;
inline void drive(float seconds, uint16_t steering, uint16_t throttle, uint16_t lights) {
    for (int i = 0; i < seconds * 1000 / 3; i++) {
        if (i % 3 == 0) {
            gti::SbusData d = {};
            for (auto& c : d.ch) c = MID;
            d.ch[STEERING] = steering;
            d.ch[THROTTLE] = throttle;
            d.ch[AUX1] = lights;
            d.ch[AUX2] = SWITCH_OFF;
            Sbus_rx.feed(d);
        }
        pass();
    }
}

inline bool shows(int lamp, uint8_t slot) { return carleds[lamp] == CRGB(cfgColour(slot)); }

// Whether a lamp can be seen: lit, with the LED supply on
inline bool seen(int lamp) { return ledPower && bool(carleds[lamp]); }
