// PC tests for the battery monitor and low-voltage cutoff. See run.py.
#include "Arduino.h"
#include "../../src/battery.cpp"   // whole, so the test can start each case from power-up

#include <functional>
#include <vector>

namespace pixeldrift { Config config; }
using namespace pixeldrift;

static double volts, adcOffMv, dividerGain;   // the battery, and how far out the reading is
static Print logText;
static int failed = 0;

static uint32_t readPin() {
    const double mv = volts * dividerGain * 1000 * 15 / 115 + adcOffMv;
    return mv < 0 ? 0 : uint32_t(mv + 0.5);
}

static void powerUp(uint32_t atMs) {
    state = BATTERY_NONE;
    showMv = restMv = lastMv = 0;
    showF = restF = 0;
    cellsNow = cellsDetected = 0;
    lowSinceMs = lastSampleMs = appearedMs = 0;
    tripped = false;
    testMs = atMs;
    testPinMv = readPin;
    adcOffMv = 0;
    dividerGain = 1;
    logText.text.clear();
    config.battery = {true, 0, 3400, BATTERY_CAL_ONE};
    batteryBegin(9, 100000, 15000, logText);
}

struct Result { long underMs = -1, cutMs = -1; };   // from the start of the run; -1 = never

// Runs the loop every `stepMs` with the battery at v(ms), until the cutoff or `forMs`
static Result run(uint32_t forMs, uint32_t stepMs, const std::function<double(uint32_t)>& v) {
    Result r;
    const uint32_t start = testMs;
    for (uint32_t t; (t = testMs - start) < forMs; testMs += stepMs) {
        volts = v(t);
        const bool cut = batteryLoop(false);
        if (r.underMs < 0 && lowSinceMs != 0) r.underMs = t;
        if (cut) {
            r.cutMs = t;
            break;
        }
    }
    return r;
}

static void check(const char* what, bool ok, const std::string& detail = "") {
    printf("  %s  %s%s\n", ok ? "ok  " : "FAIL", what, detail.empty() ? "" : (" (" + detail + ")").c_str());
    failed += !ok;
}

int main() {
    // The cutoff waits 10 s, whatever the clock says when the pack goes under
    int early = 0, late = 0;
    std::vector<uint32_t> starts;
    for (uint32_t i = 0; i < 100; i++) starts.push_back(1000 + i * 7);
    for (uint32_t i = 0; i < 40; i++) starts.push_back(uint32_t(0) - 15460 + i);   // the clock wraps around 0
    for (uint32_t at : starts) {
        powerUp(at);
        const Result r = run(60000, 1, [](uint32_t t) { return t < 5000 ? 7.6 : 6.5; });
        const long wait = r.cutMs - r.underMs;
        early += r.cutMs < 0 || wait < 9990;
        late += wait > 10050;
    }
    check("lights stay on for 10 s once the pack is under the cut-off", early == 0,
          std::to_string(early) + " of " + std::to_string(starts.size()) + " went early");
    check("and go off then", late == 0);

    powerUp(1000);
    config.battery.cutoff = false;
    check("cut-off switched off: lights stay on", run(60000, 5, [](uint32_t) { return 6.6; }).cutMs < 0);
    config.battery.cutoff = true;
    const long wait = run(60000, 5, [](uint32_t) { return 6.6; }).cutMs;
    check("switched on while the pack is low: 10 s first", wait > 9900, std::to_string(wait) + " ms");

    // Cells. The reading can be out by the ADC's +/-50 mV (ESP32-S3 datasheet, table 5-6) and the 1% resistors
    for (int cells = 2; cells <= 4; cells++) {
        int wrong = 0;
        for (double offMv = -50; offMv <= 50; offMv += 5) {
            for (double gain : {1 - 0.0174, 1.0, 1 + 0.0174}) {
                powerUp(1000);
                adcOffMv = offMv;
                dividerGain = gain;
                const Result r = run(30000, 5, [&](uint32_t) { return cells * 4.2; });
                wrong += cellsNow != cells || r.cutMs >= 0;
            }
        }
        check(("a full " + std::to_string(cells) + "S LiPo is counted right, however far out the reading").c_str(),
              wrong == 0, std::to_string(wrong) + " of 63 wrong");
    }
    int wrong = 0;
    for (int cells = 2; cells <= 4; cells++) {
        for (double cell = 3.35; cell <= 4.351; cell += 0.05) {
            powerUp(1000);
            run(3000, 5, [&](uint32_t) { return cells * cell; });
            wrong += cellsNow != cells;
        }
    }
    check("2S to 4S from 3.35 to 4.35 V a cell, reading right", wrong == 0, std::to_string(wrong) + " wrong");

    // The rest of what it promises
    powerUp(1000);
    check("a 5 s dip to 3.2 V a cell doesn't cut off",
          run(60000, 5, [](uint32_t t) { return t > 5000 && t < 10000 ? 6.4 : 7.4; }).cutMs < 0);
    powerUp(1000);
    check("USB power alone doesn't cut off", run(60000, 5, [](uint32_t) { return 0.1; }).cutMs < 0);

    printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed != 0;
}
