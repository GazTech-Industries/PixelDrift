// Runtime configuration for the PixelDrift lights controller.
//
// Everything the web page will be able to change lives in one Config struct, saved as
// /config.json on the LittleFS partition. On first boot (or after a factory reset) the
// file is created from the "build defaults", which come from the USER CONFIGURABLE AREA
// at the top of main.cpp, so editing that area still sets the factory defaults.
//
// Stage 2: colours, brightness, timings and the HID headlight option are read from it.
// Stage 3: RC channel calibration and the aux switch mapping (function and positions) too.
// Stage 4: the lamp list and the RGBW / RGB split.
// Stage 5: LED pins, chipsets and colour orders, and the LED power switch pin.
// Stage 6: the feature switches (turn signals, fog lamps, underglow, hazards, HID), and the
//          underglow length.
// Stage 7: the spectator light bar (its own LED output, colours, and when it flashes).
// Stage 8: the LED power limit (power supply budget, mA per LED for each output).
// Stage 9: the status LED (a lamp of type STATUS shows the controller's state, at its own brightness).

#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>

namespace pixeldrift {

constexpr uint16_t CONFIG_SCHEMA   = 1;   // bump when a key changes meaning
constexpr uint8_t  MAX_LAMPS       = 64;
constexpr uint16_t MAX_UNDERGLOW   = 60;    // longest underglow, in LEDs (always an even number)
constexpr uint16_t MAX_SPECTATOR   = 20;    // longest spectator light bar, in LEDs
constexpr uint8_t  MAX_RC_CHANNELS = 8;
constexpr uint8_t  NUM_AUX         = 5;   // AUX1..AUX5 = CH4..CH8
constexpr uint8_t  LAMP_NAME_LEN   = 20;  // including the terminating 0
constexpr uint8_t  WIFI_SSID_LEN   = 33;
// The car's Wi-Fi is always called WIFI_SSID_PREFIX + a short end: 1 to WIFI_SUFFIX_CHARS letters or
// digits, set on the Setup page, or the chip's own 4 hex digits from its MAC address if none is set.
#define WIFI_SSID_PREFIX "PixelDrift-"
constexpr uint8_t  WIFI_SUFFIX_CHARS = 4;
constexpr uint8_t  WIFI_SUFFIX_LEN   = WIFI_SUFFIX_CHARS + 1;   // including the terminating 0
constexpr uint8_t  WIFI_PASS_MIN   = 8;     // WPA2 passwords are 8 to 63 characters
constexpr uint8_t  WIFI_PASS_MAX   = 63;
constexpr uint8_t  WIFI_PASS_LEN   = WIFI_PASS_MAX + 1;   // including the terminating 0
constexpr uint8_t  PIN_NONE        = 0xFF;   // no pin: an Unassigned LED output (off), or no power switch
constexpr uint8_t  PROFILE_NAME_LEN = 25;    // including the terminating 0
constexpr uint8_t  MAX_PROFILES     = 8;

constexpr uint16_t POWER_LIMIT_MAX_MA = 20000;   // highest power.limitMa (0 = no limit)
constexpr uint16_t POWER_BOARD_MAX_MA = 1000;    // highest power.boardMa
constexpr uint8_t  BATTERY_CELLS_MIN  = 2;       // battery.cells: 0 = worked out from the voltage, else 2..4
constexpr uint8_t  BATTERY_CELLS_MAX  = 4;
constexpr uint16_t BATTERY_CUTOFF_MIN_MV = 3000; // battery.cellCutoffMv range (a LiPo cell)
constexpr uint16_t BATTERY_CUTOFF_MAX_MV = 3800;
constexpr uint16_t BATTERY_CAL_ONE    = 10000;   // battery.cal for no correction (parts per 10000)
constexpr uint16_t BATTERY_CAL_MIN    = 9000;    // so the correction stays within +/-10%
constexpr uint16_t BATTERY_CAL_MAX    = 11000;
constexpr uint8_t  UG_SWITCH_POSITIONS = 9;   // the most positions an underglow switch can have
constexpr uint8_t  UG_SPEED_MIN     = 1;     // underglow effect speed, slowest
constexpr uint8_t  UG_SPEED_MAX     = 10;    // fastest (5 is the speed the effects had before 1.6.0)

// Serial receiver (SBUS / Sanwa / iBUS) calibration limits, in receiver units. main.cpp ignores
// values outside RC_CAL_MIN..RC_CAL_MAX, and a channel needs some travel to map anything.
// The limits cover all three receivers: SBUS sends 16..1968 (11 bits), Sanwa SSL 200..2500 (a real
// Sanwa radio's throttle reaches about 258 at full brake; the decoder accepts 100..2500), and iBUS
// microseconds, 1000..2000 at normal travel and further with extended end points.
// The RC page's bars and learning use each receiver's own limits.
constexpr uint16_t RC_CAL_MIN      = 16;
constexpr uint16_t RC_CAL_MAX      = 2500;
constexpr uint16_t RC_SBUS_CAL_MAX  = 1968;
constexpr uint16_t RC_SANWA_CAL_MIN = 200;
constexpr uint16_t RC_SANWA_CAL_MAX = 2500;
constexpr uint16_t RC_IBUS_CAL_MIN  = 500;
constexpr uint16_t RC_IBUS_CAL_MAX  = 2500;
// iBUS's factory range, used when a channel's range doesn't fit iBUS (e.g. SBUS's after a switch)
constexpr uint16_t RC_IBUS_DEFAULT_LOW  = 1000;
constexpr uint16_t RC_IBUS_DEFAULT_HIGH = 2000;
constexpr uint16_t RC_CAL_MIN_SPAN = 100;
constexpr uint16_t RC_CAL_DEFAULT_LOW  = 192;
constexpr uint16_t RC_CAL_DEFAULT_HIGH = 1792;
constexpr uint8_t  RC_DEADBAND_MAX     = 30;   // % of travel

// PWM receiver calibration, in microseconds, for its four inputs. Stored as throttle (CH2), steering (CH1),
// aux 1 (CH3), aux 2 (CH4): the first three are in the order older config.json files have them.
constexpr uint8_t  RC_PWM_INPUTS       = 4;
constexpr uint8_t  RC_PWM_AUX          = 2;   // a PWM receiver's aux inputs: CH3 is AUX1, CH4 is AUX2
constexpr uint16_t RC_PWM_CAL_MIN      = 800;
constexpr uint16_t RC_PWM_CAL_MAX      = 2200;
constexpr uint16_t RC_PWM_CAL_MIN_SPAN = 100;
constexpr uint16_t RC_PWM_DEFAULT_LOW  = 1000;
constexpr uint16_t RC_PWM_DEFAULT_HIGH = 2000;

// Boards with only two PWM wires (the PixelDrift carrier PCB): throttle is always the first wire, and
// config.json's rc.pwmWire2 says what the second carries. Other boards have all four inputs and ignore it.
enum PwmWire2 : uint8_t {
    PWM_WIRE2_STEERING,   // CH1 steering (the factory default)
    PWM_WIRE2_AUX1,       // Aux 1: a switch or knob, set under Switches and knobs like CH3 on a 4-wire board
    NUM_PWM_WIRE2
};

struct Hsv {
    uint8_t h;
    uint8_t s;
    uint8_t v;
};

// Named colours. One per CHSV global at the top of main.cpp; lamps refer to these by slot,
// so changing "headlight" changes every lamp that uses it (same as editing headlightColor today).
enum ColourSlot : uint8_t {
    COL_OFF,
    COL_HEADLIGHT,
    COL_HIGHBEAM,
    COL_SIDELIGHT,
    COL_DRL,
    COL_REVERSE,
    COL_TURN,
    COL_FOG,
    COL_HAZARD_FRONT,
    COL_HAZARD_REAR,
    COL_BRAKE,
    COL_BRAKE_DIM,
    COL_EXHAUST,
    COL_UNDERGLOW_1,
    COL_UNDERGLOW_2,
    COL_UNDERGLOW_MAN,
    COL_SPEC_IDLE,       // spectator lights: the whole bar while the throttle is idle
    COL_SPEC_THROTTLE,   // spectator lights: the bar while on the throttle (and every LED on turbo)
    COL_SPEC_BRAKE,      // spectator lights: the bar while braking
    NUM_COLOUR_SLOTS
};

// Same order as LampType in main.cpp (checked there with static_asserts).
enum LampKind : uint8_t {
    KIND_HEADLIGHT,
    KIND_SIDELIGHT,
    KIND_BRAKELIGHT,
    KIND_REVERSELIGHT,
    KIND_TURN_LEFT,
    KIND_TURN_RIGHT,
    KIND_EXHAUST,
    KIND_FOGLIGHT,
    KIND_OTHER,
    KIND_STATUS,        // shows the controller's state (see StatusLedConfig), not a car light
    NUM_LAMP_KINDS
};

enum LedOutputId : uint8_t {
    OUT_CAR_RGB,
    OUT_UNDERGLOW,
    OUT_CAR_RGBW,
    OUT_SPECTATOR,       // the spectator light bar (throttle / brake meter), its own strip
    NUM_LED_OUTPUTS
};

// Single-wire (clockless) LED chips. config.json stores the name, so new ones go anywhere, but
// keep the first three where they are. Chips with the same timing share a FastLED driver: see
// addLedsOnPin() in main.cpp. Whether a strip is RGB or RGBW comes from the output it's on
// (OUT_CAR_RGBW), not from the chip.
enum LedChip : uint8_t {
    CHIP_WS2812B,
    CHIP_WS2812,
    CHIP_SK6812,        // RGB or RGBW
    CHIP_WS2813,        // 5 V, backup data line
    CHIP_WS2815,        // 12 V, backup data line
    CHIP_WS2811,        // 800 kHz, usually 12 V strips with one chip per 3 LEDs
    CHIP_WS2811_400,    // WS2811 in its 400 kHz mode
    CHIP_WS2814,        // RGBW, 12 / 24 V
    CHIP_APA104,
    CHIP_APA106,        // 5 mm / 8 mm through-hole LEDs
    CHIP_PL9823,        // 5 mm / 8 mm through-hole LEDs
    CHIP_SM16703,
    NUM_LED_CHIPS
};

enum ColourOrder : uint8_t {
    ORDER_RGB,
    ORDER_RBG,
    ORDER_GRB,
    ORDER_GBR,
    ORDER_BRG,
    ORDER_BGR,
    NUM_COLOUR_ORDERS
};

// Names used in config.json, and in main.cpp's *_LED_CHIPSET / *_LED_COLOR_ORDER defines.
// Index = enum value.
inline constexpr const char* LED_CHIP_NAMES[NUM_LED_CHIPS] = {
    "WS2812B", "WS2812", "SK6812", "WS2813", "WS2815", "WS2811", "WS2811_400", "WS2814",
    "APA104", "APA106", "PL9823", "SM16703" };
inline constexpr const char* COLOUR_ORDER_NAMES[NUM_COLOUR_ORDERS] = { "RGB", "RBG", "GRB", "GBR", "BRG", "BGR" };

constexpr bool namesEqual(const char* a, const char* b) {
    while (*a != '\0' && *a == *b) { a++; b++; }
    return *a == *b;
}

// Name -> enum, for turning main.cpp's chipset / colour order defines into config values.
// Unknown names return `fallback`. constexpr, so main.cpp can reject a bad define at compile time.
constexpr uint8_t ledChipFromName(const char* name, uint8_t fallback) {
    for (uint8_t i = 0; i < NUM_LED_CHIPS; i++) {
        if (namesEqual(name, LED_CHIP_NAMES[i])) return i;
    }
    return fallback;
}
constexpr uint8_t colourOrderFromName(const char* name, uint8_t fallback) {
    for (uint8_t i = 0; i < NUM_COLOUR_ORDERS; i++) {
        if (namesEqual(name, COLOUR_ORDER_NAMES[i])) return i;
    }
    return fallback;
}

enum RcProtocol : uint8_t {
    RC_PROTO_SBUS,
    RC_PROTO_SANWA,
    RC_PROTO_PWM,
    RC_PROTO_IBUS,      // FlySky iBUS (added last, so the others keep their numbers)
    NUM_RC_PROTOCOLS
};

enum AuxFunction : uint8_t {
    AUX_FN_NONE,
    AUX_FN_LIGHTS,      // main lights on / off
    AUX_FN_HIGH_BEAM,   // flash the high beams
    AUX_FN_UNDERGLOW,   // underglow mode / effect select
    AUX_FN_UNDERGLOW_HUE, // knob: the Knob colour's hue, or the underglow brightness (underglow.knobBrightness); positions not used
    AUX_FN_SPECTATOR,   // spectator lights on / off
    NUM_AUX_FUNCTIONS
};

// What the underglow shows. Each position of an underglow switch picks one ("underglow.switch" in
// config.json), and "underglow.noSwitch" is the one used when no channel is an underglow switch.
// config.json stores the name, so new ones can go anywhere.
enum UnderglowFx : uint8_t {
    UGFX_OFF,
    UGFX_SOLID1,        // the whole underglow in Underglow 1
    UGFX_SOLID2,        // the whole underglow in Underglow 2
    UGFX_KNOB,          // the Knob colour, its hue from the underglow knob if one is mapped (and set to hue)
    UGFX_DIMMER,        // the Knob colour; steering right brightens, left dims (underglow.brightness)
    UGFX_COMET,         // comets in Underglow 1 chase down both sides
    UGFX_RAINBOW,       // a rainbow marching along
    UGFX_RAINBOW_WAVE,  // a rainbow swinging back and forth
    UGFX_FADE2,         // Underglow 1 at the front blending to Underglow 2 at the back
    UGFX_CYCLE,         // the whole underglow slowly cycling through the colours (Underglow 1's saturation)
    NUM_UG_FX
};

constexpr uint8_t LAMP_POS_MAX    = 100;   // a lamp's place on the page's car view, 0..100 each way
constexpr uint8_t LAMP_NOT_PLACED = 0xFF;  // the page places it from its type and name instead

struct Lamp {
    char    name[LAMP_NAME_LEN];
    uint8_t kind;       // LampKind
    uint8_t running;    // ColourSlot shown in normal driving
    uint8_t function;   // ColourSlot shown while the lamp is doing its job
    uint8_t dark;       // ColourSlot shown with the lights off
    // Where the settings page draws the lamp on its car view, as a percentage across (x, left to
    // right) and along (y, front to back). Only the page uses it. LAMP_NOT_PLACED if it hasn't been
    // placed there, which is "pos" left out in config.json.
    uint8_t x = LAMP_NOT_PLACED;
    uint8_t y = LAMP_NOT_PLACED;
};

struct LedOutput {
    uint8_t  pin;       // GPIO number, from the board's list (see BoardPins)
    uint8_t  chip;      // LedChip
    uint8_t  order;     // ColourOrder
    uint16_t count;     // OUT_CAR_RGB is always lampCount - RGBW count (fixed up on load)
    // Current one LED draws with every channel at full (all of R, G, B, and W on the RGBW output),
    // in mA, for the power limit. 0 leaves this output out of the estimate. "mA" in config.json.
    uint8_t  maPerLed;
};

// The pins this board can use for LED outputs and the LED power switch. main.cpp fills this
// in from its board pin list and passes it to configSetBoardPins() before configBegin().
// configValidate() then makes sure the power switch, and every output that has LEDs, is on
// its own usable pin. An output whose pin is PIN_NONE ("Unassigned" on the Setup page) is left
// alone: it stays off and frees its pin for another output (e.g. to swap two outputs' pins on a
// board with only as many pins as outputs). A pin that isn't usable or is already taken goes back
// to its build default, or to PIN_NONE (unassigned) if that is taken too. Earlier ones win, in this order: the power
// switch, then the outputs in LedOutputId order. A board with no LED power switch (hasLedPower
// false) always has ledPowerPin PIN_NONE, so a profile or import from another board can't put
// one on an LED pin.
struct BoardPins {
    const uint8_t*     usable = nullptr;      // GPIOs that can drive LEDs or the power switch
    const char* const* labels = nullptr;      // name on the board for each, "" if it's just the GPIO number
    uint8_t            usableCount = 0;
    const uint8_t*     pwmInputs = nullptr;   // GPIOs a PWM receiver uses (throttle, steering, aux 1, aux 2):
    const char* const* pwmLabels = nullptr;   // the name of each on the board, for the page
    uint8_t            pwmInputCount = 0;     // taken from the LEDs only while rc.protocol is PWM
    bool               pwmWire2Choice = false;   // two wires only: pwmInputs is throttle, then the wire rc.pwmWire2 assigns
    uint8_t            defaultPowerPin = PIN_NONE;
    bool               hasLedPower = true;    // false: the board has no LED power switch
    uint8_t            defaultOutputPin[NUM_LED_OUTPUTS] = { PIN_NONE, PIN_NONE, PIN_NONE, PIN_NONE };
    uint8_t            onboardLedPin = PIN_NONE;   // the board's own RGB LED (WS2812), if it has one
    uint8_t            batterySensePin = PIN_NONE; // battery voltage divider (BATT_VOLTAGE_LVC builds), if it has one
};

// aux[0] is AUX1 (CH4) ... aux[4] is AUX5 (CH8). If two channels have the same function,
// the lower one is used. Channels the receiver setup doesn't have are ignored. A PWM receiver's
// CH3 and CH4 inputs are AUX1 and AUX2, so they use aux[0] and aux[1].
struct AuxChannel {
    uint8_t function;   // AuxFunction
    uint8_t positions;  // switch positions, 2..9
};

// Which lamp types flash with the hazards. Lamps at the front flash the Hazard front colour and
// lamps at the back the Hazard rear colour (see lampAtRear()). "hazardLamps" in config.json.
struct HazardLamps {
    bool sidelights;      // SIDELIGHT lamps
    bool turnSignals;     // TURN_LEFT and TURN_RIGHT lamps (both sides flash together)
    bool reverse;         // REVERSELIGHT lamps
};

// Read at runtime, so they can be switched on and off without a reboot.
struct Features {
    bool turnSignals;     // flash the TURN_LEFT / TURN_RIGHT lamps when steering
    bool fogLamps;        // nothing uses this yet (FOGLIGHT lamps only show Running / Dark colours)
    bool neons;           // light the underglow (its length, outputs[OUT_UNDERGLOW].count, is set at boot)
    bool hazards;         // flash the hazardLamps types after the idle timeout
    HazardLamps hazardLamps;
    bool hidHeadlights;   // headlights fade up to full brightness, then settle (HID style)
    bool spectator;       // light the spectator bar (its length, outputs[OUT_SPECTATOR].count, is set at boot)
};

struct Timings {
    uint32_t hazardIdleMs;
    uint32_t hazardBlinkMs;
    uint32_t turnBlinkMs;
    uint32_t lightsIdleOffMs;
    uint8_t  turboTrigger;      // throttle % that counts as turbo
    uint8_t  specFullPct;       // spectator lights: throttle / brake % where the bar starts flashing
    uint8_t  specTurboPct;      // spectator lights: throttle % where every LED flashes ("on turbo")
    uint16_t specFlashMs;       // spectator lights: how fast those flash (on for this long, off for this long)
};

struct RcConfig {
    uint8_t    protocol;        // RcProtocol
    uint8_t    channels;        // 3..8
    uint16_t   low[MAX_RC_CHANNELS];   // calibration: channel reading at full low / full high
    uint16_t   high[MAX_RC_CHANNELS];
    uint16_t   pwmLow[RC_PWM_INPUTS];  // PWM receiver calibration (us): throttle, steering, aux 1, aux 2
    uint16_t   pwmHigh[RC_PWM_INPUTS];
    uint8_t    pwmWire2;        // PwmWire2: what a 2-wire board's second PWM wire is (steering or Aux 1). Live.
    uint8_t    throttleDeadband;   // % of travel either side of neutral that reads as 0 (0..RC_DEADBAND_MAX)
    uint8_t    steeringDeadband;
    // Measure throttle and steering neutral from the first frames / pulses at power-up (true, the
    // factory default). Off: the centre saved from the last measure is used (see boot_info.h), or the
    // middle of the range (serial) / 1500 us (PWM) if none is saved. Saving ranges on the RC page
    // still measures it. Read at power-up.
    bool       learnCentre;
    // Reverse a channel's direction, applied after calibration so everything that reads it (steering,
    // throttle, the aux switches) sees the corrected direction. Indexed by channel: CH1 steering, CH2
    // throttle, CH3 gyro, CH4..CH8 AUX1..AUX5. A PWM receiver uses CH1 for its steering input, CH2 for
    // its throttle input, and AUX1 / AUX2's (CH4 / CH5's) for its CH3 / CH4 aux inputs, so an aux job
    // keeps its direction when the receiver type changes. Live: no reboot needed.
    bool       reverse[MAX_RC_CHANNELS];
    AuxChannel aux[NUM_AUX];
};

// How the underglow looks. Its colours are colour slots (COL_UNDERGLOW_1, _2 and _MAN, which the
// page calls "Knob colour"); these pick what it does with them. Read at runtime, no reboot needed.
struct UnderglowConfig {
    uint8_t sw[UG_SWITCH_POSITIONS];   // UnderglowFx for each position of the underglow switch
    uint8_t noSwitch;                  // UnderglowFx when no channel is an underglow switch
    uint8_t brightness;                // every effect's brightness, 0..255; the Steering dimmer moves it.
                                       // Capped by Config::underglowMaxBrightness.
    uint8_t speed;                     // UG_SPEED_MIN..UG_SPEED_MAX, for every moving effect
    bool    knobBrightness;            // the underglow knob (AUX_FN_UNDERGLOW_HUE) sets the brightness
                                       // instead of the Knob colour's hue ("knob": "brightness" / "hue")
};

struct WifiConfig {
    // The end of the network name, after "PixelDrift-": up to 4 letters or digits (config.json
    // "wifi.suffix"). Empty = the chip's own 4 hex digits from the MAC address. An older config.json's
    // whole "wifi.ssid" is turned into one of these when it's read (see configFromJson()).
    char     suffix[WIFI_SUFFIX_LEN];
    char     password[WIFI_PASS_LEN];  // empty = open network
    uint16_t apWindowS;                // turn Wi-Fi off after this long with no phone connected
};

// How the settings page looks. Kept with the board, like the Wi-Fi settings, so loading a profile
// doesn't move the page around.
struct PageConfig {
    bool menuTop;   // the menu bar (Status, Lamps, Colours, RC, Setup) at the top instead of the bottom
};

// The LED power limit ("power" in config.json). Before every frame is sent, main.cpp works out the
// current it would draw from the colours (each output's maPerLed, the board, ~1 mA per LED idle) and
// dims the frame to stay under limitMa. Kept with the board, like the Wi-Fi settings, because it's
// about the power supply, not the car: loading a profile doesn't change it. Live: no reboot needed.
struct PowerConfig {
    uint16_t limitMa;    // what the 5 V supply for the LEDs and the board can give; 0 = no limit
    uint16_t boardMa;    // the ESP32 board itself, Wi-Fi on
    bool     carFirst;   // over the limit: dim the underglow and spectator bar first, the car lamps last
};

// Which code sends the LED data ("ledDriver" in config.json): PixelDrift's own RMT driver (led_rmt.h) on
// the ESP32-S3, FastLED's on other chips. Fixed by the build since 1.12.0; the key is still written, so
// exports load in older firmware, and configValidate() sets it to the build's driver.
enum LedDriver : uint8_t {
    LED_DRIVER_PIXELDRIFT,
    LED_DRIVER_FASTLED,
    NUM_LED_DRIVERS
};

// The status LED: any lamp of type STATUS shows how the controller is doing (driving, Wi-Fi waiting
// for a phone, phone joined, no receiver signal, power limit dimming, firmware update) instead of its
// colours. "statusLed" in config.json. Live: no reboot needed.
constexpr uint8_t STATUS_BRIGHTNESS_MIN = 5;
struct StatusLedConfig {
    uint8_t brightness;   // 5..255, its own level: not dimmed by maxBrightness
};

// The board's own RGB LED (the ESP32-S3 SuperMini has a WS2812 on GPIO48; BoardPins.onboardLedPin).
// It can show the status LED too, with or without a status lamp on the strip, at statusLed.brightness.
// It's on the board's 3.3 V, not behind the LED power switch, so it shows with the LED power off.
// Needs PixelDrift's own LED driver. Kept with the board, like the Wi-Fi settings: loading a profile
// doesn't change it. "onboardLed" in config.json. Live: no reboot needed.
struct OnboardLedConfig {
    bool    status;   // show the status LED on it (off = dark)
    uint8_t order;    // ColourOrder the LED takes its bytes in (the SuperMini's is GRB)
};

// The battery monitor and low-voltage cutoff ("battery" in config.json), on boards that measure the
// battery (BoardPins.batterySensePin; see battery.h). Kept with the board, like the power limit:
// loading a profile doesn't change it. Live: no reboot needed.
struct BatteryConfig {
    bool     cutoff;        // below cellCutoffMv a cell: lights off, then deep sleep until power-cycled
    uint8_t  cells;         // 0 = worked out from the voltage when the battery is connected, else 2..4
    uint16_t cellCutoffMv;  // per cell, BATTERY_CUTOFF_MIN_MV..BATTERY_CUTOFF_MAX_MV
    uint16_t cal;           // reading correction in parts per 10000 (BATTERY_CAL_ONE = none), from a meter
};

struct Config {
    uint16_t   schema;
    uint8_t    ledPowerPin;
    uint8_t    maxBrightness;          // global cap, 0..255
    uint8_t    underglowMaxBrightness;
    LedOutput  outputs[NUM_LED_OUTPUTS];
    Hsv        colours[NUM_COLOUR_SLOTS];
    uint8_t    lampCount;
    Lamp       lamps[MAX_LAMPS];
    Features   features;
    Timings    timings;
    RcConfig   rc;
    UnderglowConfig underglow;
    WifiConfig wifi;
    PageConfig page;
    PowerConfig power;
    BatteryConfig battery;
    StatusLedConfig statusLed;
    OnboardLedConfig onboardLed;
    uint8_t    ledDriver;              // LedDriver
    char       profile[PROFILE_NAME_LEN];   // the profile last loaded or saved, "" if none
};

extern Config config;

// Implemented in main.cpp: fills cfg from the USER CONFIGURABLE AREA (the factory defaults).
void configBuildDefaults(Config& cfg);

// Mounts LittleFS and loads /config.json. If the file is missing it is created from the
// build defaults. If it can't be parsed it is renamed to /config.bad.json, the defaults are
// used, and a fresh /config.json is written. Returns false only if LittleFS won't mount,
// in which case the build defaults are still loaded into `config`.
bool configBegin(Print& log);   // log = where to print status (main.cpp's Terminal)

bool configLoad();                 // re-read /config.json over the build defaults
bool configSave();                 // write `config` to /config.json (via a temp file)
void configFactoryReset();         // delete /config.json and go back to the build defaults

void configToJson(const Config& cfg, JsonDocument& doc);
void configFromJson(Config& cfg, JsonVariantConst root);   // missing keys keep their value
void configValidate(Config& cfg);  // clamp ranges and fix up derived values
// Keeps only the letters and digits of a Wi-Fi name end, at most WIFI_SUFFIX_CHARS of them (the first ones)
void wifiTidySuffix(const char* in, char* out);
// Turns a whole network name from an older config.json into a Wi-Fi name end (see config.cpp)
void wifiSuffixFromSsid(const char* ssid, char* out);

// True if going from `running` to `next` changes something that is only read at power-up:
// the LED power switch pin, an LED output's pin, chipset or length, the number of lamps, the
// receiver type or channel count, the Wi-Fi name or password, or the LED driver. Everything else is live.
bool configNeedsReboot(const Config& running, const Config& next);
void configPrintSummary(Print& out);

// True if a lamp is at the back of the car, false if it's at the front. Same rule as the settings
// page's car view: its place on the car if it has one (the back half), else its name (LF_ / RF_ /
// LR_ / RR_ at the start, or FRONT, REAR or BACK in it), else its type (brake and reverse lights
// are at the back, everything else at the front).
bool lampAtRear(const Lamp& lamp);
// True if the lamp's type is one of the types picked to flash with the hazards
bool lampFlashesWithHazards(const Config& cfg, const Lamp& lamp);

const char* colourSlotName(uint8_t slot);
const char* lampKindName(uint8_t kind);
const char* auxFunctionName(uint8_t fn);
const char* ledOutputName(uint8_t id);
const char* rcProtocolName(uint8_t protocol);
const char* ledDriverName(uint8_t driver);
const char* underglowFxName(uint8_t fx);
uint8_t underglowFxFromName(const char* name);  // NUM_UG_FX if there's no such effect
uint8_t colourSlotFromName(const char* name);   // NUM_COLOUR_SLOTS if there's no such colour
uint8_t outputFromName(const char* name);       // NUM_LED_OUTPUTS if there's no such output

// What the settings page can choose from (GET /api/board): this board's LED pins, the ones a PWM
// receiver would take, the config.json names for each list, and the limits.
void configDescribe(JsonObject out);

// Profiles: named copies of the settings, so one board can be set up for several cars or bodies.
// Each is a file (/profile1.json .. /profile8.json) holding everything except the Wi-Fi, page,
// power limit, battery and LED driver settings, which stay with the board. A factory reset keeps them. Names are matched ignoring case.
// Each call returns nullptr if it worked, or why it didn't, in words for the page.
struct ProfileList {
    uint8_t count = 0;
    char    names[MAX_PROFILES][PROFILE_NAME_LEN];
};
void profileList(ProfileList& out);                          // in slot order
// The same, most recently loaded or saved first. Ones not used since this list began (on a board
// that had profiles before it) come after, in slot order.
void profileRecent(ProfileList& out);
const char* profileSave(const Config& cfg, const char* name);   // replaces one with the same name
// Replaces `cfg` with the build defaults and then the profile, keeping cfg's Wi-Fi, page, power and LED driver settings, and
// validates it. cfg.profile becomes the profile's name. If it fails, cfg is left as it was.
const char* profileLoad(const char* name, Config& cfg);
const char* profileDelete(const char* name);
// A profile name as it's saved: no spaces at either end, cut to fit. False if nothing is left.
bool profileTidyName(const char* in, char out[PROFILE_NAME_LEN]);

void configSetBoardPins(const BoardPins& pins);   // call before configBegin()
// Writes a pin's name for logs, e.g. "D2 (GPIO3)", "GPIO3" or "none".
void pinName(uint8_t pin, char* buf, size_t len);

}  // namespace pixeldrift
