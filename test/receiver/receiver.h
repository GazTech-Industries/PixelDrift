#pragma once
// The receiver code under test, with a clock and helpers to feed it (see run.py). A test for the
// two-wire PixelDrift PCB defines PWM_TWO_WIRES before including this.
#include <Arduino.h>
#include <initializer_list>

uint32_t testMillis = 1000;
HardwareSerial Serial;
HardwareSerial& Terminal = Serial;
HardwareSerial& RX_BUS = Serial;

#include "../../src/config.cpp"
#if __has_include("../../src/boot_info.cpp")   // the saved centre (v1.22.0)
#include "../../src/boot_info.cpp"
#define SAVED_CENTRE 1
#endif

#if defined(PWM_TWO_WIRES)
static const uint8_t RC_INPUT_PINS[] = {44, 1};
static const char* const RC_INPUT_PIN_LABELS[] = {"PWM1", "PWM2"};
#else
static const uint8_t RC_INPUT_PINS[] = {5, 6, 7, 44};
#endif
const uint8_t BUILD_RC_PROTOCOL = pixeldrift::RC_PROTO_SBUS;
const uint8_t NUM_RC_CHANNELS = 8;

// main.cpp's functions that the receiver code calls or config.cpp needs
namespace pixeldrift {
bool webPreviewLights() { return false; }
bool ledRmtAvailable() { return true; }
void configBuildDefaults(Config& cfg) {
    cfg = Config();
    cfg.rc.protocol = RC_PROTO_SBUS;
    cfg.rc.channels = MAX_RC_CHANNELS;
    cfg.rc.throttleDeadband = cfg.rc.steeringDeadband = 2;
    for (uint8_t i = 0; i < MAX_RC_CHANNELS; i++) {
        cfg.rc.low[i] = RC_CAL_DEFAULT_LOW;
        cfg.rc.high[i] = RC_CAL_DEFAULT_HIGH;
    }
    for (uint8_t i = 0; i < RC_PWM_INPUTS; i++) {
        cfg.rc.pwmLow[i] = RC_PWM_DEFAULT_LOW;
        cfg.rc.pwmHigh[i] = RC_PWM_DEFAULT_HIGH;
    }
#if SAVED_CENTRE
    cfg.rc.learnCentre = true;
#endif
    cfg.rc.aux[0] = {AUX_FN_LIGHTS, 2};
    cfg.features.turnSignals = cfg.features.hazards = true;
    cfg.timings.turboTrigger = 50;
    cfg.timings.hazardIdleMs = 5000;
}
}  // namespace pixeldrift

#include "receiver_code.inc"

using pixeldrift::config;

// Power-up, as setup() does it. Set up config first.
inline void boot() {
    for (auto& n : serialNeutral) n = SerialNeutral();
    for (auto& c : pwmCh) c = PwmChannel();
    Pwm_rx = gti::PwmRx();
    rcLink = SerialRcLink();
    rcSignalLost = true;
    rcEverGood = false;
    steeringAngle = throttlePercent = 0;
#if SAVED_CENTRE
    pixeldrift::bootInfoBegin(Terminal);
#endif
    configValidate(config);
    rcProtocol = config.rc.protocol;
    rcChannels = config.rc.channels;
    if (rcIsSerial()) {
        SerialRC_init();
#if SAVED_CENTRE
        SerialRC_startNeutral();
#endif
        SerialRC_checkRangesChanged();
    } else {
        PwmRC_init();
#if SAVED_CENTRE
        PwmRC_startNeutral();
#endif
        PwmRC_checkRangesChanged();
    }
}

// One pass of loop()
inline void loopOnce() {
    updateRCValues();
    updateCarStates();
}

// A settings change from the page, as web.cpp and loop() apply it
inline void pageChange(const char* json) {
    JsonDocument doc;
    deserializeJson(doc, json);
    configFromJson(config, doc.as<JsonVariantConst>());
    configValidate(config);
    SerialRC_SetChannelLimts();
    if (rcIsSerial()) SerialRC_checkRangesChanged();
    else PwmRC_checkRangesChanged();
}

// SBUS frames 9 ms apart. Channels not given stay at 992, the centre.
inline void sbus(int frames, std::initializer_list<uint16_t> ch, bool lost = false, bool failsafe = false) {
    for (int f = 0; f < frames; f++) {
        gti::SbusData d = {};
        for (auto& c : d.ch) c = 992;
        int i = 0;
        for (uint16_t v : ch) d.ch[i++] = v;
        d.lost_frame = lost;
        d.failsafe = failsafe;
        Sbus_rx.feed(d);
        testMillis += 9;
        loopOnce();
    }
}

// Sanwa SSL frames
inline void sanwa(int frames, uint16_t steer, uint16_t throttle, uint16_t ch3 = 1500, uint16_t ch4 = 1000) {
    for (int f = 0; f < frames; f++) {
        gti::SslData d = {};
        d.ch[0] = steer;
        d.ch[1] = throttle;
        d.ch[2] = ch3;
        d.ch[3] = ch4;
        Ssl_rx.feed(d);
        testMillis += 5;
        loopOnce();
    }
}

// PWM pulses 20 ms apart, in us; 0 = nothing on that wire
inline void pwm(int pulses, uint16_t throttle, uint16_t steering, uint16_t aux1 = 0, uint16_t aux2 = 0) {
    for (int p = 0; p < pulses; p++) {
        const uint16_t us[] = {throttle, steering, aux1, aux2};
        for (uint8_t i = 0; i < NUM_PWM_WIRES; i++) {
            if (us[i]) Pwm_rx.pulse(i, us[i]);
        }
        testMillis += 20;
        loopOnce();
    }
}

inline int failures = 0;
#define CHECK(what, cond)                                                                                   \
    do {                                                                                                    \
        const bool ok = (cond);                                                                             \
        if (!ok) failures++;                                                                                \
        printf("%s  %s  [throttle %d %% %s, steering %.0f deg %s]\n", ok ? "ok  " : "FAIL", what,            \
               throttlePercent, carStateName(carState[THROTTLE]), steeringAngle, carStateName(carState[STEERING])); \
    } while (0)
inline int done() {
    printf(failures ? "%d failed\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}
