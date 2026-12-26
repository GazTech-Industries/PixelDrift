#include "battery.h"
#include "config.h"

#include <math.h>
#include <driver/gpio.h>
#include <soc/soc_caps.h>
#include <esp_sleep.h>

namespace pixeldrift {

namespace {

constexpr uint32_t SAMPLE_EVERY_MS   = 20;
constexpr uint8_t  READS_PER_SAMPLE  = 8;      // highest and lowest dropped, the other 6 averaged
constexpr uint16_t NO_BATTERY_MV     = 4500;   // below this the board must be on USB (the BEC needs 4.5 V)
constexpr uint32_t SETTLE_MS         = 2000;   // after a battery appears, before the cells are worked out
constexpr float    SHOW_TAU_MS       = 1000.0f;
constexpr float    REST_FALL_TAU_MS  = 8000.0f;
constexpr float    REST_RISE_TAU_MS  = 1000.0f;
constexpr uint32_t CUTOFF_AFTER_MS   = 10000;  // the cutoff reading under the line this long
constexpr uint16_t HYSTERESIS_MV_PER_CELL = 50;
constexpr uint16_t LOW_MV_PER_CELL   = 100;    // "low" this close to the cutoff
// Up to these it's a 2S, up to the next a 3S, else a 4S. Before it's corrected against a meter, the
// reading can be out by 0.38 V (the ADC's +/-50 mV) and 1.7% (the divider's 1% resistors), so a full
// 2S or 3S LiPo (8.4 / 12.6 V) can read 8.93 / 13.20 V: counted as one cell more, it would be cut off
// as flat. Any higher, and a nearly flat 3S or 4S would be taken for a full pack of one cell less.
constexpr uint16_t MAX_2S_MV         = 9000;
constexpr uint16_t MAX_3S_MV         = 13250;
constexpr uint16_t CELL_REDETECT_MV  = 150;    // over the most for that count by this: count again

uint8_t  sensePin = PIN_NONE;
float    dividerRatio = 1.0f;   // battery mV per pin mV
Print*   logOut = nullptr;

// Written in the loop, read by the web server's task for the status: each is a word or a byte, so
// a reading may be one sample old but never torn
volatile uint16_t showMv = 0;    // ~1 s smoothing, for the page and the calibration
volatile uint16_t restMv = 0;    // falls slowly, rises quickly: what the cutoff goes by
volatile uint16_t lastMv = 0;    // the last sample (6 reads averaged), for logs
volatile uint8_t  cellsNow = 0;  // in use (0 = not known yet)
volatile bool     cellsAuto = true;
volatile uint8_t  state = BATTERY_NONE;
volatile uint32_t lowSinceMs = 0;  // 0 = not under the line

float    showF = 0.0f, restF = 0.0f;
uint8_t  cellsDetected = 0;
uint32_t appearedMs = 0;
uint32_t lastSampleMs = 0;
bool     tripped = false;

// One sample at the pin, in mV: 8 calibrated reads, highest and lowest dropped
uint32_t samplePinMv() {
    uint32_t sum = 0, lo = UINT32_MAX, hi = 0;
    for (uint8_t i = 0; i < READS_PER_SAMPLE; i++) {
        const uint32_t mv = analogReadMilliVolts(sensePin);
        sum += mv;
        if (mv < lo) lo = mv;
        if (mv > hi) hi = mv;
    }
    return (sum - lo - hi + (READS_PER_SAMPLE - 2) / 2) / (READS_PER_SAMPLE - 2);
}

float smooth(float was, float now, float tauMs, uint32_t dtMs) {
    const float a = 1.0f - expf(-float(dtMs) / tauMs);
    return was + (now - was) * a;
}

uint8_t cellsFor(uint16_t mv) {
    static_assert(BATTERY_CELLS_MIN == 2 && BATTERY_CELLS_MAX == 4, "cellsFor() tells 2S, 3S and 4S apart");
    return mv <= MAX_2S_MV ? 2 : mv <= MAX_3S_MV ? 3 : 4;
}

const char* const STATE_NAMES[NUM_BATTERY_STATES] = { "none", "settling", "ok", "low", "cutting" };

}  // namespace

void batteryBegin(uint8_t pin, uint32_t topOhm, uint32_t bottomOhm, Print& log) {
    logOut = &log;
    sensePin = pin;
    dividerRatio = float(topOhm + bottomOhm) / float(bottomOhm);
    pinMode(pin, INPUT);              // no pull-up or pull-down: they'd shift the divider
    analogSetPinAttenuation(pin, ADC_11db);   // full range ~3.1 V at the pin (~23 V battery)
    log.printf("[battery] GPIO%u, divider x%.3f, cut-off %s at %u mV a cell\n", pin, dividerRatio,
               config.battery.cutoff ? "on" : "OFF", config.battery.cellCutoffMv);
}

bool batteryLoop(bool hold) {
    if (sensePin == PIN_NONE || tripped) {
        return false;
    }
    const uint32_t now = millis();
    const uint32_t dt = now - lastSampleMs;
    if (lastSampleMs != 0 && dt < SAMPLE_EVERY_MS) {
        return false;
    }
    lastSampleMs = now;

    const BatteryConfig& cfg = config.battery;
    const float mv = samplePinMv() * dividerRatio * cfg.cal / float(BATTERY_CAL_ONE);
    lastMv = uint16_t(mv);

    // No battery: the board is on USB power alone (or the battery was just unplugged)
    if (mv < NO_BATTERY_MV) {
        if (state != BATTERY_NONE && logOut) logOut->printf("[battery] no battery (%u mV): USB power\n", unsigned(mv));
        state = BATTERY_NONE;
        showMv = 0;
        restMv = 0;
        cellsDetected = 0;
        cellsNow = cfg.cells;
        cellsAuto = cfg.cells == 0;
        lowSinceMs = 0;
        return false;
    }
    if (state == BATTERY_NONE) {
        // Just connected (or power-up): start the readings from here rather than ramping up from 0
        showF = restF = mv;
        appearedMs = now;
        state = BATTERY_SETTLING;
    }
    else {
        showF = smooth(showF, mv, SHOW_TAU_MS, dt);
        restF = smooth(restF, mv, mv < restF ? REST_FALL_TAU_MS : REST_RISE_TAU_MS, dt);
    }
    showMv = uint16_t(showF + 0.5f);
    restMv = uint16_t(restF + 0.5f);

    if (state == BATTERY_SETTLING && now - appearedMs < SETTLE_MS) {
        return false;
    }

    // The cells: battery.cells if it's set, else from the voltage once it has settled. Counted
    // again (upwards only) if the pack reads well over full for that count, e.g. if it was
    // connected while something pulled it down.
    if (cfg.cells != 0) {
        cellsNow = cfg.cells;
        cellsAuto = false;
    }
    else {
        const uint8_t n = cellsFor(restMv);
        if (cellsDetected == 0 || (n > cellsDetected && cellsFor(restMv - CELL_REDETECT_MV) > cellsDetected)) {
            if (n != cellsDetected && logOut) logOut->printf("[battery] %u mV: %uS\n", unsigned(restMv), n);
            cellsDetected = n;
        }
        cellsNow = cellsDetected;
        cellsAuto = true;
    }

    const uint32_t cutoffMv = uint32_t(cellsNow) * cfg.cellCutoffMv;
    const uint32_t clearMv = cutoffMv + uint32_t(cellsNow) * HYSTERESIS_MV_PER_CELL;
    if (restMv < cutoffMv) {
        if (lowSinceMs == 0) {
            lowSinceMs = now != 0 ? now : UINT32_MAX;   // never 0 while counting, and never after `now`
            if (logOut) logOut->printf("[battery] %u mV, under the %lu mV cut-off: %s\n", unsigned(restMv),
                                       (unsigned long)cutoffMv,
                                       cfg.cutoff ? "lights off in 10 s unless it recovers" : "cut-off is switched off");
        }
    }
    else if (restMv >= clearMv && lowSinceMs != 0) {
        lowSinceMs = 0;
        if (logOut) logOut->printf("[battery] back to %u mV\n", unsigned(restMv));
    }

    if (lowSinceMs != 0 && !cfg.cutoff) {
        lowSinceMs = now != 0 ? now : UINT32_MAX;   // switched off: the full 10 s start when it's switched on
    }

    if (lowSinceMs != 0) {
        state = BATTERY_CUTTING;
    }
    else if (restMv < cutoffMv + uint32_t(cellsNow) * LOW_MV_PER_CELL) {
        state = BATTERY_LOW;
    }
    else {
        state = BATTERY_OK;
    }

    if (lowSinceMs != 0 && cfg.cutoff && !hold && now - lowSinceMs >= CUTOFF_AFTER_MS) {
        tripped = true;
        if (logOut) logOut->printf("[battery] CUT-OFF: %u mV for 10 s on %uS (under %lu mV)\n", unsigned(restMv),
                                   cellsNow, (unsigned long)cutoffMv);
        return true;
    }
    return false;
}

uint16_t batteryMv() {
    return state == BATTERY_NONE ? 0 : showMv;
}

void batteryStatus(JsonObject out) {
    const uint8_t s = state;
    const uint8_t cells = cellsNow;
    out["state"] = STATE_NAMES[s < NUM_BATTERY_STATES ? s : BATTERY_NONE];
    out["mv"] = s == BATTERY_NONE ? 0 : showMv;
    out["restMv"] = s == BATTERY_NONE ? 0 : restMv;
    out["cells"] = (s == BATTERY_NONE || s == BATTERY_SETTLING) && cellsAuto ? 0 : cells;
    out["auto"] = bool(cellsAuto);
    out["cutoffMv"] = uint32_t(cells) * config.battery.cellCutoffMv;
    out["cutoff"] = config.battery.cutoff;
    const uint32_t since = lowSinceMs;
    if (s == BATTERY_CUTTING && since != 0) {
        const uint32_t gone = millis() - since;
        out["cutInS"] = gone < CUTOFF_AFTER_MS ? (CUTOFF_AFTER_MS - gone + 999) / 1000 : 0;
    }
}

void batterySleepForever(const uint8_t* pins, uint8_t count) {
    for (uint8_t i = 0; i < count; i++) {
        const gpio_num_t pin = gpio_num_t(pins[i]);
        if (pins[i] == PIN_NONE || !GPIO_IS_VALID_OUTPUT_GPIO(pin)) continue;
        // Level first, then output: setting the direction also takes the pin back from the RMT
        gpio_set_level(pin, 0);
        gpio_set_direction(pin, GPIO_MODE_OUTPUT);
        gpio_set_pull_mode(pin, GPIO_PULLDOWN_ONLY);
        gpio_hold_en(pin);
    }
    #if !SOC_GPIO_SUPPORT_HOLD_SINGLE_IO_IN_DSLP
    gpio_deep_sleep_hold_en();   // pins that aren't RTC pins (e.g. GPIO48) keep their hold too
    #endif
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
    if (logOut) logOut->println("[battery] deep sleep: switch off and charge the battery, then switch on again");
    if (logOut) logOut->flush();
    delay(20);
    esp_deep_sleep_start();
}

}  // namespace pixeldrift
