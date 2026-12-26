#include "config.h"
#include "led_rmt.h"   // ledRmtAvailable()

#include <LittleFS.h>
#include <ctype.h>     // toupper
#include <string.h>    // strstr
#include <strings.h>   // strcasecmp

namespace pixeldrift {

Config config;

namespace {

const char* const CONFIG_PATH     = "/config.json";
const char* const CONFIG_TMP_PATH = "/config.tmp";
const char* const CONFIG_BAD_PATH = "/config.bad.json";
const char* const PROFILE_TMP_PATH = "/profile.tmp";
const char* const RECENT_PATH      = "/recent.json";   // profile names, most recently used first

bool fsMounted = false;
Print* logOut = &Serial;
BoardPins boardPins;   // usable stays nullptr until main.cpp calls configSetBoardPins()

// JSON names. Index = enum value, so keep these in the same order as config.h.
const char* const COLOUR_NAMES[NUM_COLOUR_SLOTS] = {
    "off", "headlight", "highbeam", "sidelight", "drl", "reverse", "turn", "fog",
    "hazardFront", "hazardRear", "brake", "brakeDim", "exhaust",
    "underglow1", "underglow2", "underglowManual",
    "specIdle", "specThrottle", "specBrake"
};
const char* const KIND_NAMES[NUM_LAMP_KINDS] = {
    "HEADLIGHT", "SIDELIGHT", "BRAKELIGHT", "REVERSELIGHT",
    "TURN_LEFT", "TURN_RIGHT", "EXHAUST", "FOGLIGHT", "OTHER", "STATUS"
};
const char* const OUTPUT_NAMES[NUM_LED_OUTPUTS] = { "carRgb", "underglow", "carRgbw", "spectator" };
const char* const PROTO_NAMES[NUM_RC_PROTOCOLS] = { "SBUS", "SANWA", "PWM", "IBUS" };
const char* const PWM_WIRE2_NAMES[NUM_PWM_WIRE2] = { "steering", "aux1" };
const char* const LED_DRIVER_NAMES[NUM_LED_DRIVERS] = { "PixelDrift", "FastLED" };
const char* const AUX_FN_NAMES[NUM_AUX_FUNCTIONS] = { "none", "lights", "highBeam", "underglow", "underglowHue", "spectator" };
const char* const UG_FX_NAMES[NUM_UG_FX] = {
    "off", "solid1", "solid2", "knob", "dimmer", "comet", "rainbow", "rainbowWave", "fade2", "cycle"
};

// Name -> enum value. Unknown names leave `current` unchanged.
uint8_t lookup(const char* const* names, uint8_t count, JsonVariantConst v, uint8_t current) {
    const char* s = v.as<const char*>();
    if (s == nullptr) return current;
    for (uint8_t i = 0; i < count; i++) {
        if (strcmp(s, names[i]) == 0) return i;
    }
    return current;
}

template <typename T>
void readNum(JsonVariantConst v, T& out) {
    if (v.is<T>()) out = v.as<T>();
}

// Copies as much of `in` as fits, in whole characters. Accents, Japanese and emoji take 2 to 4 bytes each, and
// one cut in the middle reaches the page as a "?", so a profile's name there wouldn't match its file any more.
void copyText(char* out, const char* in, size_t len) {
    strlcpy(out, in, len);
    const size_t n = strlen(out);
    size_t last = n;   // where the last character starts
    while (last > 0 && (uint8_t(out[last - 1]) & 0xC0) == 0x80) last--;
    if (last == 0) return;
    last--;
    const uint8_t lead = out[last];
    const size_t size = lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : lead >= 0xC0 ? 2 : 1;
    if (n - last < size) out[last] = '\0';
}

void readStr(JsonVariantConst v, char* out, size_t len) {
    const char* s = v.as<const char*>();
    if (s == nullptr) return;
    copyText(out, s, len);
}

void hsvToJson(const Hsv& c, JsonArray arr) {
    arr.add(c.h);
    arr.add(c.s);
    arr.add(c.v);
}

void hsvFromJson(JsonVariantConst v, Hsv& c) {
    JsonArrayConst a = v.as<JsonArrayConst>();
    if (a.isNull() || a.size() != 3) return;
    c.h = a[0] | c.h;
    c.s = a[1] | c.s;
    c.v = a[2] | c.v;
}

template <typename T>
T clampTo(T v, T lo, T hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

// Writes `doc` to `path`, by way of `tmpPath`. The old file is only replaced once the new one is known to be
// whole, and in one step (LittleFS's rename), so a failed write or a power cut leaves the old file or the new
// one, never neither. False, with the old file untouched, if it couldn't be written.
bool writeJsonFile(const JsonDocument& doc, const char* tmpPath, const char* path) {
    if (doc.overflowed()) return false;   // memory ran out while it was built, so some settings are missing
    const size_t want = measureJson(doc);
    File f = LittleFS.open(tmpPath, "w");
    if (!f) return false;
    const size_t written = serializeJson(doc, f);
    f.close();
    // Writes are buffered, so one that fails as the file closes only shows in the size of the file
    f = LittleFS.open(tmpPath, "r");
    const bool whole = f && written == want && f.size() == want;
    if (f) f.close();
    if (whole && LittleFS.rename(tmpPath, path)) return true;
    LittleFS.remove(tmpPath);
    return false;
}

// Why a pin can't be used for LEDs on this board, or nullptr if it can.
const char* pinProblem(const Config& cfg, uint8_t pin) {
    if (pin == PIN_NONE) return "isn't set";
    if (cfg.rc.protocol == RC_PROTO_PWM) {
        for (uint8_t i = 0; i < boardPins.pwmInputCount; i++) {
            if (boardPins.pwmInputs[i] == pin) return "is a PWM receiver input";
        }
    }
    for (uint8_t i = 0; i < boardPins.usableCount; i++) {
        if (boardPins.usable[i] == pin) return nullptr;
    }
    return "isn't one this board can use";
}

// See BoardPins in config.h. Fixes cfg in place and logs each change.
void fixLedPins(Config& cfg) {
    if (boardPins.usable == nullptr) return;   // board not known (host tests)

    uint8_t taken[1 + NUM_LED_OUTPUTS];
    uint8_t takenCount = 0;
    auto isFree = [&](uint8_t pin) {
        if (pinProblem(cfg, pin) != nullptr) return false;
        for (uint8_t i = 0; i < takenCount; i++) {
            if (taken[i] == pin) return false;
        }
        return true;
    };
    auto claim = [&](uint8_t& pin, uint8_t buildDefault, const char* what) {
        if (isFree(pin)) {
            taken[takenCount++] = pin;
            return;
        }
        char was[24], now[24];
        pinName(pin, was, sizeof was);
        const char* why = pinProblem(cfg, pin);
        if (why == nullptr) why = "is already in use";
        pin = isFree(buildDefault) ? buildDefault : PIN_NONE;
        if (pin != PIN_NONE) taken[takenCount++] = pin;
        pinName(pin, now, sizeof now);
        logOut->printf("[config] %s: pin %s %s, using %s\n", what, was, why, now);
    };

    if (!boardPins.hasLedPower) {
        if (cfg.ledPowerPin != PIN_NONE) {
            char was[24];
            pinName(cfg.ledPowerPin, was, sizeof was);
            logOut->printf("[config] LED power: this board has no LED power switch, so not using pin %s\n", was);
            cfg.ledPowerPin = PIN_NONE;
        }
    } else {
        claim(cfg.ledPowerPin, boardPins.defaultPowerPin, "LED power");
    }
    for (uint8_t i = 0; i < NUM_LED_OUTPUTS; i++) {
        if (cfg.outputs[i].count == 0) continue;   // not in use, so it doesn't need a pin
        if (cfg.outputs[i].pin == PIN_NONE) continue;   // Unassigned on the Setup page: stays off, takes no pin
        claim(cfg.outputs[i].pin, boardPins.defaultOutputPin[i], OUTPUT_NAMES[i]);
    }
}

}  // namespace

void configSetBoardPins(const BoardPins& pins) {
    boardPins = pins;
}

void pinName(uint8_t pin, char* buf, size_t len) {
    if (pin == PIN_NONE) {
        snprintf(buf, len, "unassigned");
        return;
    }
    for (uint8_t i = 0; i < boardPins.usableCount; i++) {
        const char* label = boardPins.labels ? boardPins.labels[i] : nullptr;
        if (boardPins.usable[i] == pin && label != nullptr && label[0] != '\0') {
            snprintf(buf, len, "%s (GPIO%u)", label, pin);
            return;
        }
    }
    snprintf(buf, len, "GPIO%u", pin);
}

const char* ledOutputName(uint8_t id) {
    return id < NUM_LED_OUTPUTS ? OUTPUT_NAMES[id] : "?";
}

const char* colourSlotName(uint8_t slot) {
    return slot < NUM_COLOUR_SLOTS ? COLOUR_NAMES[slot] : "?";
}

bool lampAtRear(const Lamp& lamp) {
    if (lamp.y != LAMP_NOT_PLACED) {
        return lamp.y >= LAMP_POS_MAX / 2;   // placed on the car view: the back half
    }
    char n[LAMP_NAME_LEN];
    size_t len = 0;
    for (; len < LAMP_NAME_LEN - 1 && lamp.name[len]; len++) {
        n[len] = (char)toupper((unsigned char)lamp.name[len]);
    }
    n[len] = 0;
    const auto letter = [](char c) { return c >= 'A' && c <= 'Z'; };
    // LF_ / RF_ / LR_ / RR_ (or just L_ / R_, which only gives the side) at the start
    if ((n[0] == 'L' || n[0] == 'R') && (n[1] == 'F' || n[1] == 'R') && !letter(n[2])) {
        return n[1] == 'R';
    }
    if (strstr(n, "FRONT")) return false;
    if (strstr(n, "REAR") || strstr(n, "BACK")) return true;
    return lamp.kind == KIND_BRAKELIGHT || lamp.kind == KIND_REVERSELIGHT;
}

bool lampFlashesWithHazards(const Config& cfg, const Lamp& lamp) {
    const HazardLamps& on = cfg.features.hazardLamps;
    switch (lamp.kind) {
        case KIND_SIDELIGHT:    return on.sidelights;
        case KIND_TURN_LEFT:
        case KIND_TURN_RIGHT:   return on.turnSignals;
        case KIND_REVERSELIGHT: return on.reverse;
        default:                return false;
    }
}

const char* lampKindName(uint8_t kind) {
    return kind < NUM_LAMP_KINDS ? KIND_NAMES[kind] : "?";
}

const char* auxFunctionName(uint8_t fn) {
    return fn < NUM_AUX_FUNCTIONS ? AUX_FN_NAMES[fn] : "?";
}

uint8_t colourSlotFromName(const char* name) {
    if (name == nullptr) return NUM_COLOUR_SLOTS;
    for (uint8_t i = 0; i < NUM_COLOUR_SLOTS; i++) {
        if (strcmp(name, COLOUR_NAMES[i]) == 0) return i;
    }
    return NUM_COLOUR_SLOTS;
}

uint8_t outputFromName(const char* name) {
    if (name == nullptr) return NUM_LED_OUTPUTS;
    for (uint8_t i = 0; i < NUM_LED_OUTPUTS; i++) {
        if (strcmp(name, OUTPUT_NAMES[i]) == 0) return i;
    }
    return NUM_LED_OUTPUTS;
}

const char* rcProtocolName(uint8_t protocol) {
    return protocol < NUM_RC_PROTOCOLS ? PROTO_NAMES[protocol] : "?";
}

const char* ledDriverName(uint8_t driver) {
    return driver < NUM_LED_DRIVERS ? LED_DRIVER_NAMES[driver] : "?";
}

const char* underglowFxName(uint8_t fx) {
    return fx < NUM_UG_FX ? UG_FX_NAMES[fx] : "?";
}

uint8_t underglowFxFromName(const char* name) {
    if (name == nullptr) return NUM_UG_FX;
    for (uint8_t i = 0; i < NUM_UG_FX; i++) {
        if (strcmp(name, UG_FX_NAMES[i]) == 0) return i;
    }
    return NUM_UG_FX;
}

void configDescribe(JsonObject out) {
    JsonArray pins = out["pins"].to<JsonArray>();
    for (uint8_t i = 0; i < boardPins.usableCount; i++) {
        const uint8_t gpio = boardPins.usable[i];
        JsonObject p = pins.add<JsonObject>();
        p["gpio"] = gpio;
        const char* label = boardPins.labels ? boardPins.labels[i] : nullptr;
        if (label != nullptr && label[0] != '\0') p["label"] = label;
    }
    // A PWM receiver's inputs: throttle (CH2), steering (CH1), aux 1 (CH3), aux 2 (CH4), and their names
    // on the board. Not LED pins while the receiver is PWM.
    JsonArray pwm = out["pwmPins"].to<JsonArray>();
    JsonArray pwmNames = out["pwmPinNames"].to<JsonArray>();
    for (uint8_t i = 0; i < boardPins.pwmInputCount; i++) {
        pwm.add(boardPins.pwmInputs[i]);
        pwmNames.add(boardPins.pwmLabels ? boardPins.pwmLabels[i] : "");
    }
    // Two-wire boards: pwmPins is throttle then the second wire, which rc.pwmWire2 sets to one of these
    if (boardPins.pwmWire2Choice) {
        JsonArray choices = out["pwmWire2Choices"].to<JsonArray>();
        for (uint8_t i = 0; i < NUM_PWM_WIRE2; i++) choices.add(PWM_WIRE2_NAMES[i]);
    }
    auto names = [&out](const char* key, const char* const* list, uint8_t count) {
        JsonArray a = out[key].to<JsonArray>();
        for (uint8_t i = 0; i < count; i++) a.add(list[i]);
    };
    names("colours", COLOUR_NAMES, NUM_COLOUR_SLOTS);
    names("lampTypes", KIND_NAMES, NUM_LAMP_KINDS);
    names("outputs", OUTPUT_NAMES, NUM_LED_OUTPUTS);
    names("chips", LED_CHIP_NAMES, NUM_LED_CHIPS);
    names("orders", COLOUR_ORDER_NAMES, NUM_COLOUR_ORDERS);
    // The board's own RGB LED, if it has one (left out if not)
    if (boardPins.onboardLedPin != PIN_NONE) out["onboardLedPin"] = boardPins.onboardLedPin;
    // The battery voltage divider, on boards that measure the battery (left out if not)
    if (boardPins.batterySensePin != PIN_NONE) {
        out["batterySensePin"] = boardPins.batterySensePin;
        out["batteryCellsMax"] = BATTERY_CELLS_MAX;
        out["batteryCutoffMinMv"] = BATTERY_CUTOFF_MIN_MV;
        out["batteryCutoffMaxMv"] = BATTERY_CUTOFF_MAX_MV;
    }
    // false on a board with no LED power switch: the page hides the switch's pin
    out["ledPower"] = boardPins.hasLedPower;
    names("protocols", PROTO_NAMES, NUM_RC_PROTOCOLS);
    // One driver per build: PixelDrift's own on the ESP32-S3, FastLED's elsewhere (main.cpp LED_DRIVER)
    names("ledDrivers", LED_DRIVER_NAMES + (ledRmtAvailable() ? LED_DRIVER_PIXELDRIFT : LED_DRIVER_FASTLED), 1);
    names("auxFunctions", AUX_FN_NAMES, NUM_AUX_FUNCTIONS);
    names("underglowFx", UG_FX_NAMES, NUM_UG_FX);
    out["maxLamps"]     = MAX_LAMPS;
    out["lampNameLen"]  = LAMP_NAME_LEN - 1;
    out["maxUnderglow"] = MAX_UNDERGLOW;
    out["ugSpeedMin"]   = UG_SPEED_MIN;
    out["ugSpeedMax"]   = UG_SPEED_MAX;
    out["maxSpectator"] = MAX_SPECTATOR;
    out["rcCalMin"]     = RC_CAL_MIN;        // SBUS
    out["rcCalMax"]     = RC_SBUS_CAL_MAX;
    out["sanwaCalMin"]  = RC_SANWA_CAL_MIN;
    out["sanwaCalMax"]  = RC_SANWA_CAL_MAX;
    out["ibusCalMin"]   = RC_IBUS_CAL_MIN;
    out["ibusCalMax"]   = RC_IBUS_CAL_MAX;
    out["rcCalMinSpan"] = RC_CAL_MIN_SPAN;
    out["rcDeadbandMax"] = RC_DEADBAND_MAX;
    out["pwmCalMin"]     = RC_PWM_CAL_MIN;
    out["pwmCalMax"]     = RC_PWM_CAL_MAX;
    out["pwmCalMinSpan"] = RC_PWM_CAL_MIN_SPAN;
    out["powerLimitMaxMa"] = POWER_LIMIT_MAX_MA;
    out["powerBoardMaxMa"] = POWER_BOARD_MAX_MA;
    out["maxProfiles"]  = MAX_PROFILES;
    out["profileNameLen"] = PROFILE_NAME_LEN - 1;
}

void configToJson(const Config& cfg, JsonDocument& doc) {
    doc.clear();
    doc["v"] = CONFIG_SCHEMA;
    doc["ledPowerPin"] = cfg.ledPowerPin;
    doc["maxBrightness"] = cfg.maxBrightness;
    doc["underglowMaxBrightness"] = cfg.underglowMaxBrightness;

    JsonObject outputs = doc["outputs"].to<JsonObject>();
    for (uint8_t i = 0; i < NUM_LED_OUTPUTS; i++) {
        JsonObject o = outputs[OUTPUT_NAMES[i]].to<JsonObject>();
        o["pin"]   = cfg.outputs[i].pin;
        o["chip"]  = LED_CHIP_NAMES[cfg.outputs[i].chip];
        o["order"] = COLOUR_ORDER_NAMES[cfg.outputs[i].order];
        o["count"] = cfg.outputs[i].count;
        o["mA"]    = cfg.outputs[i].maPerLed;
    }

    JsonObject colours = doc["colours"].to<JsonObject>();
    for (uint8_t i = 0; i < NUM_COLOUR_SLOTS; i++) {
        hsvToJson(cfg.colours[i], colours[COLOUR_NAMES[i]].to<JsonArray>());
    }

    JsonArray lamps = doc["lamps"].to<JsonArray>();
    for (uint8_t i = 0; i < cfg.lampCount; i++) {
        const Lamp& l = cfg.lamps[i];
        JsonObject o = lamps.add<JsonObject>();
        o["name"] = l.name;
        o["type"] = lampKindName(l.kind);
        o["run"]  = colourSlotName(l.running);
        o["fn"]   = colourSlotName(l.function);
        o["dark"] = colourSlotName(l.dark);
        if (l.x != LAMP_NOT_PLACED) {
            JsonArray pos = o["pos"].to<JsonArray>();
            pos.add(l.x);
            pos.add(l.y);
        }
    }

    JsonObject f = doc["features"].to<JsonObject>();
    f["turnSignals"]   = cfg.features.turnSignals;
    f["fogLamps"]      = cfg.features.fogLamps;
    f["neons"]         = cfg.features.neons;
    f["hazards"]       = cfg.features.hazards;
    JsonObject hl = f["hazardLamps"].to<JsonObject>();
    hl["sidelights"]   = cfg.features.hazardLamps.sidelights;
    hl["turnSignals"]  = cfg.features.hazardLamps.turnSignals;
    hl["reverse"]      = cfg.features.hazardLamps.reverse;
    f["hidHeadlights"] = cfg.features.hidHeadlights;
    f["spectator"]     = cfg.features.spectator;

    JsonObject t = doc["timings"].to<JsonObject>();
    t["hazardIdleMs"]    = cfg.timings.hazardIdleMs;
    t["hazardBlinkMs"]   = cfg.timings.hazardBlinkMs;
    t["turnBlinkMs"]     = cfg.timings.turnBlinkMs;
    t["lightsIdleOffMs"] = cfg.timings.lightsIdleOffMs;
    t["turboTrigger"]    = cfg.timings.turboTrigger;
    t["specFullPct"]     = cfg.timings.specFullPct;
    t["specTurboPct"]    = cfg.timings.specTurboPct;
    t["specFlashMs"]     = cfg.timings.specFlashMs;

    JsonObject rc = doc["rc"].to<JsonObject>();
    rc["protocol"] = PROTO_NAMES[cfg.rc.protocol];
    rc["channels"] = cfg.rc.channels;
    JsonArray cal = rc["cal"].to<JsonArray>();
    for (uint8_t i = 0; i < MAX_RC_CHANNELS; i++) {
        JsonArray pair = cal.add<JsonArray>();
        pair.add(cfg.rc.low[i]);
        pair.add(cfg.rc.high[i]);
    }
    JsonArray pwmCal = rc["pwmCal"].to<JsonArray>();
    for (uint8_t i = 0; i < RC_PWM_INPUTS; i++) {
        JsonArray pair = pwmCal.add<JsonArray>();
        pair.add(cfg.rc.pwmLow[i]);
        pair.add(cfg.rc.pwmHigh[i]);
    }
    rc["pwmWire2"] = PWM_WIRE2_NAMES[cfg.rc.pwmWire2 < NUM_PWM_WIRE2 ? cfg.rc.pwmWire2 : PWM_WIRE2_STEERING];
    JsonObject db = rc["deadband"].to<JsonObject>();
    db["throttle"] = cfg.rc.throttleDeadband;
    db["steering"] = cfg.rc.steeringDeadband;
    rc["learnCentre"] = cfg.rc.learnCentre;
    JsonArray rev = rc["reverse"].to<JsonArray>();
    for (uint8_t i = 0; i < MAX_RC_CHANNELS; i++) {
        rev.add(cfg.rc.reverse[i]);
    }
    JsonArray aux = rc["aux"].to<JsonArray>();
    for (uint8_t i = 0; i < NUM_AUX; i++) {
        JsonObject a = aux.add<JsonObject>();
        a["fn"]        = AUX_FN_NAMES[cfg.rc.aux[i].function];
        a["positions"] = cfg.rc.aux[i].positions;
    }

    JsonObject ug = doc["underglow"].to<JsonObject>();
    JsonArray ugSw = ug["switch"].to<JsonArray>();
    for (uint8_t i = 0; i < UG_SWITCH_POSITIONS; i++) ugSw.add(UG_FX_NAMES[cfg.underglow.sw[i]]);
    ug["noSwitch"]   = UG_FX_NAMES[cfg.underglow.noSwitch];
    ug["brightness"] = cfg.underglow.brightness;
    ug["speed"]      = cfg.underglow.speed;
    ug["knob"]       = cfg.underglow.knobBrightness ? "brightness" : "hue";

    JsonObject w = doc["wifi"].to<JsonObject>();
    w["suffix"]    = cfg.wifi.suffix;
    w["password"]  = cfg.wifi.password;
    w["apWindowS"] = cfg.wifi.apWindowS;

    doc["page"]["menu"] = cfg.page.menuTop ? "top" : "bottom";

    JsonObject pw = doc["power"].to<JsonObject>();
    pw["limitMa"]  = cfg.power.limitMa;
    pw["boardMa"]  = cfg.power.boardMa;
    pw["carFirst"] = cfg.power.carFirst;

    JsonObject bt = doc["battery"].to<JsonObject>();
    bt["cutoff"]       = cfg.battery.cutoff;
    bt["cells"]        = cfg.battery.cells;
    bt["cellCutoffMv"] = cfg.battery.cellCutoffMv;
    bt["cal"]          = cfg.battery.cal;

    doc["statusLed"]["brightness"] = cfg.statusLed.brightness;

    JsonObject ob = doc["onboardLed"].to<JsonObject>();
    ob["status"] = cfg.onboardLed.status;
    ob["order"]  = COLOUR_ORDER_NAMES[cfg.onboardLed.order < NUM_COLOUR_ORDERS ? cfg.onboardLed.order : ORDER_RGB];

    doc["ledDriver"] = LED_DRIVER_NAMES[cfg.ledDriver < NUM_LED_DRIVERS ? cfg.ledDriver : LED_DRIVER_FASTLED];

    if (cfg.profile[0] != '\0') doc["profile"] = cfg.profile;
}

// Carries the serial ranges over when the receiver type changes to or from iBUS, whose units differ:
// microseconds, with 1000..2000 where SBUS has 192..1792 (0.625 us a count). Left alone, SBUS sticks
// would read as full brake and hard left in an iBUS range. Going back gives the old range again,
// give or take a count.
static void convertRanges(RcConfig& rc, uint8_t from, uint8_t to) {
    if ((from == RC_PROTO_IBUS) == (to == RC_PROTO_IBUS)) return;
    for (uint8_t i = 0; i < MAX_RC_CHANNELS; i++) {
        for (uint16_t* v : {&rc.low[i], &rc.high[i]}) {
            const float out = to == RC_PROTO_IBUS ? (*v - 992) * 0.625f + 1500 : (*v - 1500) * 1.6f + 992;
            *v = out < RC_CAL_MIN ? RC_CAL_MIN : uint16_t(out + 0.5f);
        }
    }
}

void configFromJson(Config& cfg, JsonVariantConst root) {
    readNum(root["ledPowerPin"], cfg.ledPowerPin);
    readNum(root["maxBrightness"], cfg.maxBrightness);
    readNum(root["underglowMaxBrightness"], cfg.underglowMaxBrightness);

    JsonObjectConst outputs = root["outputs"];
    for (uint8_t i = 0; i < NUM_LED_OUTPUTS; i++) {
        JsonObjectConst o = outputs[OUTPUT_NAMES[i]];
        if (o.isNull()) continue;
        LedOutput& out = cfg.outputs[i];
        readNum(o["pin"], out.pin);
        out.chip  = lookup(LED_CHIP_NAMES, NUM_LED_CHIPS, o["chip"], out.chip);
        out.order = lookup(COLOUR_ORDER_NAMES, NUM_COLOUR_ORDERS, o["order"], out.order);
        readNum(o["count"], out.count);
        readNum(o["mA"], out.maPerLed);
    }

    JsonObjectConst colours = root["colours"];
    for (uint8_t i = 0; i < NUM_COLOUR_SLOTS; i++) {
        hsvFromJson(colours[COLOUR_NAMES[i]], cfg.colours[i]);
    }

    // The lamp list is all-or-nothing: if present it replaces the default layout.
    JsonArrayConst lamps = root["lamps"];
    if (!lamps.isNull()) {
        uint8_t n = 0;
        for (JsonObjectConst o : lamps) {
            if (n >= MAX_LAMPS) break;
            Lamp& l = cfg.lamps[n];
            l = Lamp{};
            readStr(o["name"], l.name, sizeof(l.name));
            l.kind     = lookup(KIND_NAMES, NUM_LAMP_KINDS, o["type"], KIND_OTHER);
            l.running  = lookup(COLOUR_NAMES, NUM_COLOUR_SLOTS, o["run"], COL_OFF);
            l.function = lookup(COLOUR_NAMES, NUM_COLOUR_SLOTS, o["fn"], COL_OFF);
            l.dark     = lookup(COLOUR_NAMES, NUM_COLOUR_SLOTS, o["dark"], COL_OFF);
            JsonArrayConst pos = o["pos"];
            if (pos.size() == 2 && pos[0].is<float>() && pos[1].is<float>()) {
                l.x = uint8_t(clampTo<float>(pos[0].as<float>(), 0, LAMP_POS_MAX) + 0.5f);
                l.y = uint8_t(clampTo<float>(pos[1].as<float>(), 0, LAMP_POS_MAX) + 0.5f);
            }
            n++;
        }
        cfg.lampCount = n;
    }

    JsonObjectConst f = root["features"];
    readNum(f["turnSignals"], cfg.features.turnSignals);
    readNum(f["fogLamps"], cfg.features.fogLamps);
    readNum(f["neons"], cfg.features.neons);
    readNum(f["hazards"], cfg.features.hazards);
    JsonObjectConst hl = f["hazardLamps"];
    readNum(hl["sidelights"], cfg.features.hazardLamps.sidelights);
    readNum(hl["turnSignals"], cfg.features.hazardLamps.turnSignals);
    readNum(hl["reverse"], cfg.features.hazardLamps.reverse);
    readNum(f["hidHeadlights"], cfg.features.hidHeadlights);
    readNum(f["spectator"], cfg.features.spectator);

    JsonObjectConst t = root["timings"];
    readNum(t["hazardIdleMs"], cfg.timings.hazardIdleMs);
    readNum(t["hazardBlinkMs"], cfg.timings.hazardBlinkMs);
    readNum(t["turnBlinkMs"], cfg.timings.turnBlinkMs);
    readNum(t["lightsIdleOffMs"], cfg.timings.lightsIdleOffMs);
    readNum(t["turboTrigger"], cfg.timings.turboTrigger);
    readNum(t["specFullPct"], cfg.timings.specFullPct);
    readNum(t["specTurboPct"], cfg.timings.specTurboPct);
    readNum(t["specFlashMs"], cfg.timings.specFlashMs);

    JsonObjectConst rc = root["rc"];
    const uint8_t oldProtocol = cfg.rc.protocol;
    cfg.rc.protocol = lookup(PROTO_NAMES, NUM_RC_PROTOCOLS, rc["protocol"], cfg.rc.protocol);
    convertRanges(cfg.rc, oldProtocol, cfg.rc.protocol);   // before rc.cal, which is in the new type's units
    readNum(rc["channels"], cfg.rc.channels);
    JsonArrayConst cal = rc["cal"];
    for (uint8_t i = 0; i < MAX_RC_CHANNELS && i < cal.size(); i++) {
        readNum(cal[i][0], cfg.rc.low[i]);
        readNum(cal[i][1], cfg.rc.high[i]);
    }
    JsonArrayConst pwmCal = rc["pwmCal"];
    for (uint8_t i = 0; i < RC_PWM_INPUTS && i < pwmCal.size(); i++) {
        readNum(pwmCal[i][0], cfg.rc.pwmLow[i]);
        readNum(pwmCal[i][1], cfg.rc.pwmHigh[i]);
    }
    cfg.rc.pwmWire2 = lookup(PWM_WIRE2_NAMES, NUM_PWM_WIRE2, rc["pwmWire2"], cfg.rc.pwmWire2);   // missing: unchanged
    readNum(rc["deadband"]["throttle"], cfg.rc.throttleDeadband);
    readNum(rc["deadband"]["steering"], cfg.rc.steeringDeadband);
    readNum(rc["learnCentre"], cfg.rc.learnCentre);   // missing (older configs and profiles): unchanged
    JsonArrayConst rev = rc["reverse"];   // missing (older configs and profiles): nothing reversed
    for (uint8_t i = 0; i < MAX_RC_CHANNELS && i < rev.size(); i++) {
        readNum(rev[i], cfg.rc.reverse[i]);
    }
    JsonArrayConst aux = rc["aux"];
    for (uint8_t i = 0; i < NUM_AUX && i < aux.size(); i++) {
        cfg.rc.aux[i].function = lookup(AUX_FN_NAMES, NUM_AUX_FUNCTIONS, aux[i]["fn"], cfg.rc.aux[i].function);
        readNum(aux[i]["positions"], cfg.rc.aux[i].positions);
    }

    // Missing (configs, profiles and exports from before 1.6.0): the build defaults, which are the
    // switch positions and effects the underglow had before then. Unknown effect names read as off.
    JsonObjectConst ug = root["underglow"];
    JsonArrayConst ugSw = ug["switch"];
    for (uint8_t i = 0; i < UG_SWITCH_POSITIONS && i < ugSw.size(); i++) {
        cfg.underglow.sw[i] = lookup(UG_FX_NAMES, NUM_UG_FX, ugSw[i], UGFX_OFF);
    }
    cfg.underglow.noSwitch = lookup(UG_FX_NAMES, NUM_UG_FX, ug["noSwitch"], cfg.underglow.noSwitch);
    readNum(ug["brightness"], cfg.underglow.brightness);
    readNum(ug["speed"], cfg.underglow.speed);
    const char* knob = ug["knob"];
    if (knob != nullptr) cfg.underglow.knobBrightness = strcmp(knob, "brightness") == 0;

    JsonObjectConst w = root["wifi"];
    // The network name is always "PixelDrift-" + this end. Configs from before 1.5.0 kept the whole
    // name in "ssid" instead: that's turned into an end, and saved as "suffix" from then on.
    char name[WIFI_SSID_LEN];
    if (w["suffix"].is<const char*>()) {
        strlcpy(name, w["suffix"].as<const char*>(), sizeof name);
        wifiTidySuffix(name, cfg.wifi.suffix);
    } else if (w["ssid"].is<const char*>()) {
        strlcpy(name, w["ssid"].as<const char*>(), sizeof name);
        wifiSuffixFromSsid(name, cfg.wifi.suffix);
    }
    // Only one the network can use: empty (open), or 8 to WIFI_PASS_MAX characters. Any other is ignored and the
    // one in use stays: cutting it short would lock the driver out, dropping it would open the network.
    const char* pass = w["password"];
    const size_t passLen = pass != nullptr ? strlen(pass) : 0;
    if (pass != nullptr && (passLen == 0 || (passLen >= WIFI_PASS_MIN && passLen <= WIFI_PASS_MAX))) {
        strlcpy(cfg.wifi.password, pass, sizeof cfg.wifi.password);
    }
    readNum(w["apWindowS"], cfg.wifi.apWindowS);

    const char* menu = root["page"]["menu"];
    if (menu != nullptr) cfg.page.menuTop = strcmp(menu, "top") == 0;

    JsonObjectConst pw = root["power"];
    readNum(pw["limitMa"], cfg.power.limitMa);
    readNum(pw["boardMa"], cfg.power.boardMa);
    readNum(pw["carFirst"], cfg.power.carFirst);

    JsonObjectConst bt = root["battery"];
    readNum(bt["cutoff"], cfg.battery.cutoff);
    readNum(bt["cells"], cfg.battery.cells);
    readNum(bt["cellCutoffMv"], cfg.battery.cellCutoffMv);
    readNum(bt["cal"], cfg.battery.cal);

    readNum(root["statusLed"]["brightness"], cfg.statusLed.brightness);

    JsonObjectConst ob = root["onboardLed"];
    readNum(ob["status"], cfg.onboardLed.status);
    cfg.onboardLed.order = lookup(COLOUR_ORDER_NAMES, NUM_COLOUR_ORDERS, ob["order"], cfg.onboardLed.order);

    cfg.ledDriver = lookup(LED_DRIVER_NAMES, NUM_LED_DRIVERS, root["ledDriver"], cfg.ledDriver);

    readStr(root["profile"], cfg.profile, sizeof(cfg.profile));
}

void wifiTidySuffix(const char* in, char* out) {
    uint8_t n = 0;
    for (; *in != '\0' && n < WIFI_SUFFIX_CHARS; in++) {
        if (isalnum(static_cast<unsigned char>(*in))) out[n++] = *in;
    }
    out[n] = '\0';
}

// "PixelDrift-Dev1" -> "Dev1", "DriftLights-1AA0" -> "1AA0", "Car-7" -> "7": the part after the last '-'
// (the whole name if there's none), letters and digits only, and its LAST 4 if it's longer
// ("MyRCcar" -> "Ccar"), since the end of a name is what tells cars apart. "" (the chip's own) if
// nothing is left, or the name was just "PixelDrift".
void wifiSuffixFromSsid(const char* ssid, char* out) {
    out[0] = '\0';
    const char* dash = strrchr(ssid, '-');
    const char* part = dash != nullptr && dash[1] != '\0' ? dash + 1 : ssid;
    char letters[WIFI_SSID_LEN];
    uint8_t n = 0;
    for (; *part != '\0' && n < sizeof letters - 1; part++) {
        if (isalnum(static_cast<unsigned char>(*part))) letters[n++] = *part;
    }
    letters[n] = '\0';
    if (strcasecmp(letters, "PixelDrift") == 0) return;
    strlcpy(out, n > WIFI_SUFFIX_CHARS ? letters + n - WIFI_SUFFIX_CHARS : letters, WIFI_SUFFIX_LEN);
}

void configValidate(Config& cfg) {
    cfg.schema = CONFIG_SCHEMA;
    cfg.lampCount = clampTo<uint8_t>(cfg.lampCount, 0, MAX_LAMPS);

    for (uint8_t i = 0; i < cfg.lampCount; i++) {
        Lamp& l = cfg.lamps[i];
        l.name[LAMP_NAME_LEN - 1] = '\0';
        if (l.kind >= NUM_LAMP_KINDS) l.kind = KIND_OTHER;
        if (l.running >= NUM_COLOUR_SLOTS) l.running = COL_OFF;
        if (l.function >= NUM_COLOUR_SLOTS) l.function = COL_OFF;
        if (l.dark >= NUM_COLOUR_SLOTS) l.dark = COL_OFF;
        if (l.x > LAMP_POS_MAX || l.y > LAMP_POS_MAX) l.x = l.y = LAMP_NOT_PLACED;
    }

    // The car strip is split across two outputs: the first RGBW-count lamps are on the
    // RGBW output, the rest on the RGB output.
    LedOutput& rgbw = cfg.outputs[OUT_CAR_RGBW];
    if (rgbw.count > cfg.lampCount) rgbw.count = cfg.lampCount;
    cfg.outputs[OUT_CAR_RGB].count = cfg.lampCount - rgbw.count;

    // The underglow is split into two equal sides.
    LedOutput& ug = cfg.outputs[OUT_UNDERGLOW];
    ug.count = clampTo<uint16_t>(ug.count, 0, MAX_UNDERGLOW) & ~1u;
    LedOutput& spec = cfg.outputs[OUT_SPECTATOR];
    spec.count = clampTo<uint16_t>(spec.count, 0, MAX_SPECTATOR);

    for (uint8_t i = 0; i < NUM_LED_OUTPUTS; i++) {
        if (cfg.outputs[i].chip >= NUM_LED_CHIPS) cfg.outputs[i].chip = CHIP_WS2812B;
        if (cfg.outputs[i].order >= NUM_COLOUR_ORDERS) cfg.outputs[i].order = ORDER_GRB;
    }
    if (cfg.rc.protocol >= NUM_RC_PROTOCOLS) cfg.rc.protocol = RC_PROTO_SBUS;
    if (cfg.rc.protocol == RC_PROTO_SANWA) cfg.rc.channels = 4;   // the Sanwa decoder sends 4
    cfg.rc.channels = clampTo<uint8_t>(cfg.rc.channels, 3, MAX_RC_CHANNELS);
    fixLedPins(cfg);   // after the receiver type: a PWM receiver takes some pins
    for (uint8_t i = 0; i < MAX_RC_CHANNELS; i++) {
        uint16_t& lo = cfg.rc.low[i];
        uint16_t& hi = cfg.rc.high[i];
        const bool usable = lo >= RC_CAL_MIN && hi <= RC_CAL_MAX && hi > lo && hi - lo >= RC_CAL_MIN_SPAN;
        if (!usable) {   // out of range or too little travel: back to the SBUS full range
            lo = RC_CAL_DEFAULT_LOW;
            hi = RC_CAL_DEFAULT_HIGH;
        }
        // iBUS sends microseconds, so a range in SBUS units (192..1792, kept from before a switch
        // to iBUS) would put every stick off centre: use iBUS's 1000..2000 until it is learned
        if (cfg.rc.protocol == RC_PROTO_IBUS && (lo < RC_IBUS_CAL_MIN || hi > RC_IBUS_CAL_MAX)) {
            lo = RC_IBUS_DEFAULT_LOW;
            hi = RC_IBUS_DEFAULT_HIGH;
        }
    }
    for (uint8_t i = 0; i < RC_PWM_INPUTS; i++) {
        uint16_t& lo = cfg.rc.pwmLow[i];
        uint16_t& hi = cfg.rc.pwmHigh[i];
        const bool usable = lo >= RC_PWM_CAL_MIN && hi <= RC_PWM_CAL_MAX && hi > lo && hi - lo >= RC_PWM_CAL_MIN_SPAN;
        if (!usable) {
            lo = RC_PWM_DEFAULT_LOW;
            hi = RC_PWM_DEFAULT_HIGH;
        }
    }
    if (cfg.rc.pwmWire2 >= NUM_PWM_WIRE2) cfg.rc.pwmWire2 = PWM_WIRE2_STEERING;
    cfg.rc.throttleDeadband = clampTo<uint8_t>(cfg.rc.throttleDeadband, 0, RC_DEADBAND_MAX);
    cfg.rc.steeringDeadband = clampTo<uint8_t>(cfg.rc.steeringDeadband, 0, RC_DEADBAND_MAX);
    for (uint8_t i = 0; i < NUM_AUX; i++) {
        if (cfg.rc.aux[i].function >= NUM_AUX_FUNCTIONS) cfg.rc.aux[i].function = AUX_FN_NONE;
        cfg.rc.aux[i].positions = clampTo<uint8_t>(cfg.rc.aux[i].positions, 2, 9);
    }

    for (uint8_t i = 0; i < UG_SWITCH_POSITIONS; i++) {
        if (cfg.underglow.sw[i] >= NUM_UG_FX) cfg.underglow.sw[i] = UGFX_OFF;
    }
    if (cfg.underglow.noSwitch >= NUM_UG_FX) cfg.underglow.noSwitch = UGFX_SOLID1;
    cfg.underglow.speed = clampTo<uint8_t>(cfg.underglow.speed, UG_SPEED_MIN, UG_SPEED_MAX);

    cfg.timings.turboTrigger = clampTo<uint8_t>(cfg.timings.turboTrigger, 1, 100);
    cfg.timings.specFullPct  = clampTo<uint8_t>(cfg.timings.specFullPct, 10, 100);
    cfg.timings.specTurboPct = clampTo<uint8_t>(cfg.timings.specTurboPct, 10, 101);   // 101 = never
    cfg.timings.specFlashMs  = clampTo<uint16_t>(cfg.timings.specFlashMs, 20, 2000);
    // The flash code divides by these, so keep them sensible.
    cfg.timings.hazardBlinkMs = clampTo<uint32_t>(cfg.timings.hazardBlinkMs, 50, 10000);
    cfg.timings.turnBlinkMs   = clampTo<uint32_t>(cfg.timings.turnBlinkMs, 50, 10000);
    {
        char suffix[WIFI_SUFFIX_LEN];
        cfg.wifi.suffix[WIFI_SUFFIX_LEN - 1] = '\0';
        wifiTidySuffix(cfg.wifi.suffix, suffix);
        strlcpy(cfg.wifi.suffix, suffix, sizeof cfg.wifi.suffix);
    }
    cfg.wifi.password[WIFI_PASS_LEN - 1] = '\0';
    // WPA2 needs 8+ characters; anything shorter is treated as an open network.
    if (strlen(cfg.wifi.password) < WIFI_PASS_MIN) cfg.wifi.password[0] = '\0';
    cfg.wifi.apWindowS = clampTo<uint16_t>(cfg.wifi.apWindowS, 10, 600);
    cfg.power.limitMa = clampTo<uint16_t>(cfg.power.limitMa, 0, POWER_LIMIT_MAX_MA);
    cfg.power.boardMa = clampTo<uint16_t>(cfg.power.boardMa, 0, POWER_BOARD_MAX_MA);
    if (cfg.battery.cells != 0) cfg.battery.cells = clampTo<uint8_t>(cfg.battery.cells, BATTERY_CELLS_MIN, BATTERY_CELLS_MAX);
    cfg.battery.cellCutoffMv = clampTo<uint16_t>(cfg.battery.cellCutoffMv, BATTERY_CUTOFF_MIN_MV, BATTERY_CUTOFF_MAX_MV);
    cfg.battery.cal = clampTo<uint16_t>(cfg.battery.cal, BATTERY_CAL_MIN, BATTERY_CAL_MAX);
    cfg.statusLed.brightness = clampTo<uint8_t>(cfg.statusLed.brightness, STATUS_BRIGHTNESS_MIN, 255);
    if (cfg.onboardLed.order >= NUM_COLOUR_ORDERS) cfg.onboardLed.order = ORDER_RGB;
    // The build has one LED driver (main.cpp LED_DRIVER): an older "FastLED" choice on an S3 becomes
    // PixelDrift, which also keeps a profile or import from another board from asking for a reboot
    cfg.ledDriver = ledRmtAvailable() ? LED_DRIVER_PIXELDRIFT : LED_DRIVER_FASTLED;
    cfg.profile[PROFILE_NAME_LEN - 1] = '\0';
}

bool configNeedsReboot(const Config& running, const Config& next) {
    if (running.ledPowerPin != next.ledPowerPin) return true;
    for (uint8_t i = 0; i < NUM_LED_OUTPUTS; i++) {
        const LedOutput& a = running.outputs[i];
        const LedOutput& b = next.outputs[i];
        if (a.pin != b.pin || a.chip != b.chip || a.count != b.count) return true;
    }
    if (running.lampCount != next.lampCount) return true;
    if (running.rc.protocol != next.rc.protocol || running.rc.channels != next.rc.channels) return true;
    if (strcmp(running.wifi.suffix, next.wifi.suffix) != 0) return true;
    if (strcmp(running.wifi.password, next.wifi.password) != 0) return true;
    if (running.ledDriver != next.ledDriver) return true;
    return false;
}

bool configLoad() {
    configBuildDefaults(config);
    configValidate(config);
    if (!fsMounted) return false;

    File f = LittleFS.open(CONFIG_PATH, "r");
    if (!f) return false;

    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, f);
    f.close();
    if (err) {
        logOut->printf("[config] %s is unreadable (%s), keeping it as %s\n", CONFIG_PATH, err.c_str(), CONFIG_BAD_PATH);
        LittleFS.remove(CONFIG_BAD_PATH);
        LittleFS.rename(CONFIG_PATH, CONFIG_BAD_PATH);
        return false;
    }

    configFromJson(config, doc.as<JsonVariantConst>());
    configValidate(config);
    return true;
}

bool configSave() {
    if (!fsMounted) return false;
    configValidate(config);

    JsonDocument doc;
    configToJson(config, doc);
    return writeJsonFile(doc, CONFIG_TMP_PATH, CONFIG_PATH);
}

void configFactoryReset() {
    if (fsMounted) LittleFS.remove(CONFIG_PATH);
    configBuildDefaults(config);
    configValidate(config);
    configSave();
}

bool configBegin(Print& log) {
    logOut = &log;
    fsMounted = LittleFS.begin(true);   // formats the partition on first use
    if (!fsMounted) {
        logOut->println("[config] LittleFS failed to mount, using build defaults");
        configBuildDefaults(config);
        configValidate(config);
        return false;
    }
    // A leftover temp file means a save was interrupted after writing it fully but before
    // the rename; the old config may already be gone, so finish the swap.
    if (!LittleFS.exists(CONFIG_PATH) && LittleFS.exists(CONFIG_TMP_PATH)) {
        LittleFS.rename(CONFIG_TMP_PATH, CONFIG_PATH);
    }
    if (configLoad()) {
        logOut->printf("[config] loaded %s\n", CONFIG_PATH);
    } else {
        logOut->println("[config] no saved config, writing build defaults");
        configSave();
    }
    return true;
}

void configPrintSummary(Print& out) {
    out.printf("[config] schema %u, %u lamps, underglow %u, RGBW %u, spectator %u\n",
               config.schema, config.lampCount,
               config.outputs[OUT_UNDERGLOW].count, config.outputs[OUT_CAR_RGBW].count,
               config.outputs[OUT_SPECTATOR].count);
    char pin[24];
    if (boardPins.hasLedPower) {
        pinName(config.ledPowerPin, pin, sizeof pin);
        out.printf("[config] LED power switch on %s\n", pin);
    } else {
        out.println("[config] No LED power switch on this board");
    }
    for (uint8_t i = 0; i < NUM_LED_OUTPUTS; i++) {
        const LedOutput& o = config.outputs[i];
        if (o.count == 0) continue;
        pinName(o.pin, pin, sizeof pin);
        out.printf("[config] %s: %u LEDs on %s, %s, %s order, %u mA per LED\n", OUTPUT_NAMES[i], o.count, pin,
                   LED_CHIP_NAMES[o.chip], COLOUR_ORDER_NAMES[o.order], o.maPerLed);
    }
    if (config.power.limitMa == 0) {
        out.println("[config] LED power limit off");
    } else {
        out.printf("[config] LED power limit %u mA (board %u mA), %s\n", config.power.limitMa, config.power.boardMa,
                   config.power.carFirst ? "underglow and spectator dim first" : "all LEDs dim together");
    }
    out.printf("[config] LED driver %s\n", ledDriverName(config.ledDriver));
    if (boardPins.onboardLedPin != PIN_NONE) {
        out.printf("[config] Board's RGB LED (GPIO%u): %s, %s\n", boardPins.onboardLedPin,
                   config.onboardLed.status ? "shows the status LED" : "off", COLOUR_ORDER_NAMES[config.onboardLed.order]);
    }
    if (boardPins.batterySensePin != PIN_NONE) {
        char cells[8];
        if (config.battery.cells == 0) strlcpy(cells, "auto", sizeof cells);
        else snprintf(cells, sizeof cells, "%uS", config.battery.cells);
        out.printf("[config] Battery on GPIO%u: %s cells, cut-off %s at %u mV a cell, correction %+.2f%%\n",
                   boardPins.batterySensePin, cells, config.battery.cutoff ? "on" : "OFF", config.battery.cellCutoffMv,
                   (config.battery.cal - int(BATTERY_CAL_ONE)) / 100.0f);
    }
    out.printf("[config] RC %s, %u channels, deadband throttle %u%% steering %u%%\n", PROTO_NAMES[config.rc.protocol],
               config.rc.channels, config.rc.throttleDeadband, config.rc.steeringDeadband);
    if (boardPins.pwmWire2Choice) {
        out.printf("[config] PWM second wire: %s\n", PWM_WIRE2_NAMES[config.rc.pwmWire2]);
    }
    bool anyReversed = false;
    for (uint8_t ch = 0; ch < MAX_RC_CHANNELS; ch++) {
        if (!config.rc.reverse[ch]) continue;
        out.printf("%s CH%u", anyReversed ? "," : "[config] Reversed:", ch + 1);
        anyReversed = true;
    }
    if (anyReversed) out.println();
    for (uint8_t i = 0; i < NUM_AUX; i++) {
        const uint8_t ch = i + 3;   // AUX1 = CH4
        if (ch >= config.rc.channels) break;
        out.printf("[config] AUX%u (CH%u): %s, %u positions, cal %u-%u\n", i + 1, ch + 1,
                   auxFunctionName(config.rc.aux[i].function), config.rc.aux[i].positions,
                   config.rc.low[ch], config.rc.high[ch]);
        if (config.rc.aux[i].function != AUX_FN_UNDERGLOW) continue;
        out.print("[config]   underglow positions:");
        for (uint8_t p = 0; p < config.rc.aux[i].positions; p++) {
            out.printf(" %u=%s", p + 1, underglowFxName(config.underglow.sw[p]));
        }
        out.println();
    }
    if (config.outputs[OUT_UNDERGLOW].count > 0) {
        out.printf("[config] underglow without a switch: %s, brightness %u, speed %u, knob sets %s\n",
                   underglowFxName(config.underglow.noSwitch), config.underglow.brightness, config.underglow.speed,
                   config.underglow.knobBrightness ? "brightness" : "hue");
    }
}

// ---- Profiles ----

namespace {

void profilePath(uint8_t slot, char* buf, size_t len) {
    snprintf(buf, len, "/profile%u.json", unsigned(slot) + 1);
}

// The name of the profile in `slot`. False if the slot is empty or its file can't be read.
bool profileNameAt(uint8_t slot, char name[PROFILE_NAME_LEN]) {
    name[0] = '\0';
    if (!fsMounted) return false;
    char path[24];
    profilePath(slot, path, sizeof path);
    if (!LittleFS.exists(path)) return false;
    File f = LittleFS.open(path, "r");
    if (!f) return false;
    JsonDocument filter;
    filter["name"] = true;   // only the name, so listing doesn't parse every profile in full
    JsonDocument doc;
    const DeserializationError err = deserializeJson(doc, f, DeserializationOption::Filter(filter));
    f.close();
    if (err) return false;
    return profileTidyName(doc["name"], name);   // as profileFind()'s callers have it
}

// The slot holding a profile called `name` (ignoring case), or MAX_PROFILES if there isn't one
uint8_t profileFind(const char* name) {
    char n[PROFILE_NAME_LEN];
    for (uint8_t i = 0; i < MAX_PROFILES; i++) {
        if (profileNameAt(i, n) && strcasecmp(n, name) == 0) return i;
    }
    return MAX_PROFILES;
}

// The names in /recent.json, most recently used first. Returns how many.
uint8_t recentRead(char names[MAX_PROFILES][PROFILE_NAME_LEN]) {
    if (!fsMounted || !LittleFS.exists(RECENT_PATH)) return 0;
    File f = LittleFS.open(RECENT_PATH, "r");
    if (!f) return 0;
    JsonDocument doc;
    const DeserializationError err = deserializeJson(doc, f);
    f.close();
    if (err) return 0;
    uint8_t n = 0;
    for (JsonVariantConst v : doc.as<JsonArrayConst>()) {
        if (n == MAX_PROFILES) break;
        names[n][0] = '\0';
        readStr(v, names[n], PROFILE_NAME_LEN);
        if (names[n][0] != '\0') n++;
    }
    return n;
}

// Puts `name` first in /recent.json (used = true), or takes it out (used = false)
void recentUpdate(const char* name, bool used) {
    if (!fsMounted) return;
    char old[MAX_PROFILES][PROFILE_NAME_LEN];
    const uint8_t n = recentRead(old);
    JsonDocument doc;
    JsonArray list = doc.to<JsonArray>();
    if (used) list.add(name);
    for (uint8_t i = 0; i < n && list.size() < MAX_PROFILES; i++) {
        if (strcasecmp(old[i], name) != 0) list.add(old[i]);
    }
    File f = LittleFS.open(RECENT_PATH, "w");
    if (!f) return;
    serializeJson(doc, f);
    f.close();
}

}  // namespace

bool profileTidyName(const char* in, char out[PROFILE_NAME_LEN]) {
    out[0] = '\0';
    if (in == nullptr) return false;
    while (*in == ' ') in++;
    copyText(out, in, PROFILE_NAME_LEN);
    size_t n = strlen(out);
    while (n > 0 && out[n - 1] == ' ') out[--n] = '\0';
    return n > 0;
}

void profileList(ProfileList& out) {
    out.count = 0;
    for (uint8_t i = 0; i < MAX_PROFILES; i++) {
        if (profileNameAt(i, out.names[out.count])) out.count++;
    }
}

void profileRecent(ProfileList& out) {
    ProfileList all;
    profileList(all);
    char recent[MAX_PROFILES][PROFILE_NAME_LEN];
    const uint8_t n = recentRead(recent);
    bool taken[MAX_PROFILES] = {};
    out.count = 0;
    for (uint8_t r = 0; r < n; r++) {
        for (uint8_t i = 0; i < all.count; i++) {
            if (!taken[i] && strcasecmp(recent[r], all.names[i]) == 0) {
                taken[i] = true;
                strlcpy(out.names[out.count++], all.names[i], PROFILE_NAME_LEN);
                break;
            }
        }
    }
    for (uint8_t i = 0; i < all.count; i++) {
        if (!taken[i]) strlcpy(out.names[out.count++], all.names[i], PROFILE_NAME_LEN);
    }
}

const char* profileSave(const Config& cfg, const char* rawName) {
    char name[PROFILE_NAME_LEN];
    if (!profileTidyName(rawName, name)) return "A profile needs a name";
    if (!fsMounted) return "The board's storage isn't working";

    uint8_t slot = profileFind(name);
    char path[24];
    if (slot == MAX_PROFILES) {   // a new one goes in the first free slot
        for (slot = 0; slot < MAX_PROFILES; slot++) {
            profilePath(slot, path, sizeof path);
            if (!LittleFS.exists(path)) break;
        }
    }
    if (slot == MAX_PROFILES) {   // or in place of a damaged one, which the page doesn't list
        char n[PROFILE_NAME_LEN];
        for (slot = 0; slot < MAX_PROFILES && profileNameAt(slot, n); slot++) {}
        if (slot == MAX_PROFILES) return "There's no room for another profile. Delete one first.";
    }

    JsonDocument settings;
    configToJson(cfg, settings);
    settings.remove("wifi");      // stays with the board
    settings.remove("page");      // so does how the page looks
    settings.remove("power");     // and the power limit (it's the power supply's)
    settings.remove("battery");   // and the battery monitor (its calibration is the board's)
    settings.remove("ledDriver"); // and the LED driver (it's about the board)
    settings.remove("onboardLed");// and the board's own RGB LED
    settings.remove("profile");
    JsonDocument doc;
    doc["name"] = name;
    doc["config"] = settings;

    profilePath(slot, path, sizeof path);
    if (settings.overflowed() || !writeJsonFile(doc, PROFILE_TMP_PATH, path)) return "Couldn't write the profile";
    logOut->printf("[config] saved profile \"%s\" as %s\n", name, path);
    recentUpdate(name, true);
    return nullptr;
}

const char* profileLoad(const char* rawName, Config& cfg) {
    char name[PROFILE_NAME_LEN];
    if (!profileTidyName(rawName, name)) return "Which profile?";
    const uint8_t slot = profileFind(name);
    if (slot == MAX_PROFILES) return "There's no profile with that name";

    char path[24];
    profilePath(slot, path, sizeof path);
    File f = LittleFS.open(path, "r");
    if (!f) return "Couldn't read the profile";
    JsonDocument doc;
    const DeserializationError err = deserializeJson(doc, f);
    f.close();
    JsonObjectConst settings = doc["config"];
    if (err || settings.isNull()) return "The profile's file is damaged";

    const WifiConfig wifi = cfg.wifi;   // stays with the board
    const PageConfig page = cfg.page;   // so does how the page looks
    const PowerConfig power = cfg.power;   // and the power limit
    const BatteryConfig battery = cfg.battery;   // and the battery monitor
    const uint8_t ledDriver = cfg.ledDriver;   // and the LED driver
    const OnboardLedConfig onboardLed = cfg.onboardLed;   // and the board's own RGB LED
    configBuildDefaults(cfg);           // anything the profile leaves out gets its factory default
    configFromJson(cfg, settings);
    cfg.wifi = wifi;
    cfg.page = page;
    cfg.power = power;
    cfg.battery = battery;
    cfg.ledDriver = ledDriver;
    cfg.onboardLed = onboardLed;
    profileTidyName(doc["name"], cfg.profile);
    configValidate(cfg);
    logOut->printf("[config] loaded profile \"%s\" from %s\n", cfg.profile, path);
    recentUpdate(cfg.profile, true);
    return nullptr;
}

const char* profileDelete(const char* rawName) {
    char name[PROFILE_NAME_LEN];
    if (!profileTidyName(rawName, name)) return "Which profile?";
    const uint8_t slot = profileFind(name);
    if (slot == MAX_PROFILES) return "There's no profile with that name";
    char path[24];
    profilePath(slot, path, sizeof path);
    if (!LittleFS.remove(path)) return "Couldn't delete the profile";
    logOut->printf("[config] deleted profile \"%s\"\n", name);
    recentUpdate(name, false);
    return nullptr;
}

}  // namespace pixeldrift
