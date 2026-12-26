// Random drives with random settings on SBUS, Sanwa and PWM: the rules the lights must always keep. Each
// is driven twice from the same start, the second with millis() wrapping round 20 s in, and must match.
#include "driving.h"
#include <sys/wait.h>
#include <unistd.h>

enum Rule { REVERSE_ORDER, HAZARDS, BRAKE_LAMPS, ONE_SIDE, REVERSE_LAMPS, LOST_IS_IDLE, NO_TURN, DARK, POWERED, NUM_RULES };
static const char* const RULES[NUM_RULES] = {
    "reversing only after brake, release, back", "hazards only when idle with the lights on", "brake lamps match braking",
    "turn signals only on the side being turned to", "reverse lamps match reversing", "signal lost is stopped and straight",
    "turn signals off means never turning", "underglow and spectator bar dark with the lights off", "LED power on with the lights"};

struct Result {
    uint64_t hash = 1469598103934665603ull;
    long broken[NUM_RULES] = {};
    long braked = 0, reversed = 0, turned = 0, hazards = 0;   // so a drive that did nothing shows up
    void add(uint64_t v) { hash = (hash ^ v) * 1099511628211ull; }
};

static uint16_t serialUnits(uint16_t us) { return 192 + (us - 1000) * 1600L / 1000; }

static Result randomDrive(uint32_t startMs, unsigned seed) {
    using namespace pixeldrift;
    Result r;
    drivingDefaults();
    testMillis = startMs;
    srand(seed);
    config.rc.protocol = seed % 3 == 0 ? RC_PROTO_PWM : seed % 3 == 1 ? RC_PROTO_SBUS : RC_PROTO_SANWA;
    for (auto& a : config.rc.aux) a = {uint8_t(rand() % 6), uint8_t(2 + rand() % 8)};
    config.features.hazards = rand() % 4;
    config.features.turnSignals = rand() % 4;
    config.features.neons = rand() % 2;
    config.features.hazardLamps = {bool(rand() % 2), bool(rand() % 2), bool(rand() % 2)};
    config.timings.hazardIdleMs = 1000 + rand() % 5000;
    config.timings.hazardBlinkMs = 50 + rand() % 600;
    config.timings.turnBlinkMs = 50 + rand() % 1000;
    config.timings.lightsIdleOffMs = rand() % 4 ? 2000 + rand() % 9000 : 0;
    config.timings.turboTrigger = 3 + rand() % 98;
    boot();
    hazardIdleStartMs = lightsIdleStartMs = testMillis;

    uint16_t throttle = 1500, steering = 1500, auxA = 1500, auxB = 1500;
    bool signal = true, pushed = false, released = false, hazardsWere = false;
    uint8_t throttleWas = IDLING, steeringWas = NOT_TURNING;
    int hold = 100;   // at rest while the centre is learned
    for (long i = 0; i < 40000; i++) {
        if (hold-- <= 0) {   // move the sticks and switches
            hold = rand() % (rand() % 10 ? 120 : 900);
            signal = rand() % 12;
            const int kind = rand() % 5;
            throttle = kind < 2 ? 1500 : kind == 2 ? 1470 + rand() % 60 : 1000 + rand() % 1001;
            steering = rand() % 2 ? 1500 : 1000 + rand() % 1001;
            if (rand() % 4 == 0) {
                auxA = 1000 + rand() % 1001;
                auxB = 1000 + rand() % 1001;
            }
        }
        if (signal && i % 3 == 0) {
            if (rcProtocol == RC_PROTO_PWM) {
                Pwm_rx.pulse(0, throttle);
                Pwm_rx.pulse(1, steering);
                Pwm_rx.pulse(2, auxA);
                Pwm_rx.pulse(3, auxB);
            } else if (rcProtocol == RC_PROTO_SBUS) {
                gti::SbusData d = {};
                for (auto& c : d.ch) c = MID;
                d.ch[STEERING] = serialUnits(steering);
                d.ch[THROTTLE] = serialUnits(throttle);
                d.ch[AUX1] = d.ch[AUX3] = serialUnits(auxA);
                d.ch[AUX2] = serialUnits(auxB);
                Sbus_rx.feed(d);
            } else {
                gti::SslData d = {};
                d.ch[STEERING] = serialUnits(steering);
                d.ch[THROTTLE] = serialUnits(throttle);
                d.ch[AUX1] = serialUnits(auxA);
                Ssl_rx.feed(d);
            }
        }
        pass();

        const bool lights = mainLightsOn();
        const CarStates t = carState[THROTTLE], s = carState[STEERING];
        if (t == DRIVING || t == TURBO) pushed = released = false;
        else if (t == IDLING) released = pushed;
        else {
            r.broken[REVERSE_ORDER] += (t == REVERSING) != released;
            pushed = true;
        }
        const HazardLamps& flash = config.features.hazardLamps;
        const bool hazardTurn = hazardsActive && flash.turnSignals;
        r.broken[HAZARDS] += hazardsActive && (t != IDLING || !lights || !config.features.hazards);
        r.broken[BRAKE_LAMPS] += shows(LR_BRAKE, COL_BRAKE) != (lights && t == BRAKING);
        r.broken[ONE_SIDE] += !hazardTurn && ((carleds[LF_TURN] && s != TURNING_LEFT) || (carleds[RF_TURN] && s != TURNING_RIGHT));
        r.broken[REVERSE_LAMPS] += !(hazardsActive && flash.reverse) && bool(carleds[RR_REVERSE]) != (lights && t == REVERSING);
        r.broken[LOST_IS_IDLE] += rcSignalLost && (t != IDLING || s != NOT_TURNING);
        r.broken[NO_TURN] += !config.features.turnSignals && s != NOT_TURNING;
        bool extras = false;
        for (int u = 0; u < ugLedCount; u++) extras |= bool(ugleds[u]);
        for (int u = 0; u < specLedCount; u++) extras |= bool(specleds[u]);
        r.broken[DARK] += !lights && extras;
        r.broken[POWERED] += lights && !ledPower;

        r.braked += t == BRAKING && throttleWas != BRAKING;
        r.reversed += t == REVERSING && throttleWas != REVERSING;
        r.turned += s != NOT_TURNING && steeringWas == NOT_TURNING;
        r.hazards += hazardsActive && !hazardsWere;
        throttleWas = t;
        steeringWas = s;
        hazardsWere = hazardsActive;
        for (int l = 0; l < NUM_LAMPS; l++) {
            if (l != EXHAUST_1) r.add(carleds[l].r | carleds[l].g << 8 | carleds[l].b << 16);   // the exhaust is random
        }
        r.add(t | s << 4 | lights << 8 | hazardsActive << 9 | ledPower << 10);
    }
    return r;
}

// In a process of its own, as main.cpp's state can't be reset
static Result inChild(uint32_t startMs, unsigned seed) {
    Result r;
    int p[2];
    if (pipe(p)) exit(2);
    if (fork() == 0) {
        r = randomDrive(startMs, seed);
        _exit(write(p[1], &r, sizeof r) != sizeof r);
    }
    close(p[1]);
    if (read(p[0], &r, sizeof r) != sizeof r) exit(2);
    close(p[0]);
    wait(nullptr);
    return r;
}

int main() {
    const int DRIVES = 60;
    Result all;
    int wrapDiffers = 0;
    for (int seed = 0; seed < DRIVES; seed++) {
        const Result a = inChild(100000, seed), b = inChild(0u - 20000u, seed);
        wrapDiffers += a.hash != b.hash;
        for (int i = 0; i < NUM_RULES; i++) all.broken[i] += a.broken[i] + b.broken[i];
        all.braked += a.braked;
        all.reversed += a.reversed;
        all.turned += a.turned;
        all.hazards += a.hazards;
    }
    printf("%d drives of 2 minutes: braked %ld, reversed %ld, turned %ld, hazards %ld times\n", DRIVES, all.braked,
           all.reversed, all.turned, all.hazards);
    for (int i = 0; i < NUM_RULES; i++) {
        printf("%s  %s\n", all.broken[i] ? "FAIL" : "ok  ", RULES[i]);
        failures += all.broken[i] != 0;
    }
    printf("%s  the same when millis() wraps round\n", wrapDiffers ? "FAIL" : "ok  ");
    failures += wrapDiffers != 0;
    failures += !all.braked || !all.reversed || !all.turned || !all.hazards;
    return done();
}
