// ########################
// ### DO NOT EDIT THIS ###
// ########################

// Version MAJOR.MINOR.FIX, shown as "Build Ver x.x.x DD.MM.YYYY" on the welcome page and
// the Setup screen, and sent in GET /api/status. Bump it in every PR (see CONTRIBUTING.md):
//   FIX   a bug fix or small tweak, no new feature
//   MINOR a new feature or setting (FIX goes back to 0)
//   MAJOR a breaking change, e.g. old config.json or profiles no longer load (MINOR and FIX go to 0)
// The build date comes from tools/build_date.py at build time.
#define VERSION_MAJOR 1
#define VERSION_MINOR 24
#define VERSION_FIX 27

#include <Arduino.h>
#define FASTLED_INTERNAL //Supress FastLED pragma warning
#include <FastLED.h>
#include "config.h"   // runtime config (config.json on LittleFS)
#include "web.h"      // Wi-Fi access point and the settings page
#include "ota.h"      // firmware updates over Wi-Fi
#include "led_rmt.h"  // PixelDrift's own RMT LED driver (ESP32-S3)
#include "battery.h"  // battery monitor and low-voltage cutoff (BATT_VOLTAGE_LVC)
#include "boot_info.h"  // why the car started, and the throttle/steering centre kept across restarts

// #define DEBUG_PRINT

#define VERSION_TEXT_(x) #x
#define VERSION_TEXT(x) VERSION_TEXT_(x)
#define FIRMWARE_VERSION VERSION_TEXT(VERSION_MAJOR) "." VERSION_TEXT(VERSION_MINOR) "." VERSION_TEXT(VERSION_FIX)
extern const char BUILD_DATE[];  // "DD.MM.YYYY", src/build_date.cpp

// Marks this firmware for updates over Wi-Fi (src/ota.cpp): an update is only installed if it
// carries a tag like this one with the same board name, so a SuperMini can't be given XIAO firmware.
#if defined (BOARD_SEEED_XIAO_ESP32S3)
    #define FIRMWARE_BOARD "xiao_esp32s3"
#elif defined (BOARD_SEEED_XIAO_ESP32C3)
    #define FIRMWARE_BOARD "xiao_esp32c3"
#elif defined (BOARD_ESP32_S3_SUPER_MINI)
    #define FIRMWARE_BOARD "esp32s3_supermini"
#elif defined (BOARD_PIXELDRIVT_REV_1_0)
    #define FIRMWARE_BOARD "pixeldrift_rev-1_0"
#else
    #define FIRMWARE_BOARD "unknown"
#endif
extern const char FIRMWARE_TAG[] = "PDFW1:" FIRMWARE_BOARD ";" FIRMWARE_VERSION ";";

#if defined (ESP32)
    #include <HardwareSerial.h>
    // #define SAVE_DATA
    #if defined (BOARD_SEEED_XIAO_ESP32S3)
        // HardwareSerial & Terminal = Serial0; 
        HWCDC & Terminal = Serial;
        HardwareSerial & RX_BUS   = Serial0;    
    #elif defined (BOARD_SEEED_XIAO_ESP32C3)
        HardwareSerial & Terminal = Serial0; 
        HardwareSerial & RX_BUS   = Serial1;
    #elif defined (BOARD_ESP32_S3_SUPER_MINI)
        HWCDC & Terminal = Serial; 
        HardwareSerial & RX_BUS   = Serial0; 
    #elif defined (BOARD_PIXELDRIVT_REV_1_0)
        HWCDC & Terminal = Serial; 
        HardwareSerial & RX_BUS   = Serial0;         
    #endif
#endif


// #####################################
// ###### USER CONFIGURABLE AREA #######
// #####################################

/* #### Where settings come from #### */
/*
Settings are stored on the board in config.json, which the web page edits. This file only sets the
factory defaults: they're used on the first boot, and after a factory reset from the web page.
While CONFIG_FROM_SOURCE is defined, config.json is rebuilt from this file at every boot instead, so
editing colours, timings etc. here and flashing works as it used to, but changes made on the web page
(including the receiver type and loading a profile) only last until the car is switched off.
*/
// #define CONFIG_FROM_SOURCE

/* #### Pick the features to include #### */
/*
TURNSIGNALS, FOGLAMPS, HAZARDS and HEADLIGHT_HID are the factory defaults for config.json's feature
switches, which the web page can turn on and off. TURNSIGNALS and FOGLAMPS also add the lamps wrapped
in IF_TURNSIGNALS() / IF_FOGLAMPS() to the default lamp list in CAR_LAMPS.
NEONS is the factory default for the underglow switch. With it defined, the default underglow length is
NUM_OF_UNDERGLOW (the UnderGlowLamps list below); without it, the default is no underglow.
SPEC_LIGHTS is the factory default for the spectator lights switch. With it defined, the default
spectator bar length is NUM_OF_SPEC (see "Spectator lights" below); without it, there is no bar.
*/
#define TURNSIGNALS
// #define FOGLAMPS
#define NEONS
#define SPEC_LIGHTS
#define HAZARDS
#define HEADLIGHT_HID

/* #### Define Colors #### */
CHSV headlightColor = CHSV(171, 150, 150);
CHSV highbeamColor = CHSV(171, 150, 255);
CHSV sidelightColor = CHSV(171, 45 , 128);
CHSV DRLColor = CHSV(32, 255, 128);
CHSV reverselightColor = CHSV(128, 0, 75);
CHSV turnSignalColor = CHSV(64, 255, 145);
const uint32_t turnSignalBlinkIntervalMs = 1000;  // Time spent in each on / off phase of the flash
CHSV fogLightColor = CHSV(70, 250, 255);
CHSV hazardFrontColor = CHSV(20, 255, 255);   // Hazard lamps at the front of the car
CHSV hazardRearColor = CHSV(20, 255, 80);    // Hazard lamps at the back of the car
// Which lamp types flash with the hazards (the settings page can change these). A lamp is at the
// front or the back from its place on the page's car view, its name (LF_, RR_, FRONT, REAR...) or
// its type; see pixeldrift::lampAtRear() in config.cpp.
const bool hazardsFlashSidelights = true;
const bool hazardsFlashTurnSignals = false;
const bool hazardsFlashReverse = true;
const uint32_t hazardIdleTimeoutMs = 30000;   // No throttle input for this long before hazards start
const uint32_t hazardBlinkIntervalMs = 500;   // Time spent in each on / off phase of the flash

CHSV brakelightColor = CHSV(0, 255, 255);
CHSV brakelightDimColor = CHSV(0, 255, 55);
CHSV exhaustLampColor = CHSV(20, 255, 50);
// Underglow (used when the underglow feature is on). The settings page's Lamps screen changes these.
// The colours' hue and saturation are used; every effect's brightness is UG_BRIGHTNESS.
const uint8_t UG_MAX_BRIGHTNESS = 100; //with 50 UG LEDs this = 100ma. 255 = 500ma!
const uint8_t UG_BRIGHTNESS = 100;     // every effect's brightness (the Steering dimmer moves it), capped at UG_MAX_BRIGHTNESS
const uint8_t UG_SPEED = 5;            // how fast the effects move, 1 (slow) to 10 (fast)

CHSV underglowColor1 = CHSV(140, 255, 100);    // Solid, Comet, the front of Two-colour fade (its saturation for Colour cycle)
CHSV underglowColor2 = CHSV(64, 255, 100);     // Solid 2, the back of Two-colour fade
CHSV underglowColorMan = CHSV(64, 255, 100);   // "Knob colour": Knob colour and Steering dimmer; the underglow knob can set its hue
// The underglow knob (AUX4 below) turns the Knob colour's hue (false), or every effect's brightness (true)
const bool UG_KNOB_BRIGHTNESS = false;

// The effect for each position of the underglow switch (AUX3 below), and the one used when no channel
// is an underglow switch (or with a PWM receiver). The effects are listed in pixeldrift::UnderglowFx (config.h).
const pixeldrift::UnderglowFx UG_SWITCH[pixeldrift::UG_SWITCH_POSITIONS] = {
    pixeldrift::UGFX_OFF, pixeldrift::UGFX_SOLID1, pixeldrift::UGFX_KNOB, pixeldrift::UGFX_COMET,
    pixeldrift::UGFX_RAINBOW, pixeldrift::UGFX_RAINBOW_WAVE, pixeldrift::UGFX_KNOB, pixeldrift::UGFX_DIMMER,
    pixeldrift::UGFX_OFF
};
const pixeldrift::UnderglowFx UG_NO_SWITCH = pixeldrift::UGFX_SOLID1;

/*
Spectator lights (used when the spectator lights feature is on): a short bar of LEDs on its own
output that shows the crowd how hard the car is on the throttle or the brake.
  Idle:      every LED shows specIdleColor (blue).
  Throttle:  the first LED turns specThrottleColor (green), and the bar fills in steps up to
             SPEC_FULL_PCT. From there every LED is lit and the last one flashes quickly.
  Brake:     the same, filling with specBrakeColor (red). From SPEC_FULL_PCT brake every other
             LED (the 1st, 3rd, 5th...) flashes quickly and the ones between stay lit.
  Turbo:     past SPEC_TURBO_PCT throttle the whole bar flashes green.
  Lights off: the bar goes dark with the main lights, or with the spectator RC switch if an
             aux channel is set to "Spectator lights on / off" on the RC page.
With 5 LEDs and SPEC_FULL_PCT at 80, each LED is 20% of throttle.
*/
#define NUM_OF_SPEC 5                  // LEDs in the bar (1 to pixeldrift::MAX_SPECTATOR)
#define SPEC_LED_CHIPSET WS2812B
#define SPEC_LED_COLOR_ORDER GRB
CHSV specIdleColor = CHSV(160, 255, 150);
CHSV specThrottleColor = CHSV(96, 255, 150);
CHSV specBrakeColor = CHSV(0, 255, 150);
const uint8_t SPEC_FULL_PCT = 80;      // throttle / brake % where the bar is full and starts flashing
const uint8_t SPEC_TURBO_PCT = 95;     // throttle % where the whole bar flashes ("on turbo")
const uint16_t SPEC_FLASH_MS = 60;     // time spent in each on / off phase of the quick flash

/* Step 1: #### Define LEDs and Colors #### */
/*
This list is the factory default lamp layout. It is copied into config.json (at every boot while
CONFIG_FROM_SOURCE is on), and the lights are driven from config.json's copy, so the web page can
rename lamps and change their type and colours straight away. Adding or removing lamps, or changing
how many are on the RGBW output, takes effect after a reboot.
Each lamp has a name (any unique name you like), a type, and a colour for each light mode:
    Running  - lights on, normal driving
    Function - the lamp is doing its job (high beams on, braking, reversing, indicating...)
    Dark     - lights off

The code works on lamp TYPES, never on names, so you can have as many lamps of each type as you like
(e.g. two or four headlights). Lamp types and what turns on their Function colour:
    HEADLIGHT    - fades in when the lights come on. Function: high beams (AUX2)
    SIDELIGHT    - can flash with the hazards. Function: not used yet
    BRAKELIGHT   - Function: braking
    REVERSELIGHT - can flash with the hazards. Function: reversing
    TURN_LEFT    - Function: flashing while turning left (when the turn signals feature is on). Can flash with the hazards
    TURN_RIGHT   - Function: flashing while turning right (when the turn signals feature is on). Can flash with the hazards
    EXHAUST      - Function: turbo flame effect (based on exhaustLampColor)
    FOGLIGHT     - Function: not used yet
    OTHER        - Running and Dark colours only
    STATUS       - the status LED: shows how the controller is doing instead of its colours (see
                   STATUS_LED_BRIGHTNESS below). Usually one spare LED at the end of a strip.

List every LED on the strip, including spare ones after the last lamp (as OTHER, all offColor, like the
SPARE_ lamps below). The controller only sends data for the LEDs in this list, so any LED past the end of it
is never set and can light up or flicker with stray data, often copying the last lamps in the list.
*/

// How many lamps, counting from the top of CAR_LAMPS, are on the RGBW output (RGBW_LED_PIN).
// The rest are on the RGB output (RGB_LED_PIN).

#define SET_NUM_OF_RGBW 0
const uint16_t NUM_OF_RGBW = SET_NUM_OF_RGBW;

//                    name               type           Running             Function            Dark
#define CAR_LAMPS(LAMP) \
    IF_TURNSIGNALS( LAMP(LF_TURN,          TURN_LEFT,     offColor,           turnSignalColor,    offColor) )   \
                    LAMP(LF_HEADLIGHT,     HEADLIGHT,     headlightColor,     highbeamColor,      offColor)     \
                    LAMP(LF_SIDELIGHT1,    SIDELIGHT,     sidelightColor,     DRLColor,           offColor)     \
                    LAMP(RF_SIDELIGHT1,    SIDELIGHT,     sidelightColor,     DRLColor,           offColor)     \
                    LAMP(RF_HEADLIGHT,     HEADLIGHT,     headlightColor,     highbeamColor,      offColor)     \
    IF_TURNSIGNALS( LAMP(RF_TURN,          TURN_RIGHT,    offColor,           turnSignalColor,    offColor) )   \
    IF_TURNSIGNALS( LAMP(RR_TURN,          TURN_RIGHT,    offColor,           turnSignalColor,    offColor) )   \
                    LAMP(RR_BRAKE,         BRAKELIGHT,    brakelightDimColor, brakelightColor,    offColor)     \
                    LAMP(RR_LICENSE_PLATE, REVERSELIGHT,  offColor,           reverselightColor,  offColor)     \
                    LAMP(LR_LICENSE_PLATE, REVERSELIGHT,  offColor,           reverselightColor,  offColor)     \
                    LAMP(LR_BRAKE,         BRAKELIGHT,    brakelightDimColor, brakelightColor,    offColor)     \
    IF_TURNSIGNALS( LAMP(LR_TURN,          TURN_LEFT,     offColor,           turnSignalColor,    offColor) )   \
                    LAMP(EXHAUST_1,        EXHAUST,       offColor,           exhaustLampColor,   offColor)     \
                    LAMP(EXHAUST_2,        EXHAUST,       offColor,           exhaustLampColor,   offColor)   

// Underglow LEDs. Only the count is used (NUM_OF_UNDERGLOW, the default underglow length while NEONS
// is defined). It must be even: the underglow is split into two equal sides.   

    enum UnderGlowLamps{        
        UNDERGLOW_CR1, //Always first in the Neons list
        UNDERGLOW_CR2,
        UNDERGLOW_CR3,
        UNDERGLOW_CR4,
        UNDERGLOW_CR5,
        UNDERGLOW_CR6,
        UNDERGLOW_CR7,
        UNDERGLOW_CR8,        

        NUM_OF_UNDERGLOW //This one is always last        
    };

/*
Chipset and colour order for each LED output. Like the rest of this area these are the factory
defaults: they are copied into config.json (at every boot while CONFIG_FROM_SOURCE is on), and the
outputs are set up from config.json's copy. Changing the chipset needs a reboot; the colour order is
applied in software, so it takes effect straight away once the web page can change it.
Chipsets: WS2812B, WS2812, SK6812, WS2813, WS2815, WS2811, WS2811_400 (WS2811 at 400 kHz),
WS2814, APA104, APA106, PL9823 or SM16703 (the list is LED_CHIP_NAMES in config.h). Any of them
works on the RGBW output; SK6812 and WS2814 are the usual RGBW chips.
Colour orders: RGB, RBG, GRB, GBR, BRG or BGR.
The default pin for each output is set per board further down (RGB_LED_PIN etc.). config.json can
move an output to any pin in that board's BOARD_LED_PINS list.
*/
#define RGB_LED_CHIPSET WS2812B
#define RGB_LED_COLOR_ORDER GRB

// #define RGBW_LED_CHIPSET WS2812
#define RGBW_LED_CHIPSET SK6812
#define RGBW_LED_COLOR_ORDER GRB

#define UG_LED_CHIPSET WS2812B
#define UG_LED_COLOR_ORDER GRB

/*
LED power limit. One 5 V supply (the BEC) feeds the LEDs and the board, so if the LEDs ask for more than
it can give, the 5 V sags and the board resets. Before every frame is sent, the firmware works out the
current it would draw from the colours and, if that's over LED_POWER_LIMIT_MA, dims the frame to fit.
  *_LED_MA:   one LED with every channel at full (R+G+B, and W on the RGBW output), in mA. About 55 for
              WS2812B, about 80 for SK6812 RGBW. 0 leaves that output out.
  BOARD_MA:   the ESP32 board itself with Wi-Fi on. Each LED also draws about 1 mA when dark.
  LED_POWER_CAR_FIRST: over the limit, dim the underglow and spectator bar first, then the car lamps.
These are factory defaults, changed on the Setup page. LED_POWER_LIMIT_MA 0 turns the limit off.
*/
#define LED_POWER_LIMIT_MA 2000
#define BOARD_MA 150
#define LED_POWER_CAR_FIRST true
#define RGB_LED_MA 55
#define RGBW_LED_MA 80
#define UG_LED_MA 55
#define SPEC_LED_MA 55

/*
LED driver: the code that sends the colours down the LED data lines. Fixed by the chip, not a setting:
  LED_DRIVER_PIXELDRIFT - PixelDrift's own RMT driver, on the ESP32-S3 (see led_rmt.h). Bigger RMT buffers,
                          strips sent two at a time, a cache-safe interrupt, and a late refill ends the frame
                          between LEDs instead of re-sending old data (the "colour 2 LEDs later" glitch).
  LED_DRIVER_FASTLED    - FastLED's own driver, on every other chip. Up to 1.11 the S3 could pick it on the
                          Setup page too; it's left out of S3 builds since 1.12.0 to save ~95 KB of flash
                          (one FastLED controller per pin and chip timing, 65 on the SuperMini).
configValidate() replaces this with the chip's driver if it's the other one.
*/
#define LED_DRIVER pixeldrift::LED_DRIVER_PIXELDRIFT

/*
Status LED. Any lamp of type STATUS shows how the controller is doing, at its own brightness (not dimmed by
the brightness cap). Most important first:
  Purple, fast flash   - firmware update arriving over Wi-Fi
  Red                  - the power limit is dimming the LEDs (held for 2 s after it stops)
  Orange               - no receiver signal (nothing arriving)
  Orange, flashing     - the receiver is sending, but says it has lost the transmitter (SBUS failsafe)
  Blue                 - Wi-Fi on, a phone is joined
  Blue, breathing      - Wi-Fi on, waiting for a phone
  Green                - driving: Wi-Fi off and the receiver signal good
While a status lamp is on the strip, the LED power switch stays on with the lights off, so it can show.
This is the factory default, changed on the Lamps page. 5..255.
*/
#define STATUS_LED_BRIGHTNESS 50

/*
The board's own RGB LED (ESP32-S3 SuperMini: a WS2812 on GPIO48) can show the status LED as well, with or without a
status lamp on the strip, at the status LED's brightness. It runs from the board's 3.3 V, so it shows with the LED
power switch off, and the power limit doesn't dim it (its few mA are part of the board's current). It needs the
PixelDrift LED driver. Factory defaults, changed on the Setup page (LED outputs card), kept with the board.
  ONBOARD_LED_STATUS - true: the board's RGB LED shows the status LED; false: it stays dark
  ONBOARD_LED_ORDER  - the colour order of that LED (RGB on the SuperMinis tested; some WS2812 LEDs are GRB)
*/
#define ONBOARD_LED_STATUS true
#define ONBOARD_LED_ORDER pixeldrift::ORDER_RGB

/*
Battery low-voltage cutoff (BATT_VOLTAGE_LVC). The PixelDrift carrier board measures the battery on GPIO9
through a 100k / 15k divider. With BATT_VOLTAGE_LVC defined, the firmware reads it, shows it on the Status
page, works out the cells (2S..4S) when the battery is connected, and once the pack stays under
BATT_CELL_CUTOFF_MV a cell for 10 s (short dips under load don't count) turns the lights off and puts the
ESP32 into deep sleep. Only switching off and on again (or the reset button) wakes it. Under ~4.5 V it counts
as no battery (USB power) and nothing is cut off. See battery.h for how the ADC readings are filtered.
  BATT_CELLS          - 0 works the cells out from the voltage; 2..4 fixes them (a flat 4S can read as a full 3S)
  BATT_CELL_CUTOFF_MV - the cutoff per cell, 3000..3800 mV
  BATT_CUTOFF_ON      - false only shows the voltage
These are factory defaults, changed on the Setup page, which can also correct the reading against a meter.
Note: the board has no LED power switch, so the strips' idle current (~1 mA an LED) and the BEC still draw from
the battery while the ESP32 sleeps. Unplug the battery soon after a cutoff.
*/
#if defined (BOARD_PIXELDRIVT_REV_1_0)
    #define BATT_VOLTAGE_LVC
#endif
#define BATT_CELLS 0
#define BATT_CELL_CUTOFF_MV 3400
#define BATT_CUTOFF_ON true

/* #### Pick ONE receiver type: the default for a new config.json #### */
/*
SBUS, Sanwa, iBUS and PWM receivers are all built in. config.json picks the one in use at boot, and the
RC screen on the web page can change it (that needs a reboot). The type and channel count below
are only the factory defaults.
A PWM receiver has up to 4 wires: CH1 steering on GPIO 6, CH2 throttle on GPIO 5, CH3 Aux 1 on
GPIO 7 and CH4 Aux 2 on the RX pin (GPIO44) (on the SuperMini; see RC_INPUT_PINS for the others).
GPIO 5, 6 and 7 can't drive LEDs while config.json picks a PWM receiver. Aux 1 and Aux 2 do the
AUX1 / AUX2 jobs below, set on the RC screen like SBUS.
The PixelDrift PCB has two PWM wires: throttle on RX1 (GPIO44), always, and a second wire, RX2 (GPIO1), that
the RC screen sets to steering or Aux 1 (config.json rc.pwmWire2; PWM_WIRE2 below is the default).
*/
// #define RC_PWM
#define SBUS
// #define SANWA
// #define IBUS
// Two-wire boards (PixelDrift PCB): the second PWM wire's factory default, PWM_WIRE2_STEERING or PWM_WIRE2_AUX1
#define PWM_WIRE2 pixeldrift::PWM_WIRE2_STEERING

/* #### Pick the default number of RC channels (3-8) #### 
Minimum 3 channels are required for steering, throttle, and gyro. 
If you have a receiver with more than 3 channels, you can use the extra channels for 
additional features (like underglow effects). 
The maximum number of channels supported is 8.
Currently the code supports the following receiver types:
 - PWM (2 to 4 channels: steering, throttle, then Aux 1 and Aux 2 if they're wired)
 - SBUS (3 channels, 4 channels, 5 channels, 6 channels, 7 channels, or 8 channels)
 - SANWA (3 channels or 4 channels)
 - IBUS (3 channels to 8 channels, like SBUS; FlySky receivers send 14 or 18)

Channel useage is as follows:
CH1 - Steering - Used for steering input to drive turn signals and steering angle.
CH2 - Throttle - Used for throttle input to drive brake lights, reverse lights, exhaust effects.
               - It also is used for selecting the car state (driving, turbo, braking, reversing, idling).
               - When the throttle has been idle for a certain amount of time(default 30 seconds), the hazards will automatically turn on (if enabled).
               - If there is no lights switch channel (3 channels, or a PWM receiver without Aux 1), the lights turn on automatically on boot.
                 They turn off when the throttle has been idle for lightsIdleOffMs (default 1 minute), and back on with throttle input.
CH3 - Gyro     - Used for gyro gain. Whilst the gain value is decoded, it is not currently used for any features. It is reserved for future use.
CH4 - AUX1     - Used for turning the lights on/off. 
CH5 - AUX2     - Used for flashing the high beams.
CH6 - AUX3     - Used for selecting underglow effects (if enabled). Each switch position picks an effect (UG_SWITCH above).
CH7 - AUX4     - A knob that sets the hue of the underglow's Knob colour, or its brightness (UG_KNOB_BRIGHTNESS).
CH8 - AUX5     - Not used.
The AUX jobs above are the defaults. config.json holds the actual mapping (and the switch positions),
so the web page can move a job to another channel or turn it off. Without a lights channel, the
lights work as for 3 channels (on with throttle, off when idle).
*/
#define NUM_RC_CHANNELS 8

// Without a lights switch channel (AUX1), the lights turn off after the throttle has been idle this long
const uint32_t lightsIdleOffMs = 60000;

/* #### Set the RC channel values #### 
These are the defaults for each channel's calibration (the reading at full low and full high), its
direction (set chanNreverse to true if steering, throttle or a switch works the wrong way round; also
on the RC page) and the number of positions on each AUX switch. They are copied into config.json, which is what
the firmware uses. Switch positions are read to the nearest one, so they need to be evenly spaced.
*/
// RC Channel Settings
// CH1
const uint16_t chan1low = 192;
const uint16_t chan1hi = 1792;
const bool chan1reverse = false;
// CH2
const uint16_t chan2low = 192;
const uint16_t chan2hi = 1792;
const bool chan2reverse = false;
// CH3
const uint16_t chan3low = 192;
const uint16_t chan3hi = 1792;
const bool chan3reverse = false;
// CH4
const uint16_t chan4low = 192;
const uint16_t chan4hi = 1792;
const bool chan4reverse = false;
#define AUX1NUM_POSITIONS 2
// CH5
const uint16_t chan5low = 192;
const uint16_t chan5hi = 1792;
const bool chan5reverse = false;
#define AUX2NUM_POSITIONS 2
// CH6
const uint16_t chan6low = 192;
const uint16_t chan6hi = 1792;
const bool chan6reverse = false;
#define AUX3NUM_POSITIONS 9
// CH7
const uint16_t chan7low = 192;
const uint16_t chan7hi = 1792;
const bool chan7reverse = false;
#define AUX4NUM_POSITIONS 5
// CH8
const uint16_t chan8low = 192;
const uint16_t chan8hi = 1792;
const bool chan8reverse = false;

int turboTrigger = 50;

// Deadband: how much of the travel either side of neutral reads as 0, in %. Stops a stick or trigger
// that rests a little off centre (or a jittery reading) from braking, driving or turning. Factory
// defaults; the RC page sets them.
int throttleDeadband = 2;
int steeringDeadband = 2;

// Measure the throttle and steering centre from the receiver at every power-up (true), or use the
// centre saved from the last time it was measured (false). The RC page sets it.
const bool learnCentreAtPowerUp = true;

// #####################################
// ### END OF USER CONFIGURABLE AREA ###
// #####################################

// Optional-feature wrappers: a lamp wrapped in one of these is only included if the feature is defined
#if defined(TURNSIGNALS)
    #define IF_TURNSIGNALS(...) __VA_ARGS__
#else
    #define IF_TURNSIGNALS(...)
#endif
#if defined(FOGLAMPS)
    #define IF_FOGLAMPS(...) __VA_ARGS__
#else
    #define IF_FOGLAMPS(...)
#endif

const uint32_t ledTestStepMs = 5000;  // How long each LED test step is shown for

// The receiver picked above, as the factory default for config.json's rc.protocol
#if defined(SBUS) + defined(SANWA) + defined(IBUS) + defined(RC_PWM) > 1
    #error "Define only one of RC_PWM, SBUS, SANWA or IBUS"
#endif
#if defined(SANWA)
    const uint8_t BUILD_RC_PROTOCOL = pixeldrift::RC_PROTO_SANWA;
#elif defined(IBUS)
    const uint8_t BUILD_RC_PROTOCOL = pixeldrift::RC_PROTO_IBUS;
#elif defined(RC_PWM)
    const uint8_t BUILD_RC_PROTOCOL = pixeldrift::RC_PROTO_PWM;
#else
    const uint8_t BUILD_RC_PROTOCOL = pixeldrift::RC_PROTO_SBUS;
#endif
// The default channel count. configValidate() keeps config.json's to 3..8, and to 4 for Sanwa.
#if NUM_RC_CHANNELS < 3
    #undef NUM_RC_CHANNELS
    #define NUM_RC_CHANNELS 3
#endif
#if NUM_RC_CHANNELS > 8
    #undef NUM_RC_CHANNELS
    #define NUM_RC_CHANNELS 8
#endif

#define LAMP_AS_ENUM(name, type, running, function, dark) name,
enum CarLamps {
    CAR_LAMPS(LAMP_AS_ENUM)
    NUM_OF_LEDS //This one is always last
};

CHSV offColor = CHSV(0, 0, 0);

static_assert(NUM_OF_RGBW <= NUM_OF_LEDS, "NUM_OF_RGBW is more than the number of lamps in CAR_LAMPS");
const uint16_t NUM_OF_RGB =  NUM_OF_LEDS - NUM_OF_RGBW ;  // default split, copied into config.json

// Room for the longest lamp list config.json can hold. Only the first carLedCount are sent.
// The lights code sets colours here, always as RGB. Before each show() they are copied into
// carledsOut in each strip's colour order (applyLedColourOrder()), and that is what is sent.
CRGB carleds[pixeldrift::MAX_LAMPS];
CRGB carledsOut[pixeldrift::MAX_LAMPS];
// Number of car lamps in config.json's lamp list, and how many of them (from the top) are on
// the RGBW output. Set once at boot, because the LED outputs are sized then: adding or removing
// lamps (or moving the RGBW / RGB split) needs a reboot.
uint16_t carLedCount = 0;
uint16_t carRgbwCount = 0;

static_assert(NUM_OF_UNDERGLOW % 2 == 0,
              "NUM_OF_UNDERGLOW must be an even number (the underglow is split into two equal sides)");
static_assert(NUM_OF_UNDERGLOW <= pixeldrift::MAX_UNDERGLOW, "NUM_OF_UNDERGLOW is more than pixeldrift::MAX_UNDERGLOW");
// Room for the longest underglow config.json can hold. Only the first ugLedCount are sent.
CRGB ugleds[pixeldrift::MAX_UNDERGLOW];
CRGB ugledsOut[pixeldrift::MAX_UNDERGLOW];   // ugleds in the strip's colour order, see carledsOut
// Underglow length from config.json (always even). Set once at boot, like carLedCount.
uint16_t ugLedCount = 0;

static_assert(NUM_OF_SPEC >= 1 && NUM_OF_SPEC <= pixeldrift::MAX_SPECTATOR, "NUM_OF_SPEC must be 1 to pixeldrift::MAX_SPECTATOR");
// Room for the longest spectator bar config.json can hold. Only the first specLedCount are sent.
CRGB specleds[pixeldrift::MAX_SPECTATOR];
CRGB specledsOut[pixeldrift::MAX_SPECTATOR];   // specleds in the strip's colour order, see carledsOut
// Spectator bar length from config.json. Set once at boot, like carLedCount.
uint16_t specLedCount = 0;

#if defined(ESP32)
    #if defined (BOARD_SEEED_XIAO_ESP32S3)
        const uint8_t RGB_LED_PIN = D0; 
        const uint8_t UG_LED_PIN = D1; 
        const uint8_t RGBW_LED_PIN = D2;
        const uint8_t LEDPWRPIN = D3;  
        const uint8_t SPEC_LED_PIN = D9;   // D4 / D5 / D8 / D7 are the PWM receiver inputs
        constexpr uint8_t THROTTLE_RC_PIN = 5;
        constexpr uint8_t STEERING_RC_PIN = 6;
        constexpr uint8_t AUX1_RC_PIN     = 7;
        constexpr uint8_t AUX2_RC_PIN = 44;
        #elif defined (BOARD_SEEED_XIAO_ESP32C3)
        const uint8_t RGB_LED_PIN = 0; 
        const uint8_t UG_LED_PIN = 1; 
        const uint8_t RGBW_LED_PIN = 2;
        const uint8_t LEDPWRPIN = 3;
        const uint8_t SPEC_LED_PIN = 4;
        constexpr uint8_t THROTTLE_RC_PIN = 5;
        constexpr uint8_t STEERING_RC_PIN = 6;
        constexpr uint8_t AUX1_RC_PIN     = 7;
        constexpr uint8_t AUX2_RC_PIN     = 10;   // GPIO20 / 21 are the C3's terminal, so Aux 2 is on D10
    #elif defined (BOARD_ESP32_S3_SUPER_MINI)
        const uint8_t RGB_LED_PIN = 1; 
        const uint8_t UG_LED_PIN = 2; 
        const uint8_t RGBW_LED_PIN = 3;
        const uint8_t LEDPWRPIN = 4;
        const uint8_t SPEC_LED_PIN = 8;
        constexpr uint8_t THROTTLE_RC_PIN = 5;
        constexpr uint8_t STEERING_RC_PIN = 6;
        constexpr uint8_t AUX1_RC_PIN     = 7;
        constexpr uint8_t AUX2_RC_PIN = 44;
    #elif defined (BOARD_PIXELDRIVT_REV_1_0)
        // PixelDrift carrier rev 1.0: each LED output goes through the 5 V buffer to a J17 pin
        // (see BOARD_LED_PINS below). The board has no LED power switch: the LEDs are always on 5 V.
        const uint8_t LEDPWRPIN = pixeldrift::PIN_NONE;
        const uint8_t RGB_LED_PIN = 2;    // J17 pin 3
        const uint8_t UG_LED_PIN = 5;     // J17 pin 8
        const uint8_t RGBW_LED_PIN = 3;   // J17 pin 4
        const uint8_t SPEC_LED_PIN = 4; 
        // Two PWM wires: throttle on RX, always, and a second wire that config.json's rc.pwmWire2
        // makes steering or Aux 1 (see RC_INPUT_PINS)
        #define PWM_TWO_WIRES
        constexpr uint8_t THROTTLE_RC_PIN = 44;   // RX1 on J18, also the serial receivers' input
        constexpr uint8_t SECOND_RC_PIN   = 1;    // RX2 on J18 (net PWM2; GPIO6 is not connected)
    #endif    
#endif

// The board's own RGB LED (a WS2812), for the status LED. PIN_NONE where the board has none.
#if defined (BOARD_ESP32_S3_SUPER_MINI)
    constexpr uint8_t ONBOARD_RGB_PIN = 48;
#elif defined (BOARD_PIXELDRIVT_REV_1_0)
    constexpr uint8_t ONBOARD_RGB_PIN = 48;
#else
    constexpr uint8_t ONBOARD_RGB_PIN = pixeldrift::PIN_NONE;   // the XIAOs have no RGB LED
#endif

// The BOOT button, which turns Wi-Fi back on while it's off (see web.h). It's a strapping pin, so
// the firmware leaves it alone until Wi-Fi has turned off and never reads it at power-up.
// PIN_NONE where there's no usable button: the XIAO ESP32C3's (GPIO9) is one of its LED pins.
#if defined (BOARD_SEEED_XIAO_ESP32S3) || defined (BOARD_ESP32_S3_SUPER_MINI) || defined (BOARD_PIXELDRIVT_REV_1_0)
    constexpr uint8_t BOOT_BUTTON_PIN = 0;
#else
    constexpr uint8_t BOOT_BUTTON_PIN = pixeldrift::PIN_NONE;
#endif

// The battery voltage divider (see "Battery low-voltage cutoff" in the config area): an ADC1 pin, so
// it reads with Wi-Fi on, and the divider's resistors (battery to pin, pin to ground)
#if defined (BATT_VOLTAGE_LVC)
    #if defined (BOARD_PIXELDRIVT_REV_1_0)
        constexpr uint8_t  BATT_SENSE_PIN = 9;             // BAT_SENSE: R5 100k from VBAT, R6 15k and C5 100 nF to GND
        constexpr uint32_t BATT_DIVIDER_TOP_OHM = 100000;
        constexpr uint32_t BATT_DIVIDER_BOTTOM_OHM = 15000;
    #else
        #error "BATT_VOLTAGE_LVC needs BATT_SENSE_PIN and the divider for this board"
    #endif
    constexpr uint8_t BATTERY_SENSE_PIN = BATT_SENSE_PIN;
#else
    constexpr uint8_t BATTERY_SENSE_PIN = pixeldrift::PIN_NONE;
#endif

// The pins above are the factory defaults. config.json can move each LED output and the LED
// power switch to any pin in the board's list below, as X(GPIO number, name printed on the board).
// The name is "" where the board is labelled with GPIO numbers. The receiver's serial pins
// aren't listed, and the PWM receiver inputs are taken out at boot. LEDPWRPIN is PIN_NONE on a
// board with no LED power switch: the page then hides the switch and config.json can't set one.
#if defined(ESP32)
    #if defined (BOARD_SEEED_XIAO_ESP32S3)
        // D6 / D7 (GPIO43 / 44) are the receiver's serial port
        #define BOARD_LED_PINS(X) X(1, "D0") X(2, "D1") X(3, "D2") X(4, "D3") X(5, "D4") X(6, "D5") \
                                  X(7, "D8") X(8, "D9") X(9, "D10")
    #elif defined (BOARD_SEEED_XIAO_ESP32C3)
        #define BOARD_LED_PINS(X) X(0, "") X(1, "") X(2, "D0") X(3, "D1") X(4, "D2") X(5, "D3") \
                                  X(6, "D4") X(7, "D5") X(8, "D8") X(9, "D9") X(10, "D10")
    #elif defined (BOARD_ESP32_S3_SUPER_MINI)
        // TX / RX (GPIO43 / 44) are the receiver's serial port, GPIO48 is the on-board RGB LED
        #define BOARD_LED_PINS(X) X(1, "") X(2, "") X(3, "") X(4, "") X(5, "") X(6, "") X(7, "") \
                                  X(8, "") X(9, "") X(10, "") X(11, "") X(12, "") X(13, "")
    #elif defined (BOARD_PIXELDRIVT_REV_1_0)
        // Only GPIO2 to 5 reach the LED socket (J17), through the 5 V buffer, so an output can be
        // swapped onto another J17 data pin but nowhere else. Named on the page after the J17 pin and
        // the label printed on the back of the board.
        #define BOARD_LED_PINS(X) X(2, "J17 pin 3, RGB") X(3, "J17 pin 4, RGBW") \
                                  X(4, "J17 pin 5, SPEC") X(5, "J17 pin 8, UG")
        // These pins only go to the LED buffer (U8), whose inputs have no pull-down on the board, so
        // setup() drives them all low first and the battery cutoff holds them all low. Not for boards
        // where a receiver can be wired to one of the pins.
        #define LED_PINS_ONLY_DRIVE_LEDS
    #endif
#endif
#if !defined(BOARD_LED_PINS)
    #error "No LED pin list (BOARD_LED_PINS) for this board"
#endif

#define X_IS_LED_PIN(gpio, label) || pin == (gpio)
constexpr bool boardHasLedPin(uint8_t pin){ return false BOARD_LED_PINS(X_IS_LED_PIN); }
#undef X_IS_LED_PIN
// The board has an LED power switch unless LEDPWRPIN is PIN_NONE
constexpr bool BOARD_HAS_LED_POWER = LEDPWRPIN != pixeldrift::PIN_NONE;
static_assert(boardHasLedPin(RGB_LED_PIN) && boardHasLedPin(UG_LED_PIN) &&
              boardHasLedPin(RGBW_LED_PIN) && boardHasLedPin(SPEC_LED_PIN) &&
              (!BOARD_HAS_LED_POWER || boardHasLedPin(LEDPWRPIN)),
              "The default LED pins must be in the board's BOARD_LED_PINS list");
static_assert(BOOT_BUTTON_PIN == pixeldrift::PIN_NONE || !boardHasLedPin(BOOT_BUTTON_PIN),
              "The BOOT button can't be one of the board's LED pins");
// LED power switch pin. Held low on the build default pin from power-up, then moved to
// config.json's pin once that has loaded (in setup()). PIN_NONE = no usable pin, or a board
// with no switch (LEDpwr() then does nothing).
uint8_t ledPowerPin = LEDPWRPIN;

// True while the settings page is showing something on the LEDs (flashing a lamp to find it,
// or previewing a colour): the LED power stays on meanwhile
bool pageShowingLeds = false;

// A PWM receiver's inputs (GPIO numbers), one wire per channel: CH1 steering, CH2 throttle, CH3 Aux 1,
// CH4 Aux 2. Throttle, steering and Aux 1 are on GPIO 5, 6 and 7, as the 3-wire PWM setup has always
// been; Aux 2 is on the serial receiver's RX pin (GPIO44 on the S3 boards), which is free while the
// receiver is PWM. GPIO 5..7 are in the board's LED pin list, and configValidate() keeps LEDs off them
// only while config.json picks a PWM receiver. Aux 1 and Aux 2 are optional: an input with no pulses
// doesn't count as a switch (see pwmAuxLive).
// Boards with PWM_TWO_WIRES (the PixelDrift PCB) have only throttle and a second wire, which
// config.json's rc.pwmWire2 assigns to steering or Aux 1 (live, no reboot); see pwmWireOf().
// The pins are in the decoder's input order.
#if defined (PWM_TWO_WIRES)
    static const uint8_t RC_INPUT_PINS[] = { THROTTLE_RC_PIN, SECOND_RC_PIN };
#else
    // In the order of rc.pwmCal (PwmInput in the RC code): throttle, steering, aux 1, aux 2
    static const uint8_t RC_INPUT_PINS[] = { THROTTLE_RC_PIN, STEERING_RC_PIN, AUX1_RC_PIN, AUX2_RC_PIN };
#endif

#if defined (BOARD_SEEED_XIAO_ESP32S3)
    static const char* const RC_INPUT_PIN_LABELS[] = { "D4 (GPIO5)", "D5 (GPIO6)", "D8 (GPIO7)", "D7 / RX (GPIO44)" };
#elif defined (BOARD_SEEED_XIAO_ESP32C3)
    static const char* const RC_INPUT_PIN_LABELS[] = { "D3 (GPIO5)", "D4 (GPIO6)", "D5 (GPIO7)", "D10 (GPIO10)" };
#elif defined (BOARD_ESP32_S3_SUPER_MINI)
    static const char* const RC_INPUT_PIN_LABELS[] = { "GPIO5", "GPIO6", "GPIO7", "RX (GPIO44)" };
#elif defined (BOARD_PIXELDRIVT_REV_1_0)    
    static const char* const RC_INPUT_PIN_LABELS[] = { "RX1 (GPIO44)", "RX2 (GPIO1)" };   // as printed by J18
#else
    #error "No RC input pin labels for this board"
#endif
#if defined (PWM_TWO_WIRES)
    // The PCB's PWM pins are wired to the receiver socket only, so they aren't LED pins
    static_assert(sizeof(RC_INPUT_PINS) == 2 && sizeof(RC_INPUT_PIN_LABELS) / sizeof(RC_INPUT_PIN_LABELS[0]) == 2,
                  "A two-wire board has two PWM inputs: throttle, then the second wire");
#else
    static_assert(sizeof(RC_INPUT_PINS) == pixeldrift::RC_PWM_INPUTS &&
                  sizeof(RC_INPUT_PIN_LABELS) / sizeof(RC_INPUT_PIN_LABELS[0]) == pixeldrift::RC_PWM_INPUTS,
                  "One pin and one name per PWM input");
    static_assert(boardHasLedPin(THROTTLE_RC_PIN) && boardHasLedPin(STEERING_RC_PIN) && boardHasLedPin(AUX1_RC_PIN),
                  "The PWM receiver's throttle, steering and Aux 1 inputs must be in the board's BOARD_LED_PINS list");
#endif

// Channel layout. A serial receiver sends CH1..CH8 in this order. A PWM receiver has steering and
// throttle, then its CH3 and CH4 inputs work as AUX1 and AUX2 (it has no gyro channel).
enum RCChannels{
    STEERING,
    THROTTLE,
    GYRO,
    AUX1,
    AUX2,
    AUX3,
    AUX4,
    AUX5,
};
const uint8_t RC_FIRST_AUX_CH = AUX1;
static_assert(AUX5 + 1 == pixeldrift::MAX_RC_CHANNELS && AUX5 - AUX1 + 1 == pixeldrift::NUM_AUX,
              "The channel layout must match config.json's channels and aux slots");


// The receiver in use: config.json's at boot. A change on the page needs a reboot, so these
// keep the boot values even after config.json changes.
uint8_t rcProtocol = BUILD_RC_PROTOCOL;
uint8_t rcChannels = NUM_RC_CHANNELS;   // 3..8 (always 4 for Sanwa)

bool rcIsSerial(){
    return rcProtocol != pixeldrift::RC_PROTO_PWM;
}
// How many aux channels (AUX1..AUX5) the receiver has. What each one does comes from config.json.
// A PWM receiver has two (its CH3 and CH4), each used only while pulses arrive on it (pwmAuxLive).
// On a two-wire board it has AUX1 only while the second wire is set to Aux 1 (rc.pwmWire2).
uint8_t rcNumAux(){
    #if defined (PWM_TWO_WIRES)
        if (!rcIsSerial()) return pixeldrift::config.rc.pwmWire2 == pixeldrift::PWM_WIRE2_AUX1 ? 1 : 0;
    #endif
    if (!rcIsSerial()) return pixeldrift::RC_PWM_AUX;
    return rcChannels > RC_FIRST_AUX_CH ? rcChannels - RC_FIRST_AUX_CH : 0;
}
// Whether a PWM receiver's CH3 / CH4 (AUX1 / AUX2) wire is sending pulses. One that isn't plugged in
// isn't a switch, so a car wired for steering and throttle only works as before (lights on with
// the throttle, and so on). While the signal is lost this keeps its last value, like the positions.
bool pwmAuxLive[pixeldrift::RC_PWM_AUX] = {};
bool rcAuxConnected(uint8_t i){
    return rcIsSerial() || (i < pixeldrift::RC_PWM_AUX && pwmAuxLive[i]);
}
// Latest reading of AUX1..AUX5: the switch position (0 .. positions-1), or 0..255 for a hue knob
uint16_t auxVal[pixeldrift::NUM_AUX] = {};


float steeringAngle;
int throttlePercent;


// What each lamp does (the type column in CAR_LAMPS). See the CAR_LAMPS notes for what drives each type.
enum LampType{
    HEADLIGHT,
    SIDELIGHT,
    BRAKELIGHT,
    REVERSELIGHT,
    TURN_LEFT,
    TURN_RIGHT,
    EXHAUST,
    FOGLIGHT,
    OTHER,
    STATUS
};

// Which of a lamp's three CAR_LAMPS colours to show
enum LampMode{
    LAMP_RUNNING,
    LAMP_FUNCTION,
    LAMP_DARK
};

// Every colour used in CAR_LAMPS needs a slot here. If you add a new CHSV colour to CAR_LAMPS
// the build stops with "SLOT_<name> was not declared": add a line for it (and a ColourSlot).
const uint8_t SLOT_offColor           = pixeldrift::COL_OFF;
const uint8_t SLOT_headlightColor     = pixeldrift::COL_HEADLIGHT;
const uint8_t SLOT_highbeamColor      = pixeldrift::COL_HIGHBEAM;
const uint8_t SLOT_sidelightColor     = pixeldrift::COL_SIDELIGHT;
const uint8_t SLOT_DRLColor           = pixeldrift::COL_DRL;
const uint8_t SLOT_reverselightColor  = pixeldrift::COL_REVERSE;
const uint8_t SLOT_turnSignalColor    = pixeldrift::COL_TURN;
const uint8_t SLOT_fogLightColor      = pixeldrift::COL_FOG;
const uint8_t SLOT_hazardFrontColor   = pixeldrift::COL_HAZARD_FRONT;
const uint8_t SLOT_hazardRearColor    = pixeldrift::COL_HAZARD_REAR;
const uint8_t SLOT_brakelightColor    = pixeldrift::COL_BRAKE;
const uint8_t SLOT_brakelightDimColor = pixeldrift::COL_BRAKE_DIM;
const uint8_t SLOT_exhaustLampColor   = pixeldrift::COL_EXHAUST;
const uint8_t SLOT_underglowColor1    = pixeldrift::COL_UNDERGLOW_1;
const uint8_t SLOT_underglowColor2    = pixeldrift::COL_UNDERGLOW_2;
const uint8_t SLOT_underglowColorMan  = pixeldrift::COL_UNDERGLOW_MAN;
const uint8_t SLOT_specIdleColor      = pixeldrift::COL_SPEC_IDLE;
const uint8_t SLOT_specThrottleColor  = pixeldrift::COL_SPEC_THROTTLE;
const uint8_t SLOT_specBrakeColor     = pixeldrift::COL_SPEC_BRAKE;

// A named colour from the runtime config. Colours are read live, so a change made from the
// web page shows on the next frame. The CHSV globals in the USER CONFIGURABLE AREA are only
// the factory defaults now.
inline CHSV cfgColour(uint8_t slot){
    const pixeldrift::Hsv& c = pixeldrift::config.colours[slot < pixeldrift::NUM_COLOUR_SLOTS ? slot : pixeldrift::COL_OFF];
    return CHSV(c.h, c.s, c.v);
}

// Peak brightness of the headlight fade-up: full for HID-style headlights, otherwise the
// headlight colour's own brightness. Never 0, as the fade divides by it.
inline uint8_t fadeTargetVal(){
    const uint8_t v = pixeldrift::config.features.hidHeadlights ? 255 : pixeldrift::config.colours[pixeldrift::COL_HEADLIGHT].v;
    return v ? v : 1;
}

// Car lamp i drives LED i. The lamp list (name, type and colour slots) comes from config.json,
// so a lamp's type and colours can change from the web page and show on the next frame.
// CAR_LAMPS in the USER CONFIGURABLE AREA is only the factory default list.
inline const pixeldrift::Lamp& carLamp(uint16_t i){
    return pixeldrift::config.lamps[i];
}

// A lamp's colour for the given mode
CHSV getLampColor(const pixeldrift::Lamp& lamp, LampMode mode){
    switch (mode){
        case LAMP_FUNCTION: return cfgColour(lamp.function);
        case LAMP_DARK:     return cfgColour(lamp.dark);
        default:            return cfgColour(lamp.running);
    }
}

// Sets every lamp to its own colour for the given mode
void setAllLampsToMode(LampMode mode){
    for (uint16_t i = 0; i < carLedCount; i++){
        carleds[i] = getLampColor(carLamp(i), mode);
    }
}

// Sets every lamp of one type to its own colour for the given mode
void setLampsToMode(LampType type, LampMode mode){
    for (uint16_t i = 0; i < carLedCount; i++){
        if (carLamp(i).kind == type){
            carleds[i] = getLampColor(carLamp(i), mode);
        }
    }
}

// Sets every lamp of one type to the same colour (for effects such as hazards and turbo flames)
void setLampsToColor(LampType type, const CHSV& color){
    for (uint16_t i = 0; i < carLedCount; i++){
        if (carLamp(i).kind == type){
            carleds[i] = color;
        }
    }
}

enum CarStates{
    DRIVING,
    TURBO,
    BRAKING,
    REVERSING,
    IDLING,
    TURNING_LEFT,
    TURNING_RIGHT,
    NOT_TURNING,
    ON,
    OFF
};

// NEW FUNCTIONS BELOW THIS MARKER DUE TO NAMESPACE

// True if one of the lamps on the strip is a status LED (type STATUS)
bool statusLampOnStrip(){
    for (uint16_t i = 0; i < carLedCount && i < pixeldrift::config.lampCount; i++){
        if (carLamp(i).kind == STATUS){
            return true;
        }
    }
    return false;
}

void LEDpwr(uint8_t state){
    if (ledPowerPin == pixeldrift::PIN_NONE){
        return;
    }
    if (state == ON){
        digitalWrite(ledPowerPin, HIGH);
    }
    else if (state == OFF && !pageShowingLeds && !statusLampOnStrip()){   // the status LED stays lit
        digitalWrite(ledPowerPin, LOW);
    }
}


// Which position a multi-position switch is in: 0 at the calibrated low end (lo), positions-1 at
// the high end (hi), rounding to the nearest position in between. Works for any switch from 2 to
// 9 positions, as long as its positions are evenly spaced. Used for serial and PWM receivers.
// A reading can sit right on the edge between two positions (a 3-position switch in the middle, set as
// 2 positions) and jitter across it. So once it's in the higher one (last), it stays there until it's a
// tenth of a step under the edge.
uint16_t switchPosition(uint16_t pulse, uint16_t lo, uint16_t hi, uint8_t positions, uint16_t last){
    if (positions < 2 || hi <= lo || pulse <= lo){
        return 0;
    }
    if (pulse >= hi){
        return positions - 1;
    }
    const uint32_t span = hi - lo;
    const uint32_t steps = (uint32_t)(pulse - lo) * (positions - 1) + span / 2;
    const uint16_t pos = steps / span;
    if (last > pos && last < positions){
        return (steps + span / 10) / span;
    }
    return pos;
}

// All three serial decoders are built in, on the same port. Only the one config.json picks is
// started (SerialRC_begin()), so the others never touch the port.
#include "sanwa_ssl.h"

#if defined(ESP32)
    #if defined (CONFIG_IDF_TARGET_ESP32S3)
        const int8_t RC_RX_PIN = RX, RC_TX_PIN = TX;
    #else
        const int8_t RC_RX_PIN = 16, RC_TX_PIN = 17;
    #endif
    gti::SslRx Ssl_rx( &RX_BUS, RC_RX_PIN, RC_TX_PIN);   // Sanwa SSL is 115200 8N1 and not inverted
#endif

// SBUS: 100000 baud 8E2, inverted (the ESP's UART inverts it, no inverter needed). Decoded by the
// Gaz Tech Industries SBUS library (GazTech-Industries/SBUS_decoder), which finds frames by the
// quiet gap between them, so lost bytes (e.g. while config.json is saved to flash) can't leave it
// locked onto a 0x0F inside a frame the way the Bolder Flight library did up to v1.0.0.
#include "sbus_decoder.h"
#if defined(ESP32)
    gti::SbusRx Sbus_rx(&RX_BUS, RC_RX_PIN, RC_TX_PIN);
#endif
static_assert(pixeldrift::MAX_RC_CHANNELS <= gti::SbusData::NUM_CH, "more RC channels than SBUS carries");

// FlySky iBUS: 115200 baud 8N1, not inverted, channels in microseconds. Decoded by the Gaz Tech
// Industries iBUS library (GazTech-Industries/IBUS_Decoder), which finds frames by the quiet gap
// between them like the SBUS one, and only takes a frame whose 0x20 0x40 header and checksum are
// right, so lost bytes cost one frame and can't leave it locked onto the wrong byte.
#include "ibus_decoder.h"
#if defined(ESP32)
    gti::IbusRx Ibus_rx(&RX_BUS, RC_RX_PIN, RC_TX_PIN);
#endif
static_assert(pixeldrift::MAX_RC_CHANNELS <= gti::IbusData::NUM_CH, "more RC channels than iBUS carries");

    // The latest frame's channel readings, CH1 first, whichever serial receiver sent it
    uint16_t rcRaw[pixeldrift::MAX_RC_CHANNELS] = {};

    uint16_t pulseMin[pixeldrift::MAX_RC_CHANNELS];
    uint16_t pulseMax[pixeldrift::MAX_RC_CHANNELS];
    uint16_t PulseCenter[pixeldrift::MAX_RC_CHANNELS];

    const uint16_t PulseValidRange = 1952;// 2048; // Measured 1952 // FlySky Lib dat SBUS 0 - 2048
    const uint16_t PulseDefaultRange = 1600;  // FlySky SBUS 1600 (1792-192)

// How the serial receiver link is doing, for the RC screen and the serial log. The counts
// run from power-up. uartErrors is bumped from the serial port's event task.
struct SerialRcLink {
    uint32_t frames = 0;           // frames decoded
    uint32_t lostFrames = 0;       // SBUS frames with the receiver's "lost frame" flag (Sanwa and iBUS have none)
    uint32_t failsafeFrames = 0;   // SBUS frames with the receiver's failsafe flag
    volatile uint32_t uartErrors = 0;   // framing, parity, break and overflow errors on the port
    bool     anyFrame = false;     // a frame has come in since power-up
    uint32_t lastFrameMs = 0;      // when the last frame came in (if anyFrame)
    uint16_t framesPerSec = 0;     // frames in the last whole second
    bool lostFlag = false;         // the latest SBUS frame's flags
    bool failsafeFlag = false;
    bool lostFlagIgnored = false;  // the receiver sets "lost frame" on live frames, so it's ignored
} rcLink;
uint32_t rcLinkSecondMs = 0;
uint32_t rcLinkSecondFrames = 0;

// Starts the serial port for the receiver config.json picks
void SerialRC_begin(){
    if (rcProtocol == pixeldrift::RC_PROTO_SANWA){
        Ssl_rx.Begin();
    }
    else if (rcProtocol == pixeldrift::RC_PROTO_IBUS){
        Ibus_rx.Begin();
    }
    else{
        Sbus_rx.Begin();
    }
    #if defined(ESP32)
        RX_BUS.onReceiveError([](hardwareSerial_error_t){ rcLink.uartErrors = rcLink.uartErrors + 1; });
    #endif
}

// True if any channel moved more than a few counts since the last frame
static bool rcChannelsMoved(const uint16_t* prev, const uint16_t* now, uint8_t n){
    for (uint8_t i = 0; i < n; i++){
        if (abs(int(now[i]) - int(prev[i])) > 8){
            return true;
        }
    }
    return false;
}

// Reads a frame if one has come in, into rcRaw. `good` says whether it carries the
// transmitter's sticks. An SBUS receiver that has lost the transmitter says so with its
// failsafe flag, and on most receivers with the "lost frame" flag before that: a lost frame
// repeats the last sticks (or the receiver's failsafe positions), so it doesn't count as good.
bool SerialRC_read(bool& good){
    good = false;
    if (rcProtocol == pixeldrift::RC_PROTO_SANWA){
        if (!Ssl_rx.Read()){
            return false;
        }
        const gti::SslData d = Ssl_rx.data();
        const uint8_t n = sizeof(d.ch) / sizeof(d.ch[0]);
        for (uint8_t i = 0; i < pixeldrift::MAX_RC_CHANNELS && i < n; i++){
            rcRaw[i] = d.ch[i];
        }
        rcLink.frames++;
        rcLink.lastFrameMs = millis();
        rcLink.anyFrame = true;
        good = true;
        return true;
    }
    // iBUS has no failsafe or lost-frame flag: a receiver that has lost the transmitter either
    // stops sending (caught by the frame age, see updateRcSignal()) or sends the failsafe
    // positions set on the transmitter, which look like sticks
    if (rcProtocol == pixeldrift::RC_PROTO_IBUS){
        if (!Ibus_rx.Read()){
            return false;
        }
        const gti::IbusData d = Ibus_rx.data();
        for (uint8_t i = 0; i < pixeldrift::MAX_RC_CHANNELS; i++){
            rcRaw[i] = d.ch[i];
        }
        rcLink.frames++;
        rcLink.lastFrameMs = millis();
        rcLink.anyFrame = true;
        good = true;
        return true;
    }
    if (!Sbus_rx.Read()){
        return false;
    }
    const gti::SbusData d = Sbus_rx.data();
    const uint8_t n = pixeldrift::MAX_RC_CHANNELS;
    // A real lost frame can't carry new stick moves. A receiver that flags frames whose
    // sticks move is misusing the flag, so from then on only its failsafe flag counts.
    // Only between two flagged frames: a receiver may jump to its failsafe positions on the
    // first lost frame, but after that they stay put. Nor after a failsafe frame: the sticks
    // move from the failsafe positions to the real ones as the transmitter comes back.
    if (d.lost_frame && rcLink.lostFlag && !d.failsafe && !rcLink.failsafeFlag && !rcLink.lostFlagIgnored &&
        rcChannelsMoved(rcRaw, d.ch, n)){
        rcLink.lostFlagIgnored = true;
        Terminal.println("[rc] The receiver sets SBUS \"lost frame\" on live frames, so only its failsafe flag counts");
    }
    for (uint8_t i = 0; i < n; i++){
        rcRaw[i] = d.ch[i];
    }
    rcLink.frames++;
    rcLink.lastFrameMs = millis();
    rcLink.anyFrame = true;
    rcLink.lostFlag = d.lost_frame;
    rcLink.failsafeFlag = d.failsafe;
    if (d.lost_frame) rcLink.lostFrames++;
    if (d.failsafe) rcLink.failsafeFrames++;
    good = !d.failsafe && (!d.lost_frame || rcLink.lostFlagIgnored);
    return true;
}

// Frames thrown away as broken since power-up, for the RC screen. Sanwa SSL frames end in a
// checksum, and the decoder only takes a frame whose checksum and channel values (500 to
// 2500 us) are right. After lost bytes it counts the broken frame and starts again at the
// next header or quiet gap, so it can't stay locked on the wrong byte the way SBUS could.
// iBUS counts each burst between quiet gaps that wasn't only whole frames with a good checksum.
uint32_t SerialRC_badFrames(){
    if (rcProtocol == pixeldrift::RC_PROTO_SANWA){
        return Ssl_rx.bad_frames();
    }
    if (rcProtocol == pixeldrift::RC_PROTO_IBUS){
        return Ibus_rx.bad_frames();
    }
    return Sbus_rx.bad_frames();
}

// Once a loop: the frame rate for the RC screen
void SerialRC_updateRate(){
    const uint32_t now = millis();
    if (now - rcLinkSecondMs >= 1000){
        rcLink.framesPerSec = rcLink.frames - rcLinkSecondFrames;
        rcLinkSecondFrames = rcLink.frames;
        rcLinkSecondMs = now;
    }
}

void SerialRC_SetChannelLimts();
long SerialRC_remap(uint8_t channel, long pulse, long outMin, long outMax);
uint16_t SerialRC_getRangeCenter(uint8_t channel);
uint16_t SerialRC_getRange(uint8_t channel );
long SerialRC_mapDeadzonePulse(uint8_t channel, long outMin, long outMax, uint16_t zoneUs);
uint16_t SerialRC_getRange(uint8_t channel );
uint16_t SerialRC_getRangeMin(uint8_t channel );
uint16_t SerialRC_getRangeMax(uint8_t channel );
uint16_t SerialRC_getRangeCenter(uint8_t channel );
bool SerialRC_pulseValidator(uint8_t channel, unsigned long pulse);

void SerialRC_init(){
    for(uint8_t i = 0; i < pixeldrift::MAX_RC_CHANNELS; i++){
        pulseMin[i] = 32; // FlySky SBUS measured
        pulseMax[i] = 1952; // FlySky SBUS measured
        PulseCenter[i] = 992; // FlySky SBUS measured
    }            
    SerialRC_SetChannelLimts();
    /* Begin the Serial communication */
    SerialRC_begin();         
};

// The channel's reading, held inside its calibrated range and, if the channel is reversed
// (config.json rc.reverse), mirrored within that range. Everything that reads a serial channel
// comes through here, so steering, throttle and the aux switches all see the corrected direction.
uint16_t SerialRC_getPulse(uint8_t channel) {  
    uint16_t pulse = rcRaw[channel];
    if      (pulse < pulseMin[channel]) pulse = pulseMin[channel];
    else if (pulse > pulseMax[channel]) pulse = pulseMax[channel];
    if (pixeldrift::config.rc.reverse[channel]) pulse = pulseMin[channel] + pulseMax[channel] - pulse;
    return pulse;
};

float SerialRC_getAngle(uint8_t channel) {
    static const long ScaleFactor = 100;  // for integer to float precision
    const uint16_t pulse = SerialRC_getPulse(channel);
    long out = SerialRC_remap(channel, pulse, 0 * ScaleFactor, 180 * ScaleFactor);
    return (float) out / ScaleFactor;
};

float SerialRC_getPercent(uint8_t channel) {
    static const long ScaleFactor = 10000;  // for integer to float precision
    const uint16_t pulse = SerialRC_getPulse(channel);
    long out = SerialRC_remap(channel, pulse, 0 * ScaleFactor, 1 * ScaleFactor);
    // return (float) out / ScaleFactor;
    return (float) out / 100;
};

bool SerialRC_getBoolean(uint8_t channel) {
    const uint16_t pulse = SerialRC_getPulse(channel);
    return pulse > SerialRC_getRangeCenter(channel);
};

long SerialRC_map(uint8_t channel, long outMin, long outMax) {
    const uint16_t pulse = SerialRC_getPulse(channel);
    return SerialRC_remap(channel, pulse, outMin, outMax);
};

long SerialRC_mapDeadzone(uint8_t channel, long outMin, long outMax, float zonePercent) {
    if (abs(zonePercent) >= 1.0) return (outMin + outMax) / 2;  // deadzone >= full range, return deadzone value
    uint16_t zoneUs = SerialRC_getRange(channel) * abs(zonePercent);  // convert percentage to microsecond period
    return SerialRC_mapDeadzonePulse(channel, outMin, outMax, zoneUs);
}

long SerialRC_mapDeadzonePulse(uint8_t channel, long outMin, long outMax, uint16_t zoneUs) {
    const long outCenter = (outMin + outMax) / 2;  // midpoint of output values
    if (zoneUs > SerialRC_getRange(channel)) return outCenter;  // if deadzone bigger than range, we must be in it

    const uint16_t ctr = SerialRC_getRangeCenter(channel);

    const uint16_t zoneHalf = zoneUs / 2;  // for symmetry around the midpoint
    const uint16_t zoneLow = ctr - zoneHalf;
    const uint16_t zoneHigh = ctr + zoneHalf;

    const uint16_t pulse = SerialRC_getPulse(channel);

    long output = outCenter;  // default at center, i.e. in deadzone

    if (pulse < zoneLow) {  // below deadzone
        output = map(pulse, SerialRC_getRangeMin(channel), zoneLow, outMin, outCenter);
    }
    else if (pulse > zoneHigh) {  // above deadzone
        output = map(pulse, zoneHigh, SerialRC_getRangeMax(channel), outCenter, outMax);
    }

    return output;
}

uint16_t SerialRC_getRange(uint8_t channel ){
    return pulseMax[channel] - pulseMin[channel];
}

uint16_t SerialRC_getRangeMin(uint8_t channel ){
    return pulseMin[channel];
}

uint16_t SerialRC_getRangeMax(uint8_t channel ){
    return pulseMax[channel];
}

uint16_t SerialRC_getRangeCenter(uint8_t channel) {
    return ((pulseMax[channel] - pulseMin[channel]) / 2) + pulseMin[channel];  // 1500 us with default min/max
};

void SerialRC_setRangeMin(uint8_t channel, uint16_t min) {
    if(SerialRC_pulseValidator(channel, min)) pulseMin[channel] = min;
};

void SerialRC_setRangeMax(uint8_t channel, uint16_t max) {
    if (SerialRC_pulseValidator(channel, max)) pulseMax[channel] = max;
};

void SerialRC_setRange(uint8_t channel, uint16_t range) {
    SerialRC_setRangeMin(channel, PulseCenter[channel] - (range / 2));
    SerialRC_setRangeMax(channel, PulseCenter[channel] + (range / 2));
};

void SerialRC_setRange(uint8_t channel, uint16_t min, uint16_t max) {
    SerialRC_setRangeMin(channel, min);
    SerialRC_setRangeMax(channel, max);
};       

void SerialRC_resetRange(uint8_t channel) {
    SerialRC_setRange(channel, PulseDefaultRange);
}

bool SerialRC_pulseValidator(uint8_t channel, unsigned long pulse) {
    // Anything a serial receiver can send: SBUS 0..2047 (16..1968 measured), Sanwa and iBUS 500..2500 us.
    // The old 992 +/- 976 window threw away Sanwa ends above 1968 us, which moved its centre.
    (void)channel;
    return pulse >= pixeldrift::RC_CAL_MIN && pulse <= pixeldrift::RC_CAL_MAX;
};

long SerialRC_remap(uint8_t channel, long pulse, long outMin, long outMax){
    if (pulse <= pulseMin[channel]) return outMin;
    if (pulse >= pulseMax[channel]) return outMax;
    return ::map(pulse, pulseMin[channel], pulseMax[channel], outMin, outMax);
};

uint16_t SerialRC_getChannelState(uint8_t channel, uint8_t positions, uint16_t last){
    return switchPosition(SerialRC_getPulse(channel), pulseMin[channel], pulseMax[channel], positions, last);
}

// Throttle and steering neutral for a serial receiver (SBUS / Sanwa / iBUS), learned from the first good
// frames like a PWM receiver's (see PwmChannel), so a transmitter whose sticks don't rest exactly
// half way between the calibrated ends (trim, sub-trim, a 7:3 throttle split) still rests at 0.
// A reading isn't trusted if it's outside the middle half of the channel's range (a stick held at
// power-up) or if it moved while it was measured (a thumb on the stick, not a stick at rest). An
// untrusted reading at power-up falls back to the centre saved from an earlier run (see
// boot_info.h), or the middle of the range if there isn't one; on a re-measure the old neutral stays.
// A trusted one is saved. It is measured again whenever the RC page saves new ranges (see
// SerialRC_checkRangesChanged()), so a new range and its centre always go together without a reboot.
// After a restart the car didn't ask for (a brownout, crash or watchdog, usually mid-drive with a
// thumb on the throttle) it isn't measured at all: the saved centre is used straight away
// (SerialRC_startNeutral()).
const uint8_t SERIAL_LEARN_FRAMES = 40;   // about 0.3 s of SBUS or iBUS frames
struct SerialNeutral {
    uint16_t value     = 0;       // in receiver units, as the receiver sends it; 0 until learned
    uint8_t  learnLeft = SERIAL_LEARN_FRAMES;
    uint32_t learnSum  = 0;
    uint16_t learnMin  = UINT16_MAX;   // the lowest and highest reading while it's measured
    uint16_t learnMax  = 0;
    bool     remeasure = false;   // this round was asked for after power-up (keeps the old neutral if untrusted)
    bool     kept      = false;   // taken from the saved centre after an unexpected restart
    bool     fromSaved = false;   // taken from the saved centre at power-up (rc.learnCentre off)
};
static_assert(STEERING < 2 && THROTTLE < 2, "serialNeutral is indexed by channel");
SerialNeutral serialNeutral[2];   // [STEERING], [THROTTLE]

// True within 100 us of a centred stick, as the receiver type sends it: 992 for SBUS (1.6 counts per
// us), 1500 us for the others. The same window as a PWM receiver's (PWM_NEUTRAL_MAX_OFF). A reading
// here is trusted even outside the middle half of the range, because a range can be lopsided: with
// the brake end point turned down to 30 %, a centred throttle is only 23 % of the way up it.
bool SerialRC_nearStickCentre(int pulse){
    const bool sbus = rcProtocol == pixeldrift::RC_PROTO_SBUS;
    return abs(pulse - (sbus ? 992 : 1500)) <= (sbus ? 160 : 100);
}

// The neutral in use for CH1 or CH2: the learned one, or the middle of the calibrated range
// until one is learned (or if a new range no longer has it inside)
uint16_t SerialRC_neutral(uint8_t ch){
    const uint16_t n = serialNeutral[ch].value;
    if (n > pulseMin[ch] && n < pulseMax[ch]) return n;
    return SerialRC_getRangeCenter(ch);
}

bool SerialRC_learning(){
    return serialNeutral[STEERING].learnLeft > 0 || serialNeutral[THROTTLE].learnLeft > 0;
}

// How far a reading may wander while neutral is measured and still count as a stick at rest:
// 1/64 of the range (25 SBUS counts, about 3 % of a stick's travel each way). A sprung stick at rest
// moves a count or two.
uint16_t SerialRC_steadySpread(uint8_t ch){
    const uint16_t s = SerialRC_getRange(ch) / 64;
    return s < 6 ? 6 : s;
}

// The centre saved for this receiver type from an earlier run, if there is one inside the range
bool SerialRC_savedNeutral(uint8_t ch, uint16_t& value){
    uint16_t v = 0;
    if (!pixeldrift::neutralLoad(rcProtocol, ch == THROTTLE ? 1 : 0, v)) return false;
    if (v <= pulseMin[ch] || v >= pulseMax[ch]) return false;
    value = v;
    return true;
}

// Takes in the latest good frame's steering and throttle while their neutral is being measured
void SerialRC_learnNeutral(){
    for (uint8_t ch : {STEERING, THROTTLE}){
        SerialNeutral& n = serialNeutral[ch];
        if (n.learnLeft == 0) continue;
        n.learnSum += rcRaw[ch];
        if (rcRaw[ch] < n.learnMin) n.learnMin = rcRaw[ch];
        if (rcRaw[ch] > n.learnMax) n.learnMax = rcRaw[ch];
        if (--n.learnLeft > 0) continue;
        const int avg = n.learnSum / SERIAL_LEARN_FRAMES;
        const int mid = SerialRC_getRangeCenter(ch);
        const bool centred = abs(avg - mid) <= SerialRC_getRange(ch) / 4 ||   // the middle half of the range
                             SerialRC_nearStickCentre(avg);
        const bool steady = n.learnMax - n.learnMin <= SerialRC_steadySpread(ch);
        const char* why = "";
        uint16_t saved = 0;
        if (centred && steady){
            n.value = avg;
            pixeldrift::neutralSave(rcProtocol, ch == THROTTLE ? 1 : 0, n.value);
        }
        else if (n.remeasure){
            why = " (stick off centre or moving, kept the old neutral)";
        }
        else if (SerialRC_savedNeutral(ch, saved)){
            n.value = saved;
            why = " (stick off centre or moving at power-up, using the saved centre)";
        }
        else{
            n.value = 0;
            why = " (stick off centre or moving at power-up, using the middle of the range)";
        }
        n.kept = false;
        n.fromSaved = false;
        Terminal.printf("%s %s neutral %u%s (read %d, spread %u)\n", pixeldrift::rcProtocolName(rcProtocol),
                        ch == THROTTLE ? "throttle" : "steering", unsigned(SerialRC_neutral(ch)), why, avg,
                        unsigned(n.learnMax - n.learnMin));
        n.remeasure = false;
    }
}

// Picks how throttle and steering neutral start. Call in setup() after SerialRC_init().
//  - After a restart the car didn't ask for: the saved centre straight away, instead of measuring it
//    from frames that may come with a thumb on the throttle.
//  - With "Learn the centre at power-up" off (config.json rc.learnCentre): the saved centre, or the
//    middle of the range if none is saved. Nothing is measured.
//  - Otherwise (and for a channel with nothing saved after a restart) it is measured as usual.
void SerialRC_startNeutral(){
    const bool restarted = pixeldrift::bootWasUnexpected();
    const bool learn = pixeldrift::config.rc.learnCentre;
    if (!restarted && learn) return;
    for (uint8_t ch : {STEERING, THROTTLE}){
        SerialNeutral& n = serialNeutral[ch];
        uint16_t saved = 0;
        const char* name = ch == THROTTLE ? "throttle" : "steering";
        if (SerialRC_savedNeutral(ch, saved)){
            n.value = saved;
            n.learnLeft = 0;
            n.kept = restarted;
            n.fromSaved = !restarted;
            Terminal.printf("%s %s neutral %u, %s\n", pixeldrift::rcProtocolName(rcProtocol), name, unsigned(saved),
                            restarted ? "kept from before the restart" : "the saved centre (learning at power-up is off)");
        }
        else if (!learn){
            n.value = 0;
            n.learnLeft = 0;
            Terminal.printf("%s %s neutral %u, the middle of the range (learning at power-up is off, none saved)\n",
                            pixeldrift::rcProtocolName(rcProtocol), name, unsigned(SerialRC_neutral(ch)));
        }
    }
}

bool SerialRC_neutralKept(){
    return serialNeutral[STEERING].kept || serialNeutral[THROTTLE].kept;
}

bool SerialRC_neutralFromSaved(){
    return serialNeutral[STEERING].fromSaved || serialNeutral[THROTTLE].fromSaved;
}

// -100..100 % for CH1 (steering) or CH2 (throttle), measured from the learned neutral to the
// calibrated low / high end (config.json rc.cal), turned round if the channel is reversed
float SerialRC_neutralPercent(uint8_t ch){
    const int lo = pulseMin[ch], hi = pulseMax[ch];
    int pulse = rcRaw[ch];
    if (pulse < lo) pulse = lo;
    if (pulse > hi) pulse = hi;
    const int neutral = SerialRC_neutral(ch);
    const int d = pulse - neutral;
    const int span = d >= 0 ? hi - neutral : neutral - lo;
    float pct = span > 0 ? d * 100.0f / span : 0;
    if (pct > 100) pct = 100;
    if (pct < -100) pct = -100;
    if (pixeldrift::config.rc.reverse[ch]) pct = -pct;
    return pct;
}

// Measures throttle and steering neutral again from the next SERIAL_LEARN_FRAMES good frames, as at
// power-up. Called when the RC page saves new ranges: the page asks for the sticks to be let go
// before Save, so the centre is taken with them at rest. While it runs the car counts as stopped
// and straight, as it does at power-up.
void SerialRC_remeasureNeutral(){
    for (uint8_t ch : {STEERING, THROTTLE}){
        SerialNeutral& n = serialNeutral[ch];
        n.learnSum  = 0;
        n.learnMin  = UINT16_MAX;
        n.learnMax  = 0;
        n.learnLeft = SERIAL_LEARN_FRAMES;
        n.remeasure = true;
    }
    Terminal.println("Channel ranges changed: measuring throttle and steering neutral again");
}

// Re-measures neutral if config.json's serial ranges (rc.cal) differ from the last ones seen.
// Call after the page changes settings.
void SerialRC_checkRangesChanged(){
    if (pixeldrift::config.rc.protocol != rcProtocol) return;   // for the next receiver type, after a reboot
    static uint16_t lastLow[pixeldrift::MAX_RC_CHANNELS], lastHigh[pixeldrift::MAX_RC_CHANNELS];
    static bool have = false;
    bool changed = false;
    for (uint8_t i = 0; i < pixeldrift::MAX_RC_CHANNELS; i++){
        changed |= lastLow[i] != pixeldrift::config.rc.low[i] || lastHigh[i] != pixeldrift::config.rc.high[i];
        lastLow[i]  = pixeldrift::config.rc.low[i];
        lastHigh[i] = pixeldrift::config.rc.high[i];
    }
    if (have && changed && rcIsSerial()) SerialRC_remeasureNeutral();
    have = true;
}

CarStates carState[pixeldrift::MAX_RC_CHANNELS];
CarStates carStatePrev[pixeldrift::MAX_RC_CHANNELS];

// PWM pulses are measured by the Gaz Tech Industries RC PWM library (GazTech-Industries/RC_PWM_Decoder):
// MCPWM capture on the S3, GPIO interrupts on the C3
#include "rc_pwm_decoder.h"
#include <driver/gpio.h>

// Applies each channel's calibration (low / high reading) from config.json.
// Safe to call again after the calibration changes. Once the page picks another receiver type the
// ranges are for that one, so the receiver still in use until the reboot keeps the ones it has.
void SerialRC_SetChannelLimts(){
    if (pixeldrift::config.rc.protocol != rcProtocol) return;
    for (uint8_t ch = 0; ch < pixeldrift::MAX_RC_CHANNELS; ch++){
        SerialRC_setRange(ch, pixeldrift::config.rc.low[ch], pixeldrift::config.rc.high[ch]);
    }
};

// What the aux channels are asking for, by function. Set by updateAuxState() using the aux
// mapping in config.json. A function that no aux channel is mapped to is not "fitted".
struct AuxFunctionStates {
    bool      lightsFitted    = false;
    CarStates lights          = OFF;
    bool      highBeamFitted  = false;
    CarStates highBeam        = OFF;
    bool      underglowFitted = false;
    uint8_t   underglow       = pixeldrift::UGFX_OFF;   // the effect the switch position picks
    uint8_t   underglowAux    = 0;                      // which aux channel (0 = AUX1) is the underglow switch
    bool      hueFitted       = false;
    uint8_t   hue             = 0;
    bool      spectatorFitted = false;
    CarStates spectator       = OFF;
};
AuxFunctionStates auxFn;

// A PWM receiver's inputs (see rc_pwm_decoder.h). Started in setup() only when config.json picks a PWM
// receiver, because starting them takes the pins. Index order matches RC_INPUT_PINS and rc.pwmCal.
// The S3 measures all four with MCPWM capture (3 channels in group 0, the 4th in group 1), which
// doesn't share anything with the RMT LED outputs.
enum PwmInput : uint8_t { PWM_THROTTLE, PWM_STEERING, PWM_AUX1, PWM_AUX2, NUM_PWM_INPUTS };
static_assert(PWM_AUX2 - PWM_AUX1 + 1 == pixeldrift::RC_PWM_AUX, "one PWM input per PWM aux channel");
static_assert(NUM_PWM_INPUTS == pixeldrift::RC_PWM_INPUTS, "rc.pwmCal has one pair per PWM input");

// Neutral for throttle and steering, learned from the first pulses after power-up (like an ESC
// does), so a transmitter trimmed a little off 1500 us still rests at 0. A reading outside
// PWM_NEUTRAL_MAX_OFF of 1500 us (a stick held at power-up) isn't trusted, and 1500 is used.
// It is measured again whenever the RC page saves new PWM ranges (see PwmRC_remeasureNeutral()),
// so a new range and its centre always go together without a reboot.
const uint16_t PWM_NEUTRAL_US      = 1500;
const uint16_t PWM_NEUTRAL_MAX_OFF = 100;
const uint8_t  PWM_LEARN_PULSES    = 25;    // about half a second at 50 Hz
// How far the filtered pulse may wander while neutral is measured and still count as a stick at rest.
// A stick at rest reads within a few us after the median filter; a thumb holding a throttle doesn't.
const uint16_t PWM_STEADY_SPREAD_US = 20;

struct PwmChannel {
    uint32_t lastCount = 0;
    uint16_t hist[3]   = {};    // the last three pulses, for a median that throws out a lone glitch
    uint8_t  histPos   = 0;
    bool     seen      = false;
    uint16_t us        = 0;     // filtered reading (median of the last three pulses)
    uint16_t neutralUs = PWM_NEUTRAL_US;
    uint8_t  learnLeft = PWM_LEARN_PULSES;
    uint32_t learnSum  = 0;
    uint16_t learnMin  = UINT16_MAX;   // the lowest and highest pulse while neutral is measured
    uint16_t learnMax  = 0;
    uint32_t lastMs    = 0;     // when the last pulse came in
    bool     remeasure = false;   // this round was asked for after power-up (keeps the old neutral if untrusted)
    bool     kept      = false;   // taken from the saved centre after an unexpected restart
    bool     fromSaved = false;   // taken from the saved centre at power-up (rc.learnCentre off)
};
PwmChannel pwmCh[NUM_PWM_INPUTS];
gti::PwmRx Pwm_rx;
constexpr uint8_t NUM_PWM_WIRES = sizeof(RC_INPUT_PINS);   // decoder inputs: 4, or 2 on a two-wire board

// Which wire (decoder input, index into RC_INPUT_PINS) feeds PWM input i, or NO_PWM_WIRE if none does.
// A two-wire board has throttle on wire 0 and steering or Aux 1 on wire 1 (config.json rc.pwmWire2);
// its other inputs never get a pulse, so they read as unplugged.
constexpr uint8_t NO_PWM_WIRE = 0xFF;
uint8_t pwmWireOf(uint8_t i){
    #if defined (PWM_TWO_WIRES)
        if (i == PWM_THROTTLE) return 0;
        const uint8_t second = pixeldrift::config.rc.pwmWire2 == pixeldrift::PWM_WIRE2_AUX1 ? PWM_AUX1 : PWM_STEERING;
        return i == second ? 1 : NO_PWM_WIRE;
    #else
        return i;
    #endif
}

void PwmRC_init(){
    Pwm_rx.Begin(RC_INPUT_PINS, NUM_PWM_WIRES);
    // Pull-down only: the RX pin (Aux 2) comes out of reset with its pull-up on, and with both an
    // unplugged wire would float half way and could read as pulses
    for (uint8_t pin : RC_INPUT_PINS){
        gpio_pullup_dis(gpio_num_t(pin));
        gpio_pulldown_en(gpio_num_t(pin));
    }
    Terminal.printf("PWM receiver inputs: %s\n", Pwm_rx.method());
}

static uint16_t median3(uint16_t a, uint16_t b, uint16_t c){
    if (a > b){ const uint16_t t = a; a = b; b = t; }
    if (b > c){ b = c; }
    return a > b ? a : b;
}

// The throttle (PWM_THROTTLE) or steering (PWM_STEERING) centre saved from an earlier run (see
// boot_info.h), if there is one close enough to 1500 us to be trusted
bool PwmRC_savedNeutral(uint8_t i, uint16_t& value){
    uint16_t v = 0;
    if (!pixeldrift::neutralLoad(rcProtocol, i == PWM_THROTTLE ? 1 : 0, v)) return false;
    if (abs((int)v - (int)PWM_NEUTRAL_US) > PWM_NEUTRAL_MAX_OFF) return false;
    value = v;
    return true;
}

// Takes in a new pulse on input i, if one has come since the last call. Returns whether one did.
bool PwmRC_update(uint8_t i){
    const uint8_t wire = pwmWireOf(i);
    if (wire == NO_PWM_WIRE) return false;
    PwmChannel& c = pwmCh[i];
    const gti::PwmData r = Pwm_rx.data(wire);
    if (r.count == c.lastCount){
        return false;
    }
    c.lastCount = r.count;
    c.lastMs = millis();
    if (!c.seen){
        c.hist[0] = c.hist[1] = c.hist[2] = r.us;
        c.seen = true;
    }
    c.hist[c.histPos] = r.us;
    c.histPos = (c.histPos + 1) % 3;
    c.us = median3(c.hist[0], c.hist[1], c.hist[2]);
    if (c.learnLeft > 0){
        c.learnSum += c.us;
        if (c.us < c.learnMin) c.learnMin = c.us;
        if (c.us > c.learnMax) c.learnMax = c.us;
        if (--c.learnLeft == 0){
            const uint16_t avg = c.learnSum / PWM_LEARN_PULSES;
            const bool centred = abs((int)avg - (int)PWM_NEUTRAL_US) <= PWM_NEUTRAL_MAX_OFF;
            const bool steady = c.learnMax - c.learnMin <= PWM_STEADY_SPREAD_US;
            const bool stick = i == PWM_THROTTLE || i == PWM_STEERING;
            const char* why = "";
            uint16_t saved = 0;
            // Untrusted at power-up: the saved centre, or 1500. Untrusted on a later re-measure: keep what we had.
            if (centred && steady){
                c.neutralUs = avg;
                if (stick) pixeldrift::neutralSave(rcProtocol, i == PWM_THROTTLE ? 1 : 0, avg);
            }
            else if (c.remeasure){
                why = " (stick off centre or moving, kept the old neutral)";
            }
            else if (stick && PwmRC_savedNeutral(i, saved)){
                c.neutralUs = saved;
                why = " (stick off centre or moving at power-up, using the saved centre)";
            }
            else{
                c.neutralUs = PWM_NEUTRAL_US;
                why = " (stick off centre or moving at power-up, using 1500)";
            }
            c.kept = false;
            c.fromSaved = false;
            if (stick){
                Terminal.printf("PWM %s neutral %u us%s (read %u, spread %u)\n", i == PWM_THROTTLE ? "throttle" : "steering",
                                unsigned(c.neutralUs), why, unsigned(avg), unsigned(c.learnMax - c.learnMin));
            }
            c.remeasure = false;
        }
    }
    return true;
}

// Picks how throttle and steering neutral start, as SerialRC_startNeutral() does for a serial
// receiver: the saved centre after an unexpected restart, the saved centre (or 1500 us) with learning
// at power-up off, otherwise measured. Call in setup() after PwmRC_init().
void PwmRC_startNeutral(){
    const bool restarted = pixeldrift::bootWasUnexpected();
    const bool learn = pixeldrift::config.rc.learnCentre;
    if (!restarted && learn) return;
    for (uint8_t i : {PWM_THROTTLE, PWM_STEERING}){
        PwmChannel& c = pwmCh[i];
        uint16_t saved = 0;
        const char* name = i == PWM_THROTTLE ? "throttle" : "steering";
        if (PwmRC_savedNeutral(i, saved)){
            c.neutralUs = saved;
            c.learnLeft = 0;
            c.kept = restarted;
            c.fromSaved = !restarted;
            Terminal.printf("PWM %s neutral %u us, %s\n", name, unsigned(saved),
                            restarted ? "kept from before the restart" : "the saved centre (learning at power-up is off)");
        }
        else if (!learn){
            c.neutralUs = PWM_NEUTRAL_US;
            c.learnLeft = 0;
            Terminal.printf("PWM %s neutral %u us (learning at power-up is off, none saved)\n", name, unsigned(PWM_NEUTRAL_US));
        }
    }
}

// -100..100 % from a pulse, measured from the learned neutral to the input's calibrated
// low / high end (config.json rc.pwmCal, learned on the RC page; 1000 / 2000 us by default),
// turned round if the channel is reversed
float PwmRC_percent(uint8_t i){
    const PwmChannel& c = pwmCh[i];
    const int lo = pixeldrift::config.rc.pwmLow[i];
    const int hi = pixeldrift::config.rc.pwmHigh[i];
    int neutral = c.neutralUs;
    if (neutral <= lo || neutral >= hi) neutral = (lo + hi) / 2;   // a neutral outside the range can't be right
    const int d = (int)c.us - neutral;
    const int span = d >= 0 ? hi - neutral : neutral - lo;
    float pct = span > 0 ? d * 100.0f / span : 0;
    if (pct > 100) pct = 100;
    if (pct < -100) pct = -100;
    // Reversed (config.json rc.reverse): the throttle input uses CH2's switch, steering CH1's
    const uint8_t ch = i == PWM_THROTTLE ? THROTTLE : i == PWM_STEERING ? STEERING : pixeldrift::MAX_RC_CHANNELS;
    if (ch < pixeldrift::MAX_RC_CHANNELS && pixeldrift::config.rc.reverse[ch]) pct = -pct;
    return pct;
}

bool PwmRC_learning(uint8_t i){
    return pwmCh[i].learnLeft > 0;
}

// An aux input's reading (PWM_AUX1 + k is AUX1 + k): a switch position from its calibrated low / high
// ends (rc.pwmCal), or 0..255 for a knob, as for a serial receiver. Reversed with AUX1 + k's switch.
uint16_t PwmRC_auxValue(uint8_t k){
    const uint8_t i = PWM_AUX1 + k;
    const pixeldrift::AuxChannel& aux = pixeldrift::config.rc.aux[k];
    const uint16_t lo = pixeldrift::config.rc.pwmLow[i];
    const uint16_t hi = pixeldrift::config.rc.pwmHigh[i];
    uint16_t us = pwmCh[i].us;
    if (us < lo) us = lo;
    if (us > hi) us = hi;
    if (pixeldrift::config.rc.reverse[RC_FIRST_AUX_CH + k]) us = lo + hi - us;
    if (aux.function == pixeldrift::AUX_FN_UNDERGLOW_HUE){
        return hi > lo ? (uint32_t)(us - lo) * 255 / (hi - lo) : 0;   // a knob: 0..255
    }
    return switchPosition(us, lo, hi, aux.positions, auxVal[k]);
}

// Measures throttle and steering neutral again from the next PWM_LEARN_PULSES pulses (about half
// a second), as at power-up. Called when the RC page saves new PWM ranges: the page asks for the
// sticks to be let go before Save, so the centre is taken with them at rest. While it runs the car
// counts as stopped and straight, as it does at power-up.
void PwmRC_remeasureNeutral(){
    for (uint8_t i : {PWM_THROTTLE, PWM_STEERING}){
        PwmChannel& c = pwmCh[i];
        c.learnSum  = 0;
        c.learnMin  = UINT16_MAX;
        c.learnMax  = 0;
        c.learnLeft = PWM_LEARN_PULSES;
        c.remeasure = true;
    }
    Terminal.println("PWM ranges changed: measuring throttle and steering neutral again");
}

// Re-measures neutral if config.json's PWM ranges (rc.pwmCal) differ from the last ones seen.
// Call after the page changes settings.
void PwmRC_checkRangesChanged(){
    static uint16_t lastLow[NUM_PWM_INPUTS], lastHigh[NUM_PWM_INPUTS];
    static bool have = false;
    bool changed = false;
    for (uint8_t i = 0; i < NUM_PWM_INPUTS; i++){
        changed |= lastLow[i] != pixeldrift::config.rc.pwmLow[i] || lastHigh[i] != pixeldrift::config.rc.pwmHigh[i];
        lastLow[i]  = pixeldrift::config.rc.pwmLow[i];
        lastHigh[i] = pixeldrift::config.rc.pwmHigh[i];
    }
    if (have && changed && !rcIsSerial()) PwmRC_remeasureNeutral();
    have = true;
}


// Takes a -100..100 % reading and zeroes the middle deadbandPct either side of neutral. Past the
// deadband the reading is stretched back to the full range, so full stick still reads 100 %.
float applyDeadband(float pct, uint8_t deadbandPct){
    if (deadbandPct >= 100) return 0;
    const float mag = fabsf(pct);
    if (mag <= deadbandPct) return 0;
    const float out = (mag - deadbandPct) * 100.0f / (100 - deadbandPct);
    return pct < 0 ? -out : out;
}

// The receiver signal. It counts as lost when nothing good has come for RC_LOST_MS (a serial
// frame, or a throttle pulse from a PWM receiver), while an SBUS receiver says it has lost the
// transmitter (its failsafe flag), and from power-up until the first one. While it's lost the
// car counts as stopped and straight, and the aux switches keep their last positions.
const uint32_t RC_LOST_MS = 500;
uint32_t rcLastGoodMs = 0;
bool rcEverGood = false;
bool rcSignalLost = true;

// Why the signal counts as lost, in a few words, for the serial log and the settings page.
// Only meaningful while rcSignalLost is true.
const char* rcLostReason(){
    if (!rcIsSerial()){
        return "no throttle pulses";
    }
    if (!rcLink.anyFrame || int32_t(millis() - rcLink.lastFrameMs) >= int32_t(RC_LOST_MS)){
        return rcLink.uartErrors ? "no frames, but there are serial errors on the RX pin" : "no frames";
    }
    if (rcLink.failsafeFlag){
        return "the receiver is in failsafe";
    }
    if (rcLink.lostFlag && !rcLink.lostFlagIgnored){
        return "the receiver is losing frames from the transmitter";
    }
    return "no good frames";
}

// Call once a loop, with whether a good frame or pulse came in since the last call
void updateRcSignal(bool good){
    const uint32_t now = millis();
    if (good){
        rcLastGoodMs = now;
        rcEverGood = true;
    }
    const bool lost = !rcEverGood || (now - rcLastGoodMs) >= RC_LOST_MS;
    if (lost != rcSignalLost){
        rcSignalLost = lost;
        if (lost){
            Terminal.printf("Receiver signal lost (%s)\n", rcLostReason());
        }
        else{
            Terminal.println("Receiver signal back");
        }
    }
}

uint32_t turnSignalStartMs = 0;

// With the turn signals switched off in config.json the car always counts as not turning.
void updateSteeringState(){
    CarStates newState = NOT_TURNING;
    if (pixeldrift::config.features.turnSignals){
        // A turn starts past 30 degrees and ends back under 25, so a wheel held near 30 can't
        // flick the turn signal on and off.
        const float keep = 25.0f, start = 30.0f;
        if (steeringAngle < -start || (carState[STEERING] == TURNING_LEFT && steeringAngle < -keep)){
            newState = TURNING_LEFT;
        }
        else if (steeringAngle > start || (carState[STEERING] == TURNING_RIGHT && steeringAngle > keep)){
            newState = TURNING_RIGHT;
        }
    }
    if (newState != carState[STEERING]){
        turnSignalStartMs = millis();  // restart the flash, so a new turn always starts with the lamp on
    }
    carState[STEERING] = newState;
};


bool reverseActive = false;
uint8_t throttleTriggerCtr = 0;

// Throttle and brake count from 5 %, and only stop counting back under 3 %, so a reading near
// the edge can't flick between idle and driving (which restarts the hazard timer and confuses
// the brake / reverse sequence). Turbo works the same way, 2 % under its trigger, and is always
// driving forward too, so a trigger of 1 or 2 % can't leave turbo on at rest.
const int THROTTLE_ON_PCT  = 5;
const int THROTTLE_OFF_PCT = 3;
const int TURBO_OFF_GAP    = 2;

void updateThrottleState(){
    const CarStates prev = carState[THROTTLE];
    const bool wasForward = prev == DRIVING || prev == TURBO;
    const bool wasBack    = prev == BRAKING || prev == REVERSING;
    const int  turboOn    = pixeldrift::config.timings.turboTrigger;
    const bool back    = throttlePercent <= -THROTTLE_ON_PCT || (wasBack && throttlePercent <= -THROTTLE_OFF_PCT);
    const bool forward = throttlePercent >= THROTTLE_ON_PCT  || (wasForward && throttlePercent >= THROTTLE_OFF_PCT);
    const bool turbo   = forward && (throttlePercent >= turboOn || (prev == TURBO && throttlePercent >= turboOn - TURBO_OFF_GAP));

    if (back){
        if(throttleTriggerCtr == 0){
            carState[THROTTLE] = BRAKING;
            throttleTriggerCtr = 1;
        }
        if( reverseActive ){
            carState[THROTTLE] = REVERSING;
        }
    }
    else if (turbo){
        carState[THROTTLE] = TURBO;
        throttleTriggerCtr = 0;
        reverseActive = false;
    }
    else if (forward){
        carState[THROTTLE] = DRIVING;
        throttleTriggerCtr = 0;
        reverseActive = false;
    }
    else{
        carState[THROTTLE] = IDLING;
        if(throttleTriggerCtr == 1){
            reverseActive = true;
        }
        else{
            reverseActive = false;
        }
    }
};

// True if an aux channel is mapped to "lights" in config.json (serial receivers only)
bool lightsSwitchFitted(){
    return auxFn.lightsFitted;
}

// Without a lights switch the lights come on at boot and whenever the throttle is used,
// and turn off after the throttle has been idle for lightsIdleOffMs.
uint32_t lightsIdleStartMs = 0;
bool autoLightsOn = true;

// Call after updateThrottleState() and updateAuxState()
void updateAutoLightsState(){
    const uint32_t now = millis();
    if (carState[THROTTLE] != IDLING){
        lightsIdleStartMs = now;
    }
    if (pixeldrift::config.timings.lightsIdleOffMs){
        const bool lightsOn = (now - lightsIdleStartMs) < pixeldrift::config.timings.lightsIdleOffMs;
        if (lightsOn != autoLightsOn){
            autoLightsOn = lightsOn;
            if (!lightsSwitchFitted()){
                Terminal.println(autoLightsOn ? "Lights ON (throttle input)" : "Lights OFF (throttle idle)");
            }
        }
    }
    else{
        autoLightsOn = true;  // no idle-off time, so the lights are always on
    }
}

bool mainLightsOn(){
    if (pixeldrift::webPreviewLights()){
        return true;  // the settings page's "Lights on" switch, for checking the LEDs without a receiver
    }
    if (auxFn.lightsFitted){
        return auxFn.lights == ON;
    }
    return autoLightsOn;
}

uint32_t hazardIdleStartMs = 0;
uint32_t hazardStartMs = 0;   // when the hazards last started, so the first flash is always on
bool hazardsActive = false;

// Call after updateThrottleState() and updateAuxState().
// The idle timer only counts while the main lights are on, the throttle is idle and the hazards
// are switched on in config.json. A lost receiver signal counts as idle, like any stopped car.
void updateHazardState(){
    const uint32_t now = millis();
    const bool idle = pixeldrift::config.features.hazards && mainLightsOn() && carState[THROTTLE] == IDLING;
    if (!idle){
        hazardIdleStartMs = now;
    }
    // Checking idle too means a time of 0 starts them as soon as the car stops, not while it's driving
    const bool idleTimedOut = idle && (now - hazardIdleStartMs) >= pixeldrift::config.timings.hazardIdleMs;
    if (idleTimedOut != hazardsActive){
        hazardsActive = idleTimedOut;
        hazardStartMs = now;
        Terminal.println(hazardsActive ? "Hazards ON" : "Hazards OFF");
    }
};

// Turns each aux channel's reading into the state of the function config.json maps it to.
// carState[AUXn] gets the same state, for the serial print. A PWM receiver's CH3 / CH4 are AUX1 /
// AUX2, and count only while their wire is sending pulses.
void updateAuxState(){
    auxFn = AuxFunctionStates();
    for (uint8_t i = 0; i < rcNumAux(); i++){
        if (!rcAuxConnected(i)){
            carState[RC_FIRST_AUX_CH + i] = OFF;
            continue;
        }
        const uint16_t val = auxVal[i];
        CarStates state = OFF;
        switch (pixeldrift::config.rc.aux[i].function){
            case pixeldrift::AUX_FN_LIGHTS:
                state = val ? ON : OFF;  // position 0 = off, any other = on
                if (!auxFn.lightsFitted){
                    auxFn.lightsFitted = true;
                    auxFn.lights = state;
                }
                break;
            case pixeldrift::AUX_FN_HIGH_BEAM:
                state = val ? ON : OFF;
                if (!auxFn.highBeamFitted){
                    auxFn.highBeamFitted = true;
                    auxFn.highBeam = state;
                }
                break;
            case pixeldrift::AUX_FN_UNDERGLOW: {
                // Each position's effect is in config.json (underglow.switch)
                const uint8_t fx = (val < pixeldrift::UG_SWITCH_POSITIONS) ? pixeldrift::config.underglow.sw[val]
                                                                            : (uint8_t)pixeldrift::UGFX_OFF;
                state = (fx == pixeldrift::UGFX_OFF) ? OFF : ON;
                if (!auxFn.underglowFitted){
                    auxFn.underglowFitted = true;
                    auxFn.underglow = fx;
                    auxFn.underglowAux = i;
                }
                break;
            }
            case pixeldrift::AUX_FN_UNDERGLOW_HUE:
                state = ON;
                if (!auxFn.hueFitted){
                    auxFn.hueFitted = true;
                    auxFn.hue = (val > 255) ? 255 : val;
                }
                break;
            case pixeldrift::AUX_FN_SPECTATOR:
                state = val ? ON : OFF;  // position 0 = off, any other = on
                if (!auxFn.spectatorFitted){
                    auxFn.spectatorFitted = true;
                    auxFn.spectator = state;
                }
                break;
            default:
                break;
        }
        carState[RC_FIRST_AUX_CH + i] = state;
    }
};

const char* carStateName(uint8_t state){
    switch (state){
    case DRIVING: return "DRIVING";
    case TURBO: return "TURBO";
    case BRAKING: return "BRAKING";
    case REVERSING: return "REVERSING";
    case IDLING: return "IDLING";
    case TURNING_LEFT: return "TURNING_LEFT";
    case TURNING_RIGHT: return "TURNING_RIGHT";
    case NOT_TURNING: return "NOT_TURNING";
    case ON: return "ON";
    case OFF: return "OFF";
    default: return "UNKNOWN";
    }
}

void PrintCarState(uint8_t state){
    Terminal.print(carStateName(state));
}


void updateCarStates(){
    updateSteeringState();
    updateThrottleState();
    updateAuxState();
    updateAutoLightsState();
    updateHazardState();
    // PWM: steering, throttle and AUX1 / AUX2 (carState[GYRO] never changes, so it isn't printed)
    const uint8_t numStates = rcIsSerial() ? rcChannels : RC_FIRST_AUX_CH + rcNumAux();
    for (uint8_t i = 0; i < numStates; i++) {
        if(carState[i] != carStatePrev[i]){
            Terminal.print("CarState ");
            Terminal.print(i+1);
            Terminal.print(" ");
            PrintCarState(carState[i]); Terminal.println();            
            carStatePrev[i] = carState[i];
        }
    }
};


uint16_t printcounter = 0;

void updateSerialRcValues(){
        bool goodFrame = false;
        if (SerialRC_read(goodFrame)) {
            if (goodFrame) SerialRC_learnNeutral();
            /* Display the received data */
            #if defined(RC_INPUT_TEST) || defined(DEBUG_PRINT)
                if (printcounter > 100){
                    for (int8_t i = 0; i < rcChannels; i++) {
                        Terminal.print(rcRaw[i]);
                        Terminal.print("\t");
                    }
                    Terminal.println();
                    // printcounter = 0;
                }            
                /* Display lost frames and failsafe data */
                // Terminal.print(data.lost_frame);
                // Terminal.print("\t");
                // Terminal.println(data.failsafe);      
                // printcounter++;
            #endif
        } 
        updateRcSignal(goodFrame);
        SerialRC_updateRate();
        #if !defined(RC_INPUT_TEST)
            if (rcSignalLost || SerialRC_learning()){
                // Stopped and straight, also while throttle and steering neutral are measured.
                // While the signal is lost the aux switches keep their last positions.
                steeringAngle = 0;
                throttlePercent = 0;
            }
            else if (goodFrame){
                // From the learned neutral to the calibrated ends, -100..100 %. Only from good frames:
                // a failsafe or lost frame can hold the receiver's failsafe positions, so until the
                // signal counts as lost (RC_LOST_MS) the car carries on with the last real sticks.
                steeringAngle = applyDeadband(SerialRC_neutralPercent(STEERING), pixeldrift::config.rc.steeringDeadband) * 0.9f;
                throttlePercent = lroundf(applyDeadband(SerialRC_neutralPercent(THROTTLE),
                                                        pixeldrift::config.rc.throttleDeadband));
            }
            if (goodFrame && !rcSignalLost){
                for (uint8_t i = 0; i < rcNumAux(); i++){
                    const pixeldrift::AuxChannel& aux = pixeldrift::config.rc.aux[i];
                    const uint8_t ch = RC_FIRST_AUX_CH + i;
                    auxVal[i] = (aux.function == pixeldrift::AUX_FN_UNDERGLOW_HUE)
                              ? SerialRC_map(ch, 0, 255)                     // a knob: 0..255
                              : SerialRC_getChannelState(ch, aux.positions, auxVal[i]); // a switch: its position
                }
            }
        #endif

        if (printcounter > 100){
            #if defined(DEBUG_PRINT)
                Terminal.print("Steering Angle ");
                Terminal.println(steeringAngle);
                Terminal.print("Throttle ");
                PrintCarState(carState[THROTTLE]); Terminal.println();            
                Terminal.print(rcRaw[THROTTLE]);
                Terminal.print("\t");
                Terminal.print("% ");
                Terminal.println(throttlePercent);
                for (uint8_t i = 0; i < rcNumAux(); i++){
                    const uint8_t ch = RC_FIRST_AUX_CH + i;
                    Terminal.print("Aux");
                    Terminal.print(i + 1);
                    Terminal.print(" ");
                    Terminal.print(pixeldrift::auxFunctionName(pixeldrift::config.rc.aux[i].function));
                    Terminal.print("\t");
                    PrintCarState(carState[ch]);
                    Terminal.print("\tPercent ");
                    Terminal.print(SerialRC_getPercent(ch));
                    Terminal.print("\t");
                    Terminal.println(auxVal[i]);
                }
                Terminal.println("- - - - - -");
            #endif
            printcounter = 0;
        }
        printcounter++;
}

// Two-wire boards: when the RC page moves the second wire between steering and Aux 1, both start
// afresh, so the one it left reads as unplugged (steering straight, Aux 1 not a switch) and the one
// it joined learns its neutral again from its first pulses, as at power-up. With learning at power-up
// off (rc.learnCentre), steering takes the saved centre, or 1500 us, instead.
void PwmRC_checkWire2Changed(){
    #if defined (PWM_TWO_WIRES)
        static uint8_t last = pixeldrift::config.rc.pwmWire2;
        if (pixeldrift::config.rc.pwmWire2 == last) return;
        last = pixeldrift::config.rc.pwmWire2;
        pwmCh[PWM_STEERING] = PwmChannel();
        pwmCh[PWM_AUX1]     = PwmChannel();
        // Skip pulses already counted on the wire, so the first one read is a new one
        pwmCh[last == pixeldrift::PWM_WIRE2_AUX1 ? PWM_AUX1 : PWM_STEERING].lastCount = Pwm_rx.data(1).count;
        if (!pixeldrift::config.rc.learnCentre){
            PwmChannel& c = pwmCh[PWM_STEERING];
            uint16_t saved = 0;
            c.fromSaved = PwmRC_savedNeutral(PWM_STEERING, saved);
            c.neutralUs = c.fromSaved ? saved : PWM_NEUTRAL_US;
            c.learnLeft = 0;
        }
        pwmAuxLive[0] = false;
        steeringAngle = 0;
        Terminal.printf("PWM second wire (%s) is now %s\n", RC_INPUT_PIN_LABELS[1],
                        last == pixeldrift::PWM_WIRE2_AUX1 ? "Aux 1" : "steering");
    #endif
}

void updatePwmRcValues(){
    PwmRC_checkWire2Changed();
    const bool newThrottle = PwmRC_update(PWM_THROTTLE);
    const bool newSteering = PwmRC_update(PWM_STEERING);
    for (uint8_t i = PWM_AUX1; i <= PWM_AUX2; i++) PwmRC_update(i);
    updateRcSignal(newThrottle);  // the signal is the throttle: a new throttle pulse since the last read
    static uint32_t lostMs = 0;   // when the signal was last lost
    if (rcSignalLost){
        lostMs = millis();
    }
    else{
        // Aux 1 / Aux 2 (CH3 / CH4): a wire counts while its pulses keep coming, as the throttle's do.
        // While the signal is lost they keep their last positions, as a serial receiver's switches do, and
        // when it comes back they keep them until their own first pulse, which comes after the throttle's.
        const uint32_t now = millis();
        for (uint8_t k = 0; k < pixeldrift::RC_PWM_AUX; k++){
            const PwmChannel& c = pwmCh[PWM_AUX1 + k];
            const bool waiting = pwmAuxLive[k] && (now - lostMs) < RC_LOST_MS;
            pwmAuxLive[k] = c.seen && (waiting || (now - c.lastMs) < RC_LOST_MS);
            if (pwmAuxLive[k]) auxVal[k] = PwmRC_auxValue(k);
        }
    }
    if (rcSignalLost || PwmRC_learning(PWM_THROTTLE)){
        // Stopped and straight (also while the throttle neutral is being learned)
        steeringAngle = 0;
        throttlePercent = 0;
        return;
    }
    if (newSteering && !PwmRC_learning(PWM_STEERING)){
        // Only from a real pulse, so a car with no steering lead reads straight
        steeringAngle = applyDeadband(PwmRC_percent(PWM_STEERING), pixeldrift::config.rc.steeringDeadband) * 0.9f;  // -90..90
    }
    else if (millis() - pwmCh[PWM_STEERING].lastMs >= RC_LOST_MS){
        steeringAngle = 0;   // the steering lead came off (the throttle still works): straight, not stuck in a turn
    }
    if (newThrottle){
        throttlePercent = lroundf(applyDeadband(PwmRC_percent(PWM_THROTTLE), pixeldrift::config.rc.throttleDeadband));
    }
    #if defined(RC_INPUT_TEST) || defined(DEBUG_PRINT)
        static uint32_t lastPrintMs = 0;
        if (millis() - lastPrintMs >= 500){
            lastPrintMs = millis();
            Terminal.printf("PWM us steer %u thr %u aux1 %u aux2 %u | throttle %d %% steering %.1f deg | aux %d %d\n",
                            pwmCh[PWM_STEERING].us, pwmCh[PWM_THROTTLE].us, pwmCh[PWM_AUX1].us, pwmCh[PWM_AUX2].us,
                            throttlePercent, steeringAngle,
                            pwmAuxLive[0] ? (int)auxVal[0] : -1, pwmAuxLive[1] ? (int)auxVal[1] : -1);
        }
    #endif
}

void updateRCValues(){
    if (rcIsSerial()){
        updateSerialRcValues();
    }
    else{
        updatePwmRcValues();
    }
};


// Called every loop, after initRunningMode() / initDarkMode() have set every lamp's base colour.
// Phase is timed from when the turn started (see updateSteeringState()), so the first flash is always on.
// During the off phase the TURN lamps keep their base (Running or Dark) colour.
void serviceSteeringSignalLamps(){
    LampType turnLamps;
    if (carState[STEERING] == TURNING_LEFT){
        turnLamps = TURN_LEFT;
    }
    else if (carState[STEERING] == TURNING_RIGHT){
        turnLamps = TURN_RIGHT;
    }
    else{
        return;
    }
    const uint32_t turnElapsedMs = millis() - turnSignalStartMs;
    const bool flashOn = ((turnElapsedMs / pixeldrift::config.timings.turnBlinkMs) % 2) == 0;
    if (flashOn){
        setLampsToMode(turnLamps, LAMP_FUNCTION);
    }
}


// ---------- Underglow effects ----------
// What each one does is in pixeldrift::UnderglowFx (config.h). Their colours are the underglow colour
// slots' hue and saturation; their brightness is ugLevel, capped by the underglow brightness limit.
// The speed (config.json underglow.speed, 1..10) sets how fast they move: 5 is the speed they had
// before they could be changed.

// The underglow's brightness: config.json's underglow.brightness, except while the Steering dimmer is
// moving it (it's saved when the steering is let go). Set at boot and whenever the page changes the settings.
uint8_t ugLevel = UG_BRIGHTNESS;
// The effect the underglow showed last, for the settings page
uint8_t ugFxNow = pixeldrift::UGFX_OFF;
// What picked that effect, for the settings page ("underglowBy" in /api/status), so it can say why the
// underglow is doing what it does: an aux switch, the "without a switch" setting, or something else.
enum UgSource : uint8_t {
    UG_BY_LIGHTS_OFF,   // the main lights are off, so the underglow is dark
    UG_BY_FEATURE_OFF,  // the underglow is switched off in Setup > Features
    UG_BY_SWITCH,       // an aux channel set to Underglow mode (auxFn.underglowAux), at its position's effect
    UG_BY_NO_SWITCH,    // no channel is an underglow switch: config.json's underglow.noSwitch
    UG_BY_PREVIEW       // the settings page's "Show this effect on the car"
};
uint8_t ugSourceNow = UG_BY_LIGHTS_OFF;
const char* ugSourceName(uint8_t by){
    switch (by){
        case UG_BY_FEATURE_OFF: return "featureOff";
        case UG_BY_SWITCH:      return "switch";
        case UG_BY_NO_SWITCH:   return "noSwitch";
        case UG_BY_PREVIEW:     return "preview";
        default:                return "lightsOff";
    }
}

// The underglow is split into two equal sides, each starting at the front
inline uint16_t ugLedsPerSide(){
    return ugLedCount / 2;
}

// True if an aux channel is the underglow knob and it's set to turn the brightness
inline bool ugKnobSetsBrightness(){    
    return auxFn.hueFitted && pixeldrift::config.underglow.knobBrightness;
}

// Every effect's brightness: the underglow knob's, from off to the limit, if it is set to turn the
// brightness; otherwise ugLevel, capped at the limit.
inline uint8_t ugBrightness(){
    const uint8_t limit = pixeldrift::config.underglowMaxBrightness;
   
    if (ugKnobSetsBrightness()){
        return scale8(auxFn.hue, limit);
    }
    return min(ugLevel, limit);
}

inline uint8_t ugSpeed(){
    return pixeldrift::config.underglow.speed;
}

// An underglow colour slot's hue and saturation at brightness val
CHSV ugColour(uint8_t slot, uint8_t val){
    const pixeldrift::Hsv& c = pixeldrift::config.colours[slot];
    return CHSV(c.h, c.s, val);
}

// The Knob colour, with its hue from the underglow knob if a channel is one (and it's set to turn the hue)
CHSV ugKnobColour(uint8_t val){
    CHSV c = ugColour(pixeldrift::COL_UNDERGLOW_MAN, val);
    if (auxFn.hueFitted && !pixeldrift::config.underglow.knobBrightness){
        c.hue = auxFn.hue;
    }
    return c;
}

// Sets LED ledindex on both sides. Indexes off the end of a side are ignored, so effects can
// draw comets that are partly on the strip.
void MirrorSideStrips(int16_t ledindex, CRGB colour){
    if (ledindex < 0 || ledindex >= ugLedsPerSide()){
        return;
    }
    ugleds[ledindex] = colour;
    ugleds[ledindex + ugLedsPerSide()] = colour;
}

// Comets chase along each side, mirrored on both sides, over `background`.
// Each comet is UG_COMET_LEN LEDs long: the background (which its trail fades back to), then dim, bright,
// dim at the head. Only a few LEDs are lit, so the comet runs at 2.5x the brightness (capped at 255),
// and the dim LEDs are 3/4 of the bright one so it keeps its shape at any brightness.
const uint8_t UG_COMET_LEN = 4;
// One frame per LED step. The head carries on past the end of the side until the whole comet has left it.
inline uint16_t ugCometFrames(){
    return ugLedsPerSide() + UG_COMET_LEN - 1;
}
// Two comets half a cycle apart, or one if the side is too short for two to fit without overlapping
inline uint8_t ugComets(){
    return (ugCometFrames() / 2 >= UG_COMET_LEN) ? 2 : 1;
}

void ugComet(CRGB background){
    static uint32_t lastStepMs = 0;
    static uint16_t frame = 0;
    const uint16_t frames = ugCometFrames();
    const uint32_t now = millis();
    if (now - lastStepMs >= 250u / ugSpeed()){   // 50 ms a step at speed 5
        lastStepMs = now;
        frame = (frame + 1) % frames;
    }
    const uint8_t bright = min((uint16_t)ugBrightness() * 5 / 2, 255);
    const CRGB brightColour = ugColour(pixeldrift::COL_UNDERGLOW_1, bright);
    const CRGB dimColour = ugColour(pixeldrift::COL_UNDERGLOW_1, (uint16_t)bright * 3 / 4);
    const CRGB cometColours[UG_COMET_LEN] = {background, dimColour, brightColour, dimColour};  // tail -> head

    fill_solid(ugleds, ugLedCount, background);
    const uint8_t comets = ugComets();
    for (uint8_t c = 0; c < comets; c++){
        const int16_t head = (frame + c * (frames / comets)) % frames;
        const int16_t tail = head - (UG_COMET_LEN - 1);
        for (uint8_t p = 0; p < UG_COMET_LEN; p++){
            MirrorSideStrips(tail + p, cometColours[p]);
        }
    }
}

// A rainbow along the whole underglow, marching along or (wave) swinging back and forth
void ugRainbow(bool wave){
    const uint8_t bpm = 2 * ugSpeed();   // 10 at speed 5
    const uint8_t firstHue = wave ? beatsin8(bpm, 0, 255) : beat8(bpm, 255);
    CHSV hsv(firstHue, 240, ugBrightness());
    for (uint16_t i = 0; i < ugLedCount; i++){
        ugleds[i] = hsv;
        hsv.hue += 10;
    }
}

// Underglow 1 at the front blending to Underglow 2 at the back, on both sides
void ugFade2(){
    const CRGB front = ugColour(pixeldrift::COL_UNDERGLOW_1, ugBrightness());
    const CRGB back = ugColour(pixeldrift::COL_UNDERGLOW_2, ugBrightness());
    const uint16_t side = ugLedsPerSide();
    for (uint16_t i = 0; i < side; i++){
        const uint8_t amount = side > 1 ? (uint32_t)i * 255 / (side - 1) : 0;
        MirrorSideStrips(i, blend(front, back, amount));
    }
}

// The whole underglow slowly cycling through the colours, at Underglow 1's saturation
void ugCycle(){
    const uint8_t hue = beat88(ugSpeed() * 128) >> 8;   // once round every 24 s at speed 5
    fill_solid(ugleds, ugLedCount, CHSV(hue, pixeldrift::config.colours[pixeldrift::COL_UNDERGLOW_1].s, ugBrightness()));
}

// The Steering dimmer: steer right to brighten the underglow, left to dim it. It blinks while held at
// the brightness limit. The new brightness is saved in config.json once the steering is let go.
// Past 15 degrees it moves 1 every UG_DIMMER_STEP_MS, past 30 degrees 5.
const uint32_t UG_DIMMER_STEP_MS = 33;

void ugDimmer(){
    const int16_t limit = pixeldrift::config.underglowMaxBrightness;
    static uint32_t lastStepMs = 0;
    static bool limitreached = false;
    static bool limitblink = false;
    const uint32_t now = millis();

    if (ugKnobSetsBrightness()){
        // The underglow knob sets the brightness, so the steering leaves it (and the saved one) alone
        limitreached = false;
        fill_solid(ugleds, ugLedCount, ugKnobColour(ugBrightness()));
        return;
    }
    if (steeringAngle >= -15 && steeringAngle <= 15){
        limitreached = false;
        lastStepMs = now;
        if (ugLevel != pixeldrift::config.underglow.brightness){
            pixeldrift::webSetUnderglowBrightness(ugLevel);
            Terminal.printf("Underglow brightness %u saved\n", ugLevel);
        }
    }
    else if (now - lastStepMs >= UG_DIMMER_STEP_MS){
        lastStepMs = now;
        const int16_t shown = min<int16_t>(ugLevel, limit);   // so dimming starts from what's showing
        const int16_t step = (steeringAngle > 30 || steeringAngle < -30) ? 5 : 1;
        limitreached = steeringAngle > 0 && shown >= limit;
        if (steeringAngle < 0){
            ugLevel = max<int16_t>(shown - step, 0);
        }
        else if (!limitreached){
            ugLevel = min<int16_t>(shown + step, limit);
        }
    }

    if (!limitreached){
        fill_solid(ugleds, ugLedCount, ugKnobColour(ugBrightness()));
    }
    else{
        EVERY_N_MILLISECONDS(500) {
            limitblink = !limitblink;
            fill_solid(ugleds, ugLedCount, ugKnobColour(limitblink ? limit : 0));
        }
    }
}

void serviceUnderglow(uint8_t fx){
    using namespace pixeldrift;
    ugFxNow = fx;
    switch (fx){
        case UGFX_SOLID1:
            fill_solid(ugleds, ugLedCount, ugColour(COL_UNDERGLOW_1, ugBrightness()));
            break;
        case UGFX_KNOB:
            fill_solid(ugleds, ugLedCount, ugKnobColour(ugBrightness()));
            break;
        case UGFX_DIMMER:
            ugDimmer();
            break;
        case UGFX_COMET:
            ugComet(CRGB::Black);
            break;
        case UGFX_RAINBOW:
            ugRainbow(false);
            break;
        case UGFX_RAINBOW_WAVE:
            ugRainbow(true);
            break;
        case UGFX_CYCLE:
            ugCycle();
            break;
        case UGFX_SOLID2:
            fill_solid(ugleds, ugLedCount, ugColour(COL_UNDERGLOW_2, ugBrightness()));
            break;
        case UGFX_FADE2:
            ugFade2();
            break;
        case UGFX_OFF:
        default:
            fill_solid(ugleds, ugLedCount, CRGB::Black);
            break;
    }
}

// Headlight fade. When the lights come on, HEADLIGHT lamps fade up to full brightness then settle back to
// their Running colour. When the lights go off they fade from their Running colour to off.
enum HeadlightFade : uint8_t {
    HEADLIGHTS_OFF,       // dark, ready to fade up
    HEADLIGHTS_FADE_UP,   // fadeVal 0 -> fadeTargetVal: brightness rises from 0 to fadeTargetVal
    HEADLIGHTS_SETTLE,    // fadeVal fadeTargetVal -> 0: brightness falls from fadeTargetVal back to the Running colour
    HEADLIGHTS_ON,        // at the Running colour
    HEADLIGHTS_FADE_OUT   // fadeVal 255 -> 0: brightness falls from the Running colour to off
};
HeadlightFade headlightFade = HEADLIGHTS_OFF;
uint8_t fadeVal = 0;
bool readyforpwroff = false;

// Overwrites each HEADLIGHT lamp with its Running colour at the current fade brightness.
// Each lamp fades relative to its own Running brightness, so a brightness of 255 works too.
void applyHeadlightFade(){
    for (uint16_t i = 0; i < carLedCount; i++){
        if (carLamp(i).kind != HEADLIGHT){
            continue;
        }
        CHSV color = getLampColor(carLamp(i), LAMP_RUNNING);
        const uint8_t runningVal = color.val;
        if (runningVal == 0){
            continue;  // Running is off (a lamp only used for high beams), so there's nothing to fade: it would light up white
        }
        switch (headlightFade){
            case HEADLIGHTS_FADE_UP:
                color.val = fadeVal;
                break;
            case HEADLIGHTS_SETTLE: {
                // Moves from fadeTargetVal() (fadeVal = target) to the Running brightness (fadeVal = 0).
                // Signed, so a lamp brighter than the target rises to its Running brightness instead of wrapping.
                // fadeTargetVal() never returns 0, so the divide is safe.
                const int16_t target = fadeTargetVal();
                color.val = runningVal + (target - runningVal) * fadeVal / target;
                break;
            }
            case HEADLIGHTS_FADE_OUT:
                color.val = ((uint16_t)runningVal * fadeVal) / 255;  // fadeVal is a 255 -> 0 scale, whatever the target
                break;
            default:
                continue;  // ON / OFF: keep the colour the light mode set
        }
        carleds[i] = color;
    }
}

void initRunningMode(){
    readyforpwroff = false;
    switch (headlightFade){
        case HEADLIGHTS_OFF:
            headlightFade = HEADLIGHTS_FADE_UP;
            fadeVal = 0;
            break;
        case HEADLIGHTS_FADE_UP:
            EVERY_N_MILLISECONDS(4){
                fadeVal++;
                if (fadeVal >= fadeTargetVal()){
                    headlightFade = HEADLIGHTS_SETTLE;
                    #if defined(DEBUG_PRINT)
                    Terminal.println("---fade max done---");
                    #endif
                }
            }
            break;
        case HEADLIGHTS_SETTLE:
            EVERY_N_MILLISECONDS(2){
                fadeVal--;
                if (fadeVal == 0){
                    headlightFade = HEADLIGHTS_ON;
                    #if defined(DEBUG_PRINT)
                    Terminal.println("---fade up done---");
                    #endif
                }
            }
            break;
        case HEADLIGHTS_FADE_OUT:
            headlightFade = HEADLIGHTS_ON;  // switched back on while fading out: straight back to running
            break;
        default:
            break;
    }
    setAllLampsToMode(LAMP_RUNNING);
    applyHeadlightFade();
}

void initDarkMode(){
    switch (headlightFade){
        case HEADLIGHTS_FADE_UP:
        case HEADLIGHTS_SETTLE:
        case HEADLIGHTS_ON:
            headlightFade = HEADLIGHTS_FADE_OUT;  // also covers switching off part way through the fade up
            fadeVal = 255;
            break;
        case HEADLIGHTS_FADE_OUT:
            EVERY_N_MILLISECONDS(2){
                fadeVal--;
                if (fadeVal == 0){
                    headlightFade = HEADLIGHTS_OFF;
                    #if defined(DEBUG_PRINT)
                    Terminal.println("---fade down done---");
                    #endif
                }
            }
            break;
        default:
            break;
    }
    readyforpwroff = (headlightFade == HEADLIGHTS_OFF);
    setAllLampsToMode(LAMP_DARK);
    applyHeadlightFade();
    serviceUnderglow(pixeldrift::UGFX_OFF);
}

// Every lamp at its Function colour (used by the LED test)
void initFunctionMode(){
    setAllLampsToMode(LAMP_FUNCTION);
}

void serviceHighBeams(uint8_t state){
    setLampsToMode(HEADLIGHT, (state == ON) ? LAMP_FUNCTION : LAMP_RUNNING);
}

uint16_t turboCounter = 0;
// The flame moves on one step (a new random colour, turboCounter + 1) this often, so it looks the same
// however long the LED strips are: a loop takes well under 1 ms with short ones
const uint32_t TURBO_STEP_MS = 3;

// The turbo flame: flickers around the Exhaust colour's hue, with its saturation. Its brightness follows
// the throttle, not the Exhaust colour, but an Exhaust colour with no brightness means no flame.
void serviceTurboMode(){
    const CHSV exhaustColor = cfgColour(pixeldrift::COL_EXHAUST);
    if (exhaustColor.val == 0){
        setLampsToColor(EXHAUST, offColor);
        return;
    }
    static CHSV flame = offColor;
    static uint32_t lastStepMs = 0;
    const uint32_t now = millis();
    const uint32_t sinceStepMs = now - lastStepMs;
    if (sinceStepMs < TURBO_STEP_MS){
        setLampsToColor(EXHAUST, flame);
        return;
    }
    lastStepMs = sinceStepMs < 2 * TURBO_STEP_MS ? lastStepMs + TURBO_STEP_MS : now;

    uint16_t randomFlash = 10000;
    static uint16_t randomblue = 500;
    uint16_t randomValue = random(0, throttlePercent * exhaustColor.val);
    uint8_t RandomValMap = map(randomValue, 0 , 100 * exhaustColor.val, 20, 255);
    int exhaustHue;
    uint8_t blue1 = random(40, 60);
    uint8_t blue2 = random(20, 40);
    uint8_t blue3 = random(40, 80);
    uint8_t blue4 = random(60, 80);

    if (turboCounter > 1000){ //About 3 secs
        RandomValMap = 0;
        randomFlash = random(1500, 5000);
        randomblue = random(100, 1100);
    }

    if ( ( ( turboCounter > ( randomblue - blue1 ) ) && ( turboCounter < ( randomblue - blue2 ) ) ) ||
         ( ( turboCounter > ( randomblue + blue3 ) ) && ( turboCounter < ( randomblue + blue4 ) ) ) ){
        exhaustHue = random(130, 155);
    }
    else{
        exhaustHue = exhaustColor.hue - 20 + random(0, 35);   // 0..34 at the default Exhaust hue, 20
    } 
    
    if (turboCounter > randomFlash ){
        turboCounter = 0;
    }
    // //int exhaustSat = exhaustLampColor.sat - (exhaustLampColor.sat * throttlePercent);
    // int exhaustSat = exhaustLampColor.sat - ( throttlePercent / 2 );
    int exhaustSat = exhaustColor.sat;
    uint8_t exhaustSatMap = exhaustSat;  

    flame = CHSV(exhaustHue, exhaustSatMap, RandomValMap);

    setLampsToColor(EXHAUST, flame);
    turboCounter++;
    #if defined(DEBUG_PRINT)
        Terminal.print("H:");
        Terminal.print(exhaustColor.hue);
        Terminal.print(" S: ");
        Terminal.print(exhaustSatMap);
        Terminal.print(" V:");
        Terminal.print(RandomValMap);
        Terminal.print(" Rand:");
        Terminal.println(randomValue);
    #endif   
}


void serviceThrottleSignalLamps(uint8_t state){
    switch (state){
        case DRIVING:
            turboCounter = 0;
            //move driving mode init here from main loop. 
        break;

        case TURBO:
            serviceTurboMode();
        break;

        case BRAKING:
            setLampsToMode(BRAKELIGHT, LAMP_FUNCTION);
        break;

        case REVERSING:
            setLampsToMode(REVERSELIGHT, LAMP_FUNCTION);
        break;

        case IDLING:

        break;
    }
};

// Flashes the lamp types picked in config.json's features.hazardLamps (sidelights, turn signals,
// reverse lights): lamps at the front in the Hazard front colour, lamps at the back in the Hazard
// rear colour (pixeldrift::lampAtRear()).
// Must run after initRunningMode(), which restores the normal colours every loop.
// When hazards are inactive, nothing is overwritten so the normal colours show.
void serviceHazardLamps(){
    if (!hazardsActive){
        return;
    }
    // Phase is timed from when the hazards started, so the first flash is always on.
    const uint32_t hazardElapsedMs = millis() - hazardStartMs;
    const bool flashOn = ((hazardElapsedMs / pixeldrift::config.timings.hazardBlinkMs) % 2) == 0;
    const CHSV front = flashOn ? cfgColour(pixeldrift::COL_HAZARD_FRONT) : offColor;
    const CHSV rear  = flashOn ? cfgColour(pixeldrift::COL_HAZARD_REAR) : offColor;
    for (uint16_t i = 0; i < carLedCount && i < pixeldrift::config.lampCount; i++){
        const pixeldrift::Lamp& l = carLamp(i);
        if (pixeldrift::lampFlashesWithHazards(pixeldrift::config, l)){
            carleds[i] = pixeldrift::lampAtRear(l) ? rear : front;
        }
    }
};

// True while the hazards are flashing the turn signals, which then don't follow the steering
bool hazardsOnTurnSignals(){
    return hazardsActive && pixeldrift::config.features.hazardLamps.turnSignals;
}


// Spectator lights: a throttle / brake meter for the crowd on its own LED output (see the
// "Spectator lights" notes in the USER CONFIGURABLE AREA). Reads the throttle straight from the
// receiver, so it shows the brake even while the car state says reversing.
// lightsOn: the main lights' state and, if an aux channel is mapped to it, the spectator switch.
// With either off the bar goes dark.
void serviceSpectatorLights(bool lightsOn){
    const uint16_t n = specLedCount;
    if (n == 0){
        return;
    }
    fill_solid(specleds, n, CRGB::Black);
    if (!pixeldrift::config.features.spectator || !lightsOn){
        return;
    }
    const pixeldrift::Timings& t = pixeldrift::config.timings;
    const bool flashOn = ((millis() / t.specFlashMs) % 2) == 0;
    const int16_t pct = throttlePercent;
    const uint8_t amount = pct < 0 ? (pct < -100 ? 100 : -pct) : (pct > 100 ? 100 : pct);

    if (amount < 5){   // the same dead band the car states use
        fill_solid(specleds, n, cfgColour(pixeldrift::COL_SPEC_IDLE));   // idle: the whole bar blue
        return;
    }
    const CRGB colour = cfgColour(pct > 0 ? pixeldrift::COL_SPEC_THROTTLE : pixeldrift::COL_SPEC_BRAKE);
    if (pct > 0 && amount >= t.specTurboPct){
        fill_solid(specleds, n, flashOn ? colour : CRGB(CRGB::Black));   // on turbo: the whole bar flashes
        return;
    }
    if (amount >= t.specFullPct){
        fill_solid(specleds, n, colour);
        if (!flashOn){
            if (pct > 0){
                specleds[n - 1] = CRGB::Black;   // full throttle: the last LED flashes
            }
            else{
                for (uint16_t i = 0; i < n; i += 2){
                    specleds[i] = CRGB::Black;   // full brake: LEDs 1, 3, 5... flash
                }
            }
        }
        return;
    }
    // Filling: one LED to start, then one more every specFullPct / (n - 1) percent. Never full here.
    const uint16_t lit = 1 + (uint32_t)amount * (n - 1) / t.specFullPct;
    fill_solid(specleds, lit, colour);
}

// With the lights off: true while a car lamp should still show, so the LED power has to stay on. That's a
// turn signal (its dark half too, so the power doesn't switch with every flash) or a Dark colour that isn't off.
bool darkLampShowing(){
    for (uint16_t i = 0; i < carLedCount; i++){
        const uint8_t kind = carLamp(i).kind;
        if (carleds[i] || (kind == TURN_LEFT && carState[STEERING] == TURNING_LEFT) ||
            (kind == TURN_RIGHT && carState[STEERING] == TURNING_RIGHT)){
            return true;
        }
    }
    return false;
}

void serviceSignalLamps(){
    if (mainLightsOn()){
        LEDpwr(ON);
        initRunningMode();
        serviceThrottleSignalLamps(carState[THROTTLE]);
        serviceHazardLamps();
        if (auxFn.highBeamFitted && headlightFade == HEADLIGHTS_ON){  // don't interrupt the headlight fade
            serviceHighBeams(auxFn.highBeam);
        }
        if (pixeldrift::config.features.neons){
            // No channel set to Underglow mode (for example a Sanwa receiver, whose only aux channel is
            // CH4, or a PWM receiver without its aux wires): config.json's underglow.noSwitch whenever
            // the lights are on
            ugSourceNow = auxFn.underglowFitted ? UG_BY_SWITCH : UG_BY_NO_SWITCH;
            serviceUnderglow(auxFn.underglowFitted ? auxFn.underglow : pixeldrift::config.underglow.noSwitch);
        }
        else{
            ugSourceNow = UG_BY_FEATURE_OFF;
            serviceUnderglow(pixeldrift::UGFX_OFF);  // switched off in config.json
        }
    }
    else{
        ugSourceNow = UG_BY_LIGHTS_OFF;
        initDarkMode();
    }
    // Dark whenever the main lights are off, or the spectator switch (if one is mapped) is off
    serviceSpectatorLights(mainLightsOn() && (!auxFn.spectatorFitted || auxFn.spectator == ON));
    // Runs whether or not the main lights are on, on top of the Running / Dark colours.
    // While the hazards flash the turn signals, they win over the steering.
    if (!hazardsOnTurnSignals()){
        serviceSteeringSignalLamps();
    }
    if (readyforpwroff) {   // the lights are off and have faded out
        LEDpwr(darkLampShowing() ? ON : OFF);
    }
};

// #####################################
// ### RUNTIME CONFIG: BUILD DEFAULTS ###
// #####################################
/*
    The settings in the USER CONFIGURABLE AREA are the factory defaults for config.json.
    They are written to the board on first boot (or after a factory reset). Once a config.json
    exists, it is what the web page edits; changing this file only changes the defaults.

    Colours, brightness, timings and the HID headlight option are read from config.json.
    The rest (lamp layout, pins, RC settings, features) still comes from this file for now.
*/

static_assert((int)pixeldrift::KIND_HEADLIGHT == (int)HEADLIGHT &&
              (int)pixeldrift::KIND_SIDELIGHT == (int)SIDELIGHT &&
              (int)pixeldrift::KIND_BRAKELIGHT == (int)BRAKELIGHT &&
              (int)pixeldrift::KIND_REVERSELIGHT == (int)REVERSELIGHT &&
              (int)pixeldrift::KIND_TURN_LEFT == (int)TURN_LEFT &&
              (int)pixeldrift::KIND_TURN_RIGHT == (int)TURN_RIGHT &&
              (int)pixeldrift::KIND_EXHAUST == (int)EXHAUST &&
              (int)pixeldrift::KIND_FOGLIGHT == (int)FOGLIGHT &&
              (int)pixeldrift::KIND_OTHER == (int)OTHER &&
              (int)pixeldrift::KIND_STATUS == (int)STATUS,
              "LampKind in config.h must list the same types, in the same order, as LampType");
static_assert(NUM_OF_LEDS <= pixeldrift::MAX_LAMPS, "CAR_LAMPS has more lamps than pixeldrift::MAX_LAMPS");


struct DefaultLamp {
    const char* name;
    uint8_t kind;
    uint8_t running;
    uint8_t function;
    uint8_t dark;
};
#define LAMP_AS_DEFAULT(name, type, running, function, dark) {#name, (uint8_t)type, SLOT_##running, SLOT_##function, SLOT_##dark},
const DefaultLamp defaultLamps[] = {
    CAR_LAMPS(LAMP_AS_DEFAULT)
};

#define CFG_STR_(x) #x
#define CFG_STR(x) CFG_STR_(x)

// The chipset and colour order defines are copied into config.json by name, so only the names
// config.json knows will work.
#define CHECK_LED_DEFINES(chipset, order) \
    static_assert(pixeldrift::ledChipFromName(CFG_STR(chipset), 0xFF) != 0xFF, \
                  #chipset " must be one of the names in LED_CHIP_NAMES (config.h)"); \
    static_assert(pixeldrift::colourOrderFromName(CFG_STR(order), 0xFF) != 0xFF, \
                  #order " must be RGB, RBG, GRB, GBR, BRG or BGR");
CHECK_LED_DEFINES(RGB_LED_CHIPSET, RGB_LED_COLOR_ORDER)
CHECK_LED_DEFINES(RGBW_LED_CHIPSET, RGBW_LED_COLOR_ORDER)
CHECK_LED_DEFINES(UG_LED_CHIPSET, UG_LED_COLOR_ORDER)
CHECK_LED_DEFINES(SPEC_LED_CHIPSET, SPEC_LED_COLOR_ORDER)
#undef CHECK_LED_DEFINES

static pixeldrift::Hsv toHsv(const CHSV& c){
    return {c.h, c.s, c.v};
}

void pixeldrift::configBuildDefaults(pixeldrift::Config& cfg){
    using namespace pixeldrift;
    cfg = Config{};
    cfg.schema = CONFIG_SCHEMA;
    cfg.ledPowerPin = LEDPWRPIN;
    cfg.maxBrightness = 255;
    cfg.underglowMaxBrightness = UG_MAX_BRIGHTNESS;

    // LED outputs
    cfg.outputs[OUT_CAR_RGB]  = {RGB_LED_PIN,
                                 ledChipFromName(CFG_STR(RGB_LED_CHIPSET), CHIP_WS2812B),
                                 colourOrderFromName(CFG_STR(RGB_LED_COLOR_ORDER), ORDER_GRB),
                                 NUM_OF_RGB, RGB_LED_MA};
    cfg.outputs[OUT_CAR_RGBW] = {RGBW_LED_PIN,
                                 ledChipFromName(CFG_STR(RGBW_LED_CHIPSET), CHIP_WS2812),
                                 colourOrderFromName(CFG_STR(RGBW_LED_COLOR_ORDER), ORDER_GRB),
                                 NUM_OF_RGBW, RGBW_LED_MA};
    #if defined(NEONS)
        const uint16_t ugCount = NUM_OF_UNDERGLOW;
    #else
        const uint16_t ugCount = 0;   // no underglow fitted
    #endif
    cfg.outputs[OUT_UNDERGLOW] = {UG_LED_PIN,
                                  ledChipFromName(CFG_STR(UG_LED_CHIPSET), CHIP_WS2812B),
                                  colourOrderFromName(CFG_STR(UG_LED_COLOR_ORDER), ORDER_GRB),
                                  ugCount, UG_LED_MA};
    #if defined(SPEC_LIGHTS)
        const uint16_t specCount = NUM_OF_SPEC;
    #else
        const uint16_t specCount = 0;   // no spectator bar fitted
    #endif
    cfg.outputs[OUT_SPECTATOR] = {SPEC_LED_PIN,
                                  ledChipFromName(CFG_STR(SPEC_LED_CHIPSET), CHIP_WS2812B),
                                  colourOrderFromName(CFG_STR(SPEC_LED_COLOR_ORDER), ORDER_GRB),
                                  specCount, SPEC_LED_MA};

    // Colours. Ones whose feature is switched off get the values from the config area as written.
    cfg.colours[COL_OFF]        = toHsv(offColor);
    cfg.colours[COL_HEADLIGHT]  = toHsv(headlightColor);
    cfg.colours[COL_HIGHBEAM]   = toHsv(highbeamColor);
    cfg.colours[COL_SIDELIGHT]  = toHsv(sidelightColor);
    cfg.colours[COL_DRL]        = toHsv(DRLColor);
    cfg.colours[COL_REVERSE]    = toHsv(reverselightColor);
    cfg.colours[COL_BRAKE]      = toHsv(brakelightColor);
    cfg.colours[COL_BRAKE_DIM]  = toHsv(brakelightDimColor);
    cfg.colours[COL_EXHAUST]    = toHsv(exhaustLampColor);
    cfg.colours[COL_TURN]       = toHsv(turnSignalColor);
    cfg.colours[COL_FOG]        = toHsv(fogLightColor);
    cfg.colours[COL_HAZARD_FRONT] = toHsv(hazardFrontColor);
    cfg.colours[COL_HAZARD_REAR]  = toHsv(hazardRearColor);
    cfg.colours[COL_UNDERGLOW_1]   = toHsv(underglowColor1);
    cfg.colours[COL_UNDERGLOW_2]   = toHsv(underglowColor2);
    cfg.colours[COL_UNDERGLOW_MAN] = toHsv(underglowColorMan);
    cfg.colours[COL_SPEC_IDLE]     = toHsv(specIdleColor);
    cfg.colours[COL_SPEC_THROTTLE] = toHsv(specThrottleColor);
    cfg.colours[COL_SPEC_BRAKE]    = toHsv(specBrakeColor);

    // Lamp layout, straight from CAR_LAMPS
    cfg.lampCount = 0;
    for (const DefaultLamp& d : defaultLamps){
        Lamp& l = cfg.lamps[cfg.lampCount++];
        strlcpy(l.name, d.name, sizeof(l.name));
        l.kind = d.kind;
        l.running = d.running;
        l.function = d.function;
        l.dark = d.dark;
    }

    // Features
    #if defined(TURNSIGNALS)
        cfg.features.turnSignals = true;
    #endif
    #if defined(FOGLAMPS)
        cfg.features.fogLamps = true;
    #endif
    #if defined(NEONS)
        cfg.features.neons = true;
    #endif
    #if defined(HAZARDS)
        cfg.features.hazards = true;
    #endif
    cfg.features.hazardLamps = {hazardsFlashSidelights, hazardsFlashTurnSignals, hazardsFlashReverse};
    #if defined(HEADLIGHT_HID)
        cfg.features.hidHeadlights = true;
    #endif
    #if defined(SPEC_LIGHTS)
        cfg.features.spectator = true;
    #endif

    // Timings
    cfg.timings.hazardIdleMs  = hazardIdleTimeoutMs;
    cfg.timings.hazardBlinkMs = hazardBlinkIntervalMs;
    cfg.timings.turnBlinkMs   = turnSignalBlinkIntervalMs;
    cfg.timings.lightsIdleOffMs = lightsIdleOffMs;
    cfg.timings.turboTrigger = turboTrigger;
    cfg.timings.specFullPct  = SPEC_FULL_PCT;
    cfg.timings.specTurboPct = SPEC_TURBO_PCT;
    cfg.timings.specFlashMs  = SPEC_FLASH_MS;

    // RC input
    cfg.rc.protocol = BUILD_RC_PROTOCOL;
    cfg.rc.channels = NUM_RC_CHANNELS;
    cfg.rc.throttleDeadband = throttleDeadband;
    cfg.rc.steeringDeadband = steeringDeadband;
    cfg.rc.learnCentre = learnCentreAtPowerUp;
    const uint16_t lows[MAX_RC_CHANNELS]  = {chan1low, chan2low, chan3low, chan4low, chan5low, chan6low, chan7low, chan8low};
    const uint16_t highs[MAX_RC_CHANNELS] = {chan1hi,  chan2hi,  chan3hi,  chan4hi,  chan5hi,  chan6hi,  chan7hi,  chan8hi};
    const bool reversed[MAX_RC_CHANNELS] = {chan1reverse, chan2reverse, chan3reverse, chan4reverse,
                                            chan5reverse, chan6reverse, chan7reverse, chan8reverse};
    for (uint8_t i = 0; i < MAX_RC_CHANNELS; i++){
        cfg.rc.low[i] = lows[i];
        cfg.rc.high[i] = highs[i];
        cfg.rc.reverse[i] = reversed[i];
    }
    for (uint8_t i = 0; i < pixeldrift::RC_PWM_INPUTS; i++){
        cfg.rc.pwmLow[i]  = pixeldrift::RC_PWM_DEFAULT_LOW;    // learned on the RC page
        cfg.rc.pwmHigh[i] = pixeldrift::RC_PWM_DEFAULT_HIGH;
    }
    cfg.rc.pwmWire2 = PWM_WIRE2;   // only used on two-wire boards; changed on the RC page
    cfg.rc.aux[0] = {AUX_FN_LIGHTS,    AUX1NUM_POSITIONS};
    cfg.rc.aux[1] = {AUX_FN_HIGH_BEAM, AUX2NUM_POSITIONS};
    cfg.rc.aux[2] = {AUX_FN_UNDERGLOW, AUX3NUM_POSITIONS};
    cfg.rc.aux[3] = {AUX_FN_UNDERGLOW_HUE, AUX4NUM_POSITIONS};
    cfg.rc.aux[4] = {AUX_FN_NONE,      2};

    // Underglow effects
    for (uint8_t i = 0; i < UG_SWITCH_POSITIONS; i++){
        cfg.underglow.sw[i] = UG_SWITCH[i];
    }
    cfg.underglow.noSwitch = UG_NO_SWITCH;
    cfg.underglow.brightness = UG_BRIGHTNESS;
    cfg.underglow.speed = UG_SPEED;
    cfg.underglow.knobBrightness = UG_KNOB_BRIGHTNESS;

    // Wi-Fi access point for the settings page (see web.h)
    cfg.wifi.suffix[0] = '\0';      // "PixelDrift-" + the chip's 4 hex digits from its MAC address
    cfg.wifi.password[0] = '\0';    // open network
    cfg.wifi.apWindowS = 120;       // seconds to join after power-up

    // The settings page
    cfg.page.menuTop = false;       // menu bar at the bottom of the screen ("menu": "bottom")

    // LED power limit (see "LED power limit" in the config area)
    cfg.power.limitMa  = LED_POWER_LIMIT_MA;
    cfg.power.boardMa  = BOARD_MA;
    cfg.power.carFirst = LED_POWER_CAR_FIRST;

    // Status LED (see "Status LED" in the config area)
    cfg.statusLed.brightness = STATUS_LED_BRIGHTNESS;
    cfg.onboardLed.status = ONBOARD_LED_STATUS;
    cfg.onboardLed.order = ONBOARD_LED_ORDER;

    // Battery monitor (see "Battery low-voltage cutoff" in the config area; only used with BATT_VOLTAGE_LVC)
    cfg.battery.cutoff = BATT_CUTOFF_ON;
    cfg.battery.cells = BATT_CELLS;
    cfg.battery.cellCutoffMv = BATT_CELL_CUTOFF_MV;
    cfg.battery.cal = pixeldrift::BATTERY_CAL_ONE;

    // LED driver (see "LED driver" in the config area)
    cfg.ledDriver = LED_DRIVER;
}

// ---- LED outputs: pins, chipsets and colour orders from config.json ----

#define X_PIN_NUMBER(gpio, label) gpio,
#define X_PIN_LABEL(gpio, label) label,
static const uint8_t BOARD_LED_PIN_LIST[] = { BOARD_LED_PINS(X_PIN_NUMBER) };
static const char* const BOARD_LED_PIN_LABELS[] = { BOARD_LED_PINS(X_PIN_LABEL) };
#undef X_PIN_NUMBER
#undef X_PIN_LABEL

static pixeldrift::BoardPins boardLedPins(){
    pixeldrift::BoardPins b;
    b.usable = BOARD_LED_PIN_LIST;
    b.labels = BOARD_LED_PIN_LABELS;
    b.usableCount = sizeof(BOARD_LED_PIN_LIST);
    b.pwmInputs = RC_INPUT_PINS;   // only taken while config.json picks a PWM receiver
    b.pwmLabels = RC_INPUT_PIN_LABELS;
    b.pwmInputCount = sizeof(RC_INPUT_PINS);
    #if defined (PWM_TWO_WIRES)
        b.pwmWire2Choice = true;   // throttle, then the wire rc.pwmWire2 assigns
    #endif
    b.defaultPowerPin = LEDPWRPIN;
    b.hasLedPower = BOARD_HAS_LED_POWER;
    b.defaultOutputPin[pixeldrift::OUT_CAR_RGB]   = RGB_LED_PIN;
    b.defaultOutputPin[pixeldrift::OUT_UNDERGLOW] = UG_LED_PIN;
    b.defaultOutputPin[pixeldrift::OUT_CAR_RGBW]  = RGBW_LED_PIN;
    b.defaultOutputPin[pixeldrift::OUT_SPECTATOR] = SPEC_LED_PIN;
    b.onboardLedPin = ONBOARD_RGB_PIN;
    b.batterySensePin = BATTERY_SENSE_PIN;
    return b;
}

// FastLED needs the data pin and the chip timing at compile time, so there is an addLeds<> for
// every pin in BOARD_LED_PINS and every timing below, and the switches pick the one config.json
// asks for. Only that one is created. Chips are grouped by timing to keep the firmware small
// (each group adds an addLeds<> per pin):
//   WS2812 timing: WS2812B, WS2812, WS2813, WS2815 (WLED drives all four the same way).
//   SK6812 timing: SK6812, SM16703 (FastLED gives it the same timing).
//   WS2814 timing: WS2814, whose datasheet wants a longer low after a 1 bit than the SK6812's.
//   WS2811 timing: WS2811.
//   WS2811 400 kHz.
//   APA106 timing: APA106, PL9823 (near-identical 5 mm / 8 mm LEDs) and APA104 (the 5050 LED: its
//     datasheet has the same timing. FastLED sends it WS2811 timing, whose 1 bit is half as long).
// Every output is set up as RGB: applyLedColourOrder() has already put the bytes in the strip's
// order. RGBW is switched on afterwards for the RGBW output, whatever the chip.
enum LedTiming : uint8_t { LT_WS2812, LT_SK6812, LT_WS2814, LT_WS2811, LT_WS2811_400, LT_APA106 };

static LedTiming ledTimingFor(uint8_t chip){
    using namespace pixeldrift;
    switch (chip){
        case CHIP_SK6812: case CHIP_SM16703:                    return LT_SK6812;
        case CHIP_WS2814:                                       return LT_WS2814;
        case CHIP_WS2811:                                       return LT_WS2811;
        case CHIP_WS2811_400:                                   return LT_WS2811_400;
        case CHIP_APA104: case CHIP_APA106: case CHIP_PL9823:   return LT_APA106;
        default:                                                return LT_WS2812;  // WS2812B, WS2812, WS2813, WS2815
    }
}

#if !PD_LED_RMT   // FastLED's driver: only in builds without the PixelDrift driver (led_rmt.h)
template <template <fl::u8, fl::EOrder> class CHIPSET>
static CLEDController* addLedsOnPinAs(uint8_t pin, CRGB* leds, uint16_t count){
    #define X_ADD_LEDS(gpio, label) case gpio: return &FastLED.addLeds<CHIPSET, gpio, RGB>(leds, count);
    switch (pin){
        BOARD_LED_PINS(X_ADD_LEDS)
        default: return nullptr;
    }
    #undef X_ADD_LEDS
}

static CLEDController* addLedsOnPin(uint8_t chip, uint8_t pin, CRGB* leds, uint16_t count){
    switch (ledTimingFor(chip)){
        case LT_SK6812:
        case LT_WS2814:     return addLedsOnPinAs<SK6812>(pin, leds, count);   // FastLED's WS2814 is always RGBW
        case LT_WS2811:     return addLedsOnPinAs<WS2811>(pin, leds, count);
        case LT_WS2811_400: return addLedsOnPinAs<WS2811_400>(pin, leds, count);
        case LT_APA106:     return addLedsOnPinAs<APA106>(pin, leds, count);
        default:            return addLedsOnPinAs<WS2812B>(pin, leds, count);
    }
}
#endif  // !PD_LED_RMT

// ---- PixelDrift's own RMT LED driver (led_rmt.h) ----
// The LED driver in use since power-up: the build's (see LED_DRIVER), or NUM_LED_DRIVERS if the
// PixelDrift driver couldn't start (an S3 build has no other, so the LEDs stay off)
static uint8_t ledDriverInUse = pixeldrift::NUM_LED_DRIVERS;

// Chip timings in nanoseconds (FastLED's three-phase form: a 0 bit is t1 high, t2 + t3 low; a 1 bit
// is t1 + t2 high, t3 low), the same as FastLED 3.10's TIMING_* for the classes used above.
// The reset (low time between frames) is at least 300 us whatever the datasheet says. A 0 bit and a
// 1 bit have to be the same length in RMT ticks (12.5 ns): the driver's clock sums count on it.
struct RmtTiming { uint16_t t1, t2, t3, resetUs; };
static RmtTiming rmtTimingFor(LedTiming timing){
    if (timing == LT_SK6812)     return {300, 600, 300, 300};    // TIMING_SK6812
    if (timing == LT_WS2814)     return {325, 325, 625, 300};    // TIMING_WS2814, in whole 12.5 ns RMT ticks
    if (timing == LT_WS2811)     return {250, 350, 650, 300};    // TIMING_WS2811_800KHZ_LEGACY
    if (timing == LT_WS2811_400) return {500, 700, 1300, 300};   // TIMING_WS2811_400KHZ
    if (timing == LT_APA106)     return {375, 1000, 375, 300};   // TIMING_SK6822 (FastLED's APA106)
    return {250, 625, 375, 300};                                 // TIMING_WS2812_800KHZ
}

// A FastLED controller that hands each frame to the PixelDrift RMT driver. FastLED still does the
// brightness, dithering and RGBW white channel (PixelController), exactly as for its own driver.
class RmtLedController : public CPixelLEDController<RGB> {
public:
    explicit RmtLedController(int strip) : mStrip(strip) {}
    void init() FL_NO_EXCEPT override {}
    void showPixels(PixelController<RGB>& pixels) FL_NO_EXCEPT override {
        uint8_t* out = pixeldrift::ledRmtFrame(mStrip);   // waits for this strip's last frame to go out
        if (out == nullptr) return;
        const uint16_t max = pixeldrift::ledRmtLedCount(mStrip);
        const bool rgbw = pixeldrift::ledRmtBytesPerLed(mStrip) == 4;
        const auto w = getRgbw();
        uint16_t n = 0;
        while (pixels.has(1) && n < max){
            if (rgbw){
                pixels.loadAndScaleRGBW(w, out, out + 1, out + 2, out + 3);
                out += 4;
            }
            else{
                out[0] = pixels.loadAndScale0();
                out[1] = pixels.loadAndScale1();
                out[2] = pixels.loadAndScale2();
                out += 3;
            }
            pixels.advanceData();
            pixels.stepDithering();
            n++;
        }
        pixeldrift::ledRmtSend(mStrip, n);
    }
private:
    int mStrip;
};

// The closest a refill came to being late in the last 5 s, in us (0xFFFF = none), for /api/status
static volatile uint16_t ledSlackUs = 0xFFFF;

// Every 5 s: note the closest refill, and log if any frame was cut short or glitched
static void serviceLedDriverStats(){
    if (ledDriverInUse != pixeldrift::LED_DRIVER_PIXELDRIFT){
        return;
    }
    static uint32_t lastMs = 0;
    static pixeldrift::LedRmtStats last = {};
    if (millis() - lastMs < 5000){
        return;
    }
    lastMs = millis();
    pixeldrift::LedRmtStats s;
    pixeldrift::ledRmtStats(s, true);
    ledSlackUs = uint16_t(s.minSlackUs);
    if (s.cut != last.cut || s.stale != last.stale || s.errors != last.errors || s.stuck != last.stuck){
        Terminal.printf("[leds] last 5 s: %lu frames, %lu cut short, %lu glitched, %lu errors, %lu resets, "
                        "closest refill %u us\n",
                        (unsigned long)(s.frames - last.frames), (unsigned long)(s.cut - last.cut),
                        (unsigned long)(s.stale - last.stale), (unsigned long)(s.errors - last.errors),
                        (unsigned long)(s.stuck - last.stuck), unsigned(s.minSlackUs));
    }
    last = s;
}

// Which LED outputs were set up at boot (have LEDs and a usable pin), for the power limit
static bool ledOutputSending[pixeldrift::NUM_LED_OUTPUTS] = {};

// Sets up one LED output from config.json. Logs and leaves it off if it has no usable pin.
static void addLedOutput(uint8_t id, CRGB* leds, uint16_t count, bool rgbw){
    if (count == 0){
        return;
    }
    const pixeldrift::LedOutput& out = pixeldrift::config.outputs[id];
    if (out.pin == pixeldrift::PIN_NONE){
        // "Unassigned" on the Setup page: nothing is sent and no pin is touched. The lamps on it
        // are still worked out (they just don't show), and the power limit leaves it out.
        Terminal.printf("[leds] %s is unassigned (no pin), so it stays off\n", pixeldrift::ledOutputName(id));
        return;
    }
    CLEDController* controller = nullptr;
    if (out.pin != pixeldrift::PIN_NONE && ledDriverInUse == pixeldrift::LED_DRIVER_PIXELDRIFT){
        // Never FastLED's driver alongside: both would use the RMT
        const RmtTiming t = rmtTimingFor(ledTimingFor(out.chip));
        const int strip = pixeldrift::ledRmtAddStrip(out.pin, count, rgbw ? 4 : 3, t.t1, t.t2, t.t3, t.resetUs);
        if (strip >= 0){
            controller = &FastLED.addLeds(new RmtLedController(strip), leds, count);
        }
        else{
            Terminal.printf("[leds] %s: the PixelDrift driver had no room for it\n", pixeldrift::ledOutputName(id));
        }
    }
    #if !PD_LED_RMT
    else if (out.pin != pixeldrift::PIN_NONE && ledDriverInUse == pixeldrift::LED_DRIVER_FASTLED){
        controller = addLedsOnPin(out.chip, out.pin, leds, count);
    }
    #endif
    else if (out.pin != pixeldrift::PIN_NONE){
        Terminal.printf("[leds] %s stays off: no LED driver is running\n", pixeldrift::ledOutputName(id));
        return;
    }
    if (controller == nullptr){
        Terminal.printf("[leds] %s has no usable pin, so it stays off\n", pixeldrift::ledOutputName(id));
        return;
    }
    if (rgbw){
        controller->setRgbw(RgbwDefault());
    }
    ledOutputSending[id] = true;
}

// For each ColourOrder, which colour (0 = red, 1 = green, 2 = blue) is sent first, second and third.
static_assert(pixeldrift::ORDER_RGB == 0 && pixeldrift::ORDER_RBG == 1 && pixeldrift::ORDER_GRB == 2 &&
              pixeldrift::ORDER_GBR == 3 && pixeldrift::ORDER_BRG == 4 && pixeldrift::ORDER_BGR == 5,
              "COLOUR_ORDER_SOURCE below is in ColourOrder order");
static const uint8_t COLOUR_ORDER_SOURCE[pixeldrift::NUM_COLOUR_ORDERS][3] = {
    {0, 1, 2},  // RGB
    {0, 2, 1},  // RBG
    {1, 0, 2},  // GRB
    {1, 2, 0},  // GBR
    {2, 0, 1},  // BRG
    {2, 1, 0},  // BGR
};

static void copyInColourOrder(const CRGB* in, CRGB* out, uint16_t count, uint8_t order){
    if (order >= pixeldrift::NUM_COLOUR_ORDERS){
        order = pixeldrift::ORDER_RGB;
    }
    const uint8_t* src = COLOUR_ORDER_SOURCE[order];
    for (uint16_t i = 0; i < count; i++){
        out[i] = CRGB(in[i].raw[src[0]], in[i].raw[src[1]], in[i].raw[src[2]]);
    }
}

// Copies the lights into the output buffers in each strip's colour order. Called before every show().
// The order is read from config.json's copy each time, so a change applies straight away.
// (For RGBW strips FastLED works out the white channel after this, which comes out the same
// whatever order the colours are in.)
void applyLedColourOrder(){
    using namespace pixeldrift;
    copyInColourOrder(carleds, carledsOut, carRgbwCount, config.outputs[OUT_CAR_RGBW].order);
    copyInColourOrder(carleds + carRgbwCount, carledsOut + carRgbwCount, carLedCount - carRgbwCount,
                      config.outputs[OUT_CAR_RGB].order);
    copyInColourOrder(ugleds, ugledsOut, ugLedCount, config.outputs[OUT_UNDERGLOW].order);
    copyInColourOrder(specleds, specledsOut, specLedCount, config.outputs[OUT_SPECTATOR].order);
}

// ---- LED power limit ----
// One 5 V supply feeds the LEDs and the board, so too much LED current sags it and resets the board.
// Before every show(), applyPowerLimit() works out the current the frame would draw from the colours
// being sent (WLED-style, but counting the white channel) and, if that's over config.power.limitMa,
// dims the frame so it fits. It works on the output copies, so the lights code never sees it.
//   An LED's current = maPerLed x (sum of the channel values it is sent) / (255 x its channel count),
//   at the brightness cap. The RGBW output sends W = the smallest of R, G and B and takes it off the
//   other three (FastLED's default RGBW mode, kRGBWExactColors), so that's what is counted.
//   Plus about 1 mA per LED when dark, and config.power.boardMa for the board.
// With carFirst the underglow and spectator bar give up their current first, and the car lamps are
// only dimmed once those are dark. Otherwise everything dims together.
// A measured current (a shunt on the LED supply, a later board) could correct maPerLed from the
// estimate vs the reading, and act as a backstop; the per-frame estimate stays, because it dims the
// frame before the current is drawn.
constexpr float LED_IDLE_MA = 1.0f;

struct PowerReading {
    uint16_t wantMa = 0;      // what this frame would draw without the limit (LEDs + board)
    uint16_t ma = 0;          // what it draws as sent
    uint8_t  carPct = 100;    // car lamps' brightness, % of the brightness cap
    uint8_t  extraPct = 100;  // underglow and spectator bar's brightness, %
    uint16_t outputMa[pixeldrift::NUM_LED_OUTPUTS] = {};   // each output as sent, its dark LEDs included
    uint16_t boardMa = 0;     // the board (config.power.boardMa)
};
// Written by the main loop and read by the web server's task for the status: a torn read only
// shows a mix of two frames' numbers, so it isn't locked.
static PowerReading powerNow;

// mA an output's LEDs draw at full brightness (before the brightness cap) with these colours
static float outputMa(uint8_t id, const CRGB* leds, uint16_t count, bool rgbw){
    const uint8_t maPerLed = pixeldrift::config.outputs[id].maPerLed;
    if (!ledOutputSending[id] || maPerLed == 0 || count == 0){
        return 0.0f;
    }
    uint32_t sum = 0;
    for (uint16_t i = 0; i < count; i++){
        const CRGB& c = leds[i];
        sum += uint32_t(c.r) + c.g + c.b;
        if (rgbw){
            sum -= 2u * min(c.r, min(c.g, c.b));   // R-W, G-W, B-W and W
        }
    }
    return float(sum) * maPerLed / (255.0f * (rgbw ? 4 : 3));
}

static uint16_t toMa(float ma){
    return ma <= 0.0f ? 0 : ma >= 65535.0f ? 65535 : uint16_t(ma + 0.5f);
}

// Call just before FastLED.show(), after everything has drawn on the output copies. Sets the
// FastLED brightness for the frame, and dims the underglow and spectator copies further if needed.
static void applyPowerLimit(){
    using namespace pixeldrift;
    const PowerConfig& p = config.power;
    const float cap = config.maxBrightness / 255.0f;
    // Each output's lit LEDs at the brightness cap, and its dark-LED current
    float lit[NUM_LED_OUTPUTS], idle[NUM_LED_OUTPUTS];
    const uint16_t count[NUM_LED_OUTPUTS] = {
        uint16_t(carLedCount - carRgbwCount), ugLedCount, carRgbwCount, specLedCount };   // LedOutputId order
    static_assert(OUT_CAR_RGB == 0 && OUT_UNDERGLOW == 1 && OUT_CAR_RGBW == 2 && OUT_SPECTATOR == 3,
                  "count[] above is in LedOutputId order");
    lit[OUT_CAR_RGBW]  = cap * outputMa(OUT_CAR_RGBW, carledsOut, carRgbwCount, true);
    lit[OUT_CAR_RGB]   = cap * outputMa(OUT_CAR_RGB, carledsOut + carRgbwCount, count[OUT_CAR_RGB], false);
    lit[OUT_UNDERGLOW] = cap * outputMa(OUT_UNDERGLOW, ugledsOut, ugLedCount, false);
    lit[OUT_SPECTATOR] = cap * outputMa(OUT_SPECTATOR, specledsOut, specLedCount, false);
    float baseMa = p.boardMa;
    for (uint8_t i = 0; i < NUM_LED_OUTPUTS; i++){
        idle[i] = ledOutputSending[i] ? LED_IDLE_MA * count[i] : 0.0f;
        baseMa += idle[i];
    }
    const float carMa = lit[OUT_CAR_RGBW] + lit[OUT_CAR_RGB];
    const float extraMa = lit[OUT_UNDERGLOW] + lit[OUT_SPECTATOR];

    float carScale = 1.0f, extraScale = 1.0f;
    if (p.limitMa > 0 && carMa + extraMa > 0.0f && baseMa + carMa + extraMa > p.limitMa){
        const float budget = max(0.0f, float(p.limitMa) - baseMa);   // what's left for lighting LEDs
        if (!p.carFirst){
            carScale = extraScale = budget / (carMa + extraMa);
        }
        else if (carMa <= budget){
            extraScale = (budget - carMa) / extraMa;   // extraMa > 0 here
        }
        else{
            carScale = budget / carMa;
            extraScale = 0.0f;
        }
    }

    // The car lamps' scale goes on FastLED's brightness, which every output gets. The underglow and
    // spectator bar get the rest of theirs (never more than the car's) on their copies. Rounded
    // down, so the frame stays under the limit.
    const uint8_t brightness = uint8_t(config.maxBrightness * carScale);
    if (extraScale < carScale){
        const uint8_t extra = carScale > 0.0f ? uint8_t(255.0f * extraScale / carScale) : 0;
        nscale8(ugledsOut, ugLedCount, extra);
        nscale8(specledsOut, specLedCount, extra);
    }
    FastLED.setBrightness(brightness);

    powerNow.wantMa = toMa(baseMa + carMa + extraMa);
    powerNow.ma = toMa(baseMa + carMa * carScale + extraMa * extraScale);
    powerNow.carPct = uint8_t(carScale * 100.0f + 0.5f);
    powerNow.extraPct = uint8_t(extraScale * 100.0f + 0.5f);
    for (uint8_t i = 0; i < NUM_LED_OUTPUTS; i++){
        const bool car = i == OUT_CAR_RGBW || i == OUT_CAR_RGB;
        powerNow.outputMa[i] = toMa(idle[i] + lit[i] * (car ? carScale : extraScale));
    }
    powerNow.boardMa = p.boardMa;
}

// ---- Status LED ----
// Any lamp of type STATUS shows the controller's state (see "Status LED" in the config area). Worked
// out every loop, after the lights have drawn and before the colour order and power limit.
enum StatusLedState : uint8_t {
    STATUS_DRIVING,          // green: Wi-Fi off, receiver signal good
    STATUS_WIFI_WAITING,     // blue, breathing: Wi-Fi on, no phone joined
    STATUS_PHONE,            // blue: Wi-Fi on, a phone joined
    STATUS_NO_RECEIVER,      // orange: no receiver signal
    STATUS_RX_FAILSAFE,      // orange, flashing: frames arriving, but the receiver has lost the transmitter
    STATUS_POWER_LIMIT,      // red: the power limit is dimming the LEDs
    STATUS_UPDATING,         // purple, fast flash: firmware update arriving
    NUM_STATUS_STATES
};
static const char* const STATUS_STATE_NAMES[NUM_STATUS_STATES] = {
    "driving", "wifiWaiting", "phoneJoined", "noReceiver", "receiverFailsafe", "powerLimit", "updating" };
// Red stays on this long after the limit stops dimming, so a short burst (a turbo pop) still shows
constexpr uint32_t STATUS_POWER_HOLD_MS = 2000;
// Read by the web server's task for the status: a single byte, so it isn't locked
static volatile uint8_t statusLedNow = STATUS_DRIVING;

static StatusLedState statusLedState(){
    const uint32_t now = millis();
    static uint32_t lastLimitMs = 0;
    static bool everLimited = false;
    if (powerNow.carPct < 100 || powerNow.extraPct < 100){   // last frame's reading
        lastLimitMs = now;
        everLimited = true;
    }
    if (pixeldrift::otaBusy()){
        return STATUS_UPDATING;
    }
    if (everLimited && now - lastLimitMs < STATUS_POWER_HOLD_MS){
        return STATUS_POWER_LIMIT;
    }

    if (rcSignalLost){
        // A serial receiver still sending frames is in failsafe (or losing them); none at all is
        // a wiring, power or binding problem
        const bool framesArriving = rcIsSerial() && rcLink.anyFrame &&
                                    int32_t(now - rcLink.lastFrameMs) < int32_t(RC_LOST_MS);
        return framesArriving ? STATUS_RX_FAILSAFE : STATUS_NO_RECEIVER;
    }

    if (pixeldrift::webWifiOn()){
        return pixeldrift::webStations() > 0 ? STATUS_PHONE : STATUS_WIFI_WAITING;
    }
    return STATUS_DRIVING;
}

// Orange and purple are never dimmer than this: under it their second colour rounds to nothing, and
// orange (no receiver signal) comes out as the red that means the power limit
constexpr uint8_t STATUS_MIXED_MIN = 28;

// The state's colour at brightness `level` (flashes and the breath included)
static CRGB statusLedColour(StatusLedState state, uint8_t level){
    const uint32_t now = millis();
    if (state == STATUS_UPDATING || state == STATUS_NO_RECEIVER || state == STATUS_RX_FAILSAFE){
        level = max(level, STATUS_MIXED_MIN);
    }
    switch (state){
        case STATUS_UPDATING:     return CHSV(200, 255, (now / 100) % 2 ? level : 0);
        case STATUS_POWER_LIMIT:  return CHSV(0, 255, level);
        case STATUS_NO_RECEIVER:  return CHSV(20, 255, level);
        case STATUS_RX_FAILSAFE:  return CHSV(20, 255, (now / 250) % 2 ? level : 0);
        case STATUS_PHONE:        return CHSV(160, 255, level);
        case STATUS_WIFI_WAITING: return CHSV(160, 255, scale8(level, beatsin8(20, 25, 255)));   // 3 s breath
        default:                  return CHSV(96, 255, level);
    }
}

// ---- The board's own RGB LED (ONBOARD_RGB_PIN) ----
// Its strip number in the PixelDrift LED driver, or -1 if it isn't set up (no LED on this board, or
// the PixelDrift driver couldn't start). Set up at power-up whatever config.json says, so the switch on the
// Setup page works without a reboot. It isn't a FastLED controller: FastLED's brightness (the cap
// and the power limit) would dim it, and it has a brightness of its own.
static int onboardLedStrip = -1;
// What it should show next, in RGB (serviceStatusLed() sets it)
static CRGB onboardLedWant = CRGB::Black;

// True if the board's RGB LED is showing the status LED
static bool statusOnOnboardLed(){
    return onboardLedStrip >= 0 && pixeldrift::config.onboardLed.status;
}

// True if the status LED is shown anywhere: a status lamp on the strip, or the board's RGB LED
static bool statusLedShown(){
    return statusLampOnStrip() || statusOnOnboardLed();
}

// Sets every status lamp, and the board's RGB LED, to the state's colour. Call after the lights
// code, before applyLedColourOrder().
static void serviceStatusLed(){
    const bool onStrip = statusLampOnStrip();
    const bool onBoard = statusOnOnboardLed();
    onboardLedWant = CRGB::Black;
    if (!onStrip && !onBoard){
        return;
    }
    const StatusLedState state = statusLedState();
    statusLedNow = state;
    const uint8_t brightness = pixeldrift::config.statusLed.brightness;
    if (onBoard){
        onboardLedWant = statusLedColour(state, brightness);   // sent as it is: nothing else scales it
    }
    if (!onStrip){
        return;
    }
    // Its own brightness: FastLED's brightness (the cap) takes each channel x (cap + 1) / 256 when it's
    // sent, so it's raised by that first. Not past 255, where the whole colour is scaled to fit.
    const uint16_t capScale = uint16_t(pixeldrift::config.maxBrightness) + 1;
    CRGB colour = statusLedColour(state, brightness);
    const uint32_t top = max(colour.r, max(colour.g, colour.b));
    for (uint8_t c = 0; c < 3; c++){
        const uint32_t v = colour.raw[c];
        colour.raw[c] = top * 256 > 255u * capScale ? v * 255 / top : (v * 256 + capScale - 1) / capScale;
    }
    for (uint16_t i = 0; i < carLedCount && i < pixeldrift::config.lampCount; i++){
        if (carLamp(i).kind == STATUS){
            carleds[i] = colour;
        }
    }
    LEDpwr(ON);   // lit even with the lights off
}

// True if car lamp i shows colour `slot` at some point: as its Running, Function or Dark colour,
// or because the lights code uses that colour for its type (the hazards and turbo pops).
// Exhaust lamps' Function is always the turbo flame, from the exhaust colour, whatever they're set to.
static bool lampUsesColour(uint16_t i, uint8_t slot){
    using namespace pixeldrift;
    if (i >= config.lampCount){
        return false;  // removed on the settings page since power-up
    }
    const Lamp& l = config.lamps[i];
    if (l.running == slot || l.dark == slot || (l.function == slot && l.kind != KIND_EXHAUST)){
        return true;
    }
    if ((slot == COL_HAZARD_FRONT || slot == COL_HAZARD_REAR) && lampFlashesWithHazards(config, l)){
        return lampAtRear(l) == (slot == COL_HAZARD_REAR);
    }
    return slot == COL_EXHAUST && l.kind == KIND_EXHAUST;
}

// The settings page's Colours screen: everything that uses the colour being changed shows it,
// within the brightness limits, and everything else goes dark. Like the lamp flash, it's drawn
// on the output copies, so the lights carry on from where they were afterwards.
static void showColourPreview(uint8_t slot){
    using namespace pixeldrift;
    static CRGB preview[MAX_LAMPS > MAX_UNDERGLOW ? MAX_LAMPS : MAX_UNDERGLOW];
    const CRGB colour = cfgColour(slot);
    for (uint16_t i = 0; i < carLedCount; i++){
        preview[i] = lampUsesColour(i, slot) ? colour : CRGB(CRGB::Black);
    }
    copyInColourOrder(preview, carledsOut, carRgbwCount, config.outputs[OUT_CAR_RGBW].order);
    copyInColourOrder(preview + carRgbwCount, carledsOut + carRgbwCount, carLedCount - carRgbwCount,
                      config.outputs[OUT_CAR_RGB].order);
    CRGB ugColour = CRGB::Black;
    if (slot == COL_UNDERGLOW_1 || slot == COL_UNDERGLOW_2 || slot == COL_UNDERGLOW_MAN){
        ugColour = colour;
        ugColour.nscale8(config.underglowMaxBrightness);
    }
    fill_solid(preview, ugLedCount, ugColour);
    copyInColourOrder(preview, ugledsOut, ugLedCount, config.outputs[OUT_UNDERGLOW].order);
    // The spectator bar: each of its colours on the whole bar
    fill_solid(preview, specLedCount, CRGB::Black);
    if (slot == COL_SPEC_IDLE || slot == COL_SPEC_THROTTLE || slot == COL_SPEC_BRAKE){
        fill_solid(preview, specLedCount, colour);
    }
    copyInColourOrder(preview, specledsOut, specLedCount, config.outputs[OUT_SPECTATOR].order);
}

// The Setup screen's colour-order test: LED output `output` shows pure red, green or blue
// (`rgb` 0, 1 or 2) through its colour order, so a wrong order shows as the wrong colour, and
// everything else goes dark. Drawn on the output copies, like the colour preview.
static void showOrderTest(uint8_t output, uint8_t rgb){
    using namespace pixeldrift;
    CRGB colour = CRGB::Black;
    colour.raw[rgb < 3 ? rgb : 0] = 255;
    CRGB* out = carledsOut;
    uint16_t first = 0, count = 0;
    switch (output){
        case OUT_CAR_RGBW:  count = carRgbwCount; break;
        case OUT_CAR_RGB:   first = carRgbwCount; count = carLedCount - carRgbwCount; break;
        case OUT_UNDERGLOW: out = ugledsOut; count = ugLedCount;
                            colour.nscale8(config.underglowMaxBrightness); break;  // within its usual limit
        case OUT_SPECTATOR: out = specledsOut; count = specLedCount; break;
        default: return;
    }
    CRGB sent;
    copyInColourOrder(&colour, &sent, 1, config.outputs[output].order);
    fill_solid(carledsOut, carLedCount, CRGB::Black);
    fill_solid(ugledsOut, ugLedCount, CRGB::Black);
    fill_solid(specledsOut, specLedCount, CRGB::Black);
    fill_solid(out + first, count, sent);
}

// Sends a colour to the board's RGB LED, in its colour order. Only when it changes (at most every
// 20 ms, which is plenty for the breath and the flashes) and once a second anyway: a WS2812 keeps
// its colour, so a glitch on the line would otherwise stay. Call after FastLED.show(), so the
// strips go first; a 1-LED frame then takes a driver slot for about 0.3 ms.
static void sendOnboardLed(CRGB want){
    constexpr uint32_t MIN_GAP_MS = 20, REFRESH_MS = 1000;
    if (onboardLedStrip < 0){
        return;
    }
    static CRGB sent = CRGB::Black;
    static uint8_t sentOrder = 0xFF;   // nothing sent yet
    static uint32_t lastMs = 0;
    const uint32_t now = millis();
    const uint8_t order = pixeldrift::config.onboardLed.order;
    if (sentOrder != 0xFF && now - lastMs < MIN_GAP_MS){
        return;
    }
    if (want == sent && order == sentOrder && now - lastMs < REFRESH_MS){
        return;
    }
    CRGB ordered;
    copyInColourOrder(&want, &ordered, 1, order);
    uint8_t* out = pixeldrift::ledRmtFrame(onboardLedStrip);   // its last frame went out long ago
    if (out == nullptr){
        return;
    }
    out[0] = ordered.raw[0];
    out[1] = ordered.raw[1];
    out[2] = ordered.raw[2];
    pixeldrift::ledRmtSend(onboardLedStrip, 1);
    sent = want;
    sentOrder = order;
    lastMs = now;
}

// Writes LED colours as one hex string, RRGGBB per LED, for the settings page's live view
static void addHexColours(JsonObject out, const char* key, const CRGB* leds, uint16_t count){
    static const char HEX_DIGITS[] = "0123456789abcdef";
    char buf[6 * (pixeldrift::MAX_LAMPS > pixeldrift::MAX_UNDERGLOW ? pixeldrift::MAX_LAMPS : pixeldrift::MAX_UNDERGLOW) + 1];
    size_t n = 0;
    for (uint16_t i = 0; i < count && n + 6 < sizeof buf; i++){
        for (uint8_t c = 0; c < 3; c++){
            buf[n++] = HEX_DIGITS[leds[i].raw[c] >> 4];
            buf[n++] = HEX_DIGITS[leds[i].raw[c] & 0x0F];
        }
    }
    buf[n] = '\0';
    out[key] = buf;  // a char array, so ArduinoJson copies it
}

// Fills in the live part of the settings page's status (GET /api/status). It runs on the web
// server's task, so it only reads.
void webStatus(JsonObject out){
    out["version"] = FIRMWARE_VERSION;  // "MAJOR.MINOR.FIX"
    out["buildDate"] = BUILD_DATE;      // "DD.MM.YYYY"
    out["boot"] = pixeldrift::otaBootId();   // changes at every boot, so the page can spot a restart
    // Why the car started this time, and the restarts it didn't ask for (brownout, crash, watchdog)
    // counted since the Setup page last cleared them, with the last one's reason
    out["startedBy"] = pixeldrift::resetReasonName(pixeldrift::bootReason());
    out["unexpectedRestarts"] = pixeldrift::unexpectedRestarts();
    if (pixeldrift::unexpectedRestarts() > 0){
        out["lastUnexpectedRestart"] = pixeldrift::resetReasonName(pixeldrift::lastUnexpectedReason());
    }
    #if defined (BOARD_SEEED_XIAO_ESP32S3)
        out["board"] = "XIAO ESP32S3";
    #elif defined (BOARD_SEEED_XIAO_ESP32C3)
        out["board"] = "XIAO ESP32C3";
    #elif defined (BOARD_ESP32_S3_SUPER_MINI)
        out["board"] = "ESP32-S3 SuperMini";
    #elif defined (BOARD_PIXELDRIVT_REV_1_0)
        out["board"] = "PixelDrift Rev-1.0";
    #endif
    #if defined(CONFIG_FROM_SOURCE)
        out["configFromSource"] = true;  // config.json is rebuilt from main.cpp at every boot
    #else
        out["configFromSource"] = false;
    #endif
    #if defined(LED_TEST)
        out["mode"] = "LED test";
    #elif defined(RC_INPUT_TEST)
        out["mode"] = "RC input test";
    #else
        out["mode"] = "running";
    #endif

    // The car lamps (strip order) and the underglow as they are lit right now, before the
    // brightness cap. Lamps added on the page since power-up aren't on the strip until a reboot.
    addHexColours(out, "leds", carleds, carLedCount);
    addHexColours(out, "ugLeds", ugleds, ugLedCount);
    addHexColours(out, "specLeds", specleds, specLedCount);

    // The LED power limit: this frame's estimated current (LEDs + board) as sent, what it would be
    // without the limit, the limit (0 = off), and how far it's dimmed (% of the brightness cap)
    JsonObject power = out["power"].to<JsonObject>();
    power["ma"] = powerNow.ma;
    power["wantMa"] = powerNow.wantMa;
    power["limitMa"] = pixeldrift::config.power.limitMa;
    power["carPct"] = powerNow.carPct;
    power["extraPct"] = powerNow.extraPct;
    // Where it goes: the board, and each LED output as sent (its dark LEDs included)
    JsonObject parts = power["parts"].to<JsonObject>();
    parts["board"] = powerNow.boardMa;
    for (uint8_t i = 0; i < pixeldrift::NUM_LED_OUTPUTS; i++){
        parts[pixeldrift::ledOutputName(i)] = powerNow.outputMa[i];
    }

    // The battery (BATT_VOLTAGE_LVC builds): its voltage, cells, cutoff and state (see battery.h)
    #if defined (BATT_VOLTAGE_LVC)
        pixeldrift::batteryStatus(out["battery"].to<JsonObject>());
    #endif

    // What the status LED is showing (see StatusLedState), if there's one on the strip or on the board's RGB LED
    if (statusLedShown()){
        out["statusLed"] = STATUS_STATE_NAMES[statusLedNow < NUM_STATUS_STATES ? statusLedNow : 0];
    }

    // The LED driver in use since power-up and, for PixelDrift's own, how its refills are doing:
    // frames sent, frames cut short by a late refill (harmless), frames glitched (the hardware ran
    // past the data), errors, resets, and the closest a refill came to being late in the last 5 s
    JsonObject driver = out["ledDriver"].to<JsonObject>();
    driver["name"] = ledDriverInUse < pixeldrift::NUM_LED_DRIVERS ? pixeldrift::ledDriverName(ledDriverInUse) : "none";
    if (ledDriverInUse == pixeldrift::LED_DRIVER_PIXELDRIFT){
        pixeldrift::LedRmtStats s;
        pixeldrift::ledRmtStats(s);
        driver["frames"] = s.frames;
        driver["cut"] = s.cut;
        driver["stale"] = s.stale;
        driver["errors"] = s.errors;
        driver["resets"] = s.stuck;
        const uint16_t slackUs = ledSlackUs;
        if (slackUs != 0xFFFF){
            driver["slackUs"] = slackUs;
        }
    }


        JsonObject rc = out["rc"].to<JsonObject>();
        rc["protocol"] = pixeldrift::rcProtocolName(rcProtocol);  // the one in use (a change needs a reboot)
        rc["channels"] = rcChannels;
        rc["signal"] = !rcSignalLost;
        if (rcSignalLost){
            rc["lostWhy"] = rcLostReason();
        }
        rc["steering"] = int(steeringAngle);
        rc["throttle"] = throttlePercent;
        // Each aux channel's position (or knob 0..255); null for a PWM aux wire with no pulses
        JsonArray aux = rc["aux"].to<JsonArray>();
        for (uint8_t i = 0; i < rcNumAux(); i++){
            if (rcAuxConnected(i)) aux.add(auxVal[i]);
            else aux.add(nullptr);
        }
        if (rcIsSerial()){
            // Each channel's reading as the receiver sends it, for learning the calibration
            JsonArray raw = rc["raw"].to<JsonArray>();
            for (uint8_t i = 0; i < rcChannels; i++){
                raw.add(rcRaw[i]);
            }
            // How the link is doing (see SerialRcLink), so the RC screen can say what's wrong
            JsonObject link = rc["link"].to<JsonObject>();
            link["fps"] = rcLink.framesPerSec;
            link["frames"] = rcLink.frames;
            if (rcLink.anyFrame){   // left out until the first frame
                const int32_t age = int32_t(millis() - rcLink.lastFrameMs);
                link["frameAgeMs"] = age > 0 ? age : 0;
            }
            link["lostFrames"] = rcLink.lostFrames;
            link["failsafeFrames"] = rcLink.failsafeFrames;
            link["lostFlag"] = rcLink.lostFlag && !rcLink.lostFlagIgnored;
            link["failsafe"] = rcLink.failsafeFlag;
            link["uartErrors"] = (uint32_t)rcLink.uartErrors;
            link["badFrames"] = SerialRC_badFrames();
            // Steering (CH1) and throttle (CH2) neutral in use, in receiver units, and whether it's being measured
            JsonArray neutral = rc["neutral"].to<JsonArray>();
            neutral.add(SerialRC_neutral(STEERING));
            neutral.add(SerialRC_neutral(THROTTLE));
            rc["neutralLearning"] = SerialRC_learning();
            rc["neutralKept"] = SerialRC_neutralKept();   // kept from before an unexpected restart
            rc["neutralSaved"] = SerialRC_neutralFromSaved();   // the saved centre at power-up (learning off)
        }
        else{
            // Each input's filtered pulse (throttle, steering, aux 1, aux 2, as rc.pwmCal; 0 until the first),
            // the learned throttle and steering neutral, in us, and how they're measured
            JsonArray us = rc["us"].to<JsonArray>();
            JsonArray neutral = rc["neutralUs"].to<JsonArray>();
            for (uint8_t i = 0; i < NUM_PWM_INPUTS; i++){
                us.add(pwmCh[i].us);
                if (i == PWM_THROTTLE || i == PWM_STEERING) neutral.add(pwmCh[i].neutralUs);
            }
            rc["capture"] = Pwm_rx.method();
            rc["neutralKept"] = pwmCh[PWM_THROTTLE].kept || pwmCh[PWM_STEERING].kept;   // kept from before an unexpected restart
            rc["neutralSaved"] = pwmCh[PWM_THROTTLE].fromSaved || pwmCh[PWM_STEERING].fromSaved;   // saved centre (learning off)
        }

        JsonObject car = out["car"].to<JsonObject>();
        car["throttle"] = carStateName(carState[THROTTLE]);
        car["steering"] = carStateName(carState[STEERING]);
        car["lights"]   = mainLightsOn();
        car["hazards"]  = hazardsActive;
        car["underglow"] = pixeldrift::underglowFxName(ugFxNow);
        car["underglowBy"] = ugSourceName(ugSourceNow);
        if (auxFn.underglowFitted) car["underglowAux"] = auxFn.underglowAux;   // the underglow switch, 0 = AUX1
        // Counting down to the hazards: lights on, throttle idle and hazards switched on
        if (pixeldrift::config.features.hazards && !hazardsActive && mainLightsOn() && carState[THROTTLE] == IDLING){
            const uint32_t idleMs = millis() - hazardIdleStartMs;
            const uint32_t waitMs = pixeldrift::config.timings.hazardIdleMs;
            car["hazardsInS"] = idleMs < waitMs ? (waitMs - idleMs + 999) / 1000 : 0;
        }

}

// ---- Low-battery cutoff (BATT_VOLTAGE_LVC) ----
#if defined (BATT_VOLTAGE_LVC)
// Sends one colour to the board's RGB LED straight away (sendOnboardLed() waits between changes)
static void onboardLedNow(CRGB c){
    if (onboardLedStrip < 0){
        return;
    }
    CRGB ordered;
    copyInColourOrder(&c, &ordered, 1, pixeldrift::config.onboardLed.order);
    uint8_t* out = pixeldrift::ledRmtFrame(onboardLedStrip);
    if (out == nullptr){
        return;
    }
    out[0] = ordered.raw[0];
    out[1] = ordered.raw[1];
    out[2] = ordered.raw[2];
    pixeldrift::ledRmtSend(onboardLedStrip, 1);
}

// The battery has stayed under the cutoff: every LED off, three red flashes on the board's RGB LED
// (so a dark car can be told from a fault), the LED data lines held low, then deep sleep with no
// wake-up. Doesn't return.
[[noreturn]] static void batteryCutoff(){
    Terminal.println("[battery] low battery: lights off, going to sleep");
    fill_solid(carledsOut, pixeldrift::MAX_LAMPS, CRGB::Black);
    fill_solid(ugledsOut, pixeldrift::MAX_UNDERGLOW, CRGB::Black);
    fill_solid(specledsOut, pixeldrift::MAX_SPECTATOR, CRGB::Black);
    FastLED.show();
    FastLED.show();   // twice: the first waits for any frame still going out
    if (ledPowerPin != pixeldrift::PIN_NONE){
        digitalWrite(ledPowerPin, LOW);   // LED power off, whatever the status lamp wants
    }
    const uint8_t level = max<uint8_t>(pixeldrift::config.statusLed.brightness, 64);
    for (uint8_t i = 0; i < 3; i++){
        onboardLedNow(CRGB(level, 0, 0));
        delay(200);
        onboardLedNow(CRGB::Black);
        delay(200);
    }
    delay(20);   // the last frames out and latched (a frame of 300 LEDs takes ~9 ms)
    #if defined (LED_PINS_ONLY_DRIVE_LEDS)
        // Held low through the sleep: every LED data line (the ones no output uses would float too, with
        // the LEDs still on 5 V), the board's RGB LED and the LED power switch (off)
        uint8_t pins[sizeof(BOARD_LED_PIN_LIST) + 2];
        memcpy(pins, BOARD_LED_PIN_LIST, sizeof(BOARD_LED_PIN_LIST));
        pins[sizeof(BOARD_LED_PIN_LIST)] = ONBOARD_RGB_PIN;
        pins[sizeof(BOARD_LED_PIN_LIST) + 1] = ledPowerPin;
    #else
    // Held low through the sleep: every LED data line, the board's RGB LED and the LED power switch (off)
    uint8_t pins[pixeldrift::NUM_LED_OUTPUTS + 2];
    for (uint8_t i = 0; i < pixeldrift::NUM_LED_OUTPUTS; i++){
        pins[i] = pixeldrift::config.outputs[i].pin;
    }
    pins[pixeldrift::NUM_LED_OUTPUTS] = ONBOARD_RGB_PIN;
    pins[pixeldrift::NUM_LED_OUTPUTS + 1] = ledPowerPin;
    #endif
    pixeldrift::batterySleepForever(pins, sizeof pins);
}
#endif

void setup(){
     
    if (BOARD_HAS_LED_POWER){
        pinMode(LEDPWRPIN, OUTPUT);
        digitalWrite(LEDPWRPIN, LOW);
    }
    
    #if defined (LED_PINS_ONLY_DRIVE_LEDS)
        // Every LED data line low, used or not, so no strip can pick up noise as colours while the car
        // starts, or for good on an output with no LEDs or no pin (Unassigned)
        for (uint8_t pin : BOARD_LED_PIN_LIST){
            pinMode(pin, OUTPUT);
            digitalWrite(pin, LOW);
        }
    #endif
    // delay(1000);
    delay(500);

    Terminal.begin(115200);
    Terminal.println("Controller Starting...");
    Terminal.printf("Build Ver %s %s\n", FIRMWARE_VERSION, BUILD_DATE);

    pixeldrift::bootInfoBegin(Terminal);   // why the chip started; counts restarts it didn't ask for
    pixeldrift::otaBegin(Terminal);   // which firmware slot is running; keeps new firmware once it has run a while
    pixeldrift::configSetBoardPins(boardLedPins());  // so config.json's LED pins can be checked
    pixeldrift::configBegin(Terminal);
    #if defined(CONFIG_FROM_SOURCE)
        pixeldrift::configFactoryReset();  // this file is the source of truth (see CONFIG_FROM_SOURCE)
        Terminal.println("[config] CONFIG_FROM_SOURCE: rebuilt config.json from main.cpp");
    #endif
    pixeldrift::configPrintSummary(Terminal);
    ugLevel = pixeldrift::config.underglow.brightness;
    #if defined (BATT_VOLTAGE_LVC)
        // Readings start now; the cell count follows 2 s after a battery shows up
        pixeldrift::batteryBegin(BATT_SENSE_PIN, BATT_DIVIDER_TOP_OHM, BATT_DIVIDER_BOTTOM_OHM, Terminal);
    #endif

    // The LED power switch moves to config.json's pin (the build default has been held low until now)
    ledPowerPin = pixeldrift::config.ledPowerPin;
    if (ledPowerPin != pixeldrift::PIN_NONE && ledPowerPin != LEDPWRPIN){
        pinMode(ledPowerPin, OUTPUT);
        digitalWrite(ledPowerPin, LOW);
    }


    rcProtocol = pixeldrift::config.rc.protocol;
    rcChannels = rcIsSerial() ? pixeldrift::config.rc.channels : NUM_PWM_WIRES;   // PWM: one per wire
    if (rcIsSerial()){
        SerialRC_init();
        SerialRC_startNeutral();   // saved centre after a brownout or crash mid-drive, or with learning off
        SerialRC_checkRangesChanged();   // notes the ranges in use at power-up
        delay(500);
    }
    else{
        PwmRC_init();
        PwmRC_startNeutral();   // saved centre after a brownout or crash mid-drive, or with learning off
        PwmRC_checkRangesChanged();   // notes the ranges in use at power-up
    }
    Terminal.printf("RC init complete: %s, %u channels\n", pixeldrift::rcProtocolName(rcProtocol), rcChannels);


    // The car LED outputs are sized from config.json's lamp list: the first RGBW-count lamps are on
    // the RGBW output, the rest on the RGB output. configValidate() keeps the two counts adding up
    // to the number of lamps. Pins and chipsets come from config.json too.
    // The LED driver comes first: PixelDrift's own on the S3, FastLED's on other chips
    #if PD_LED_RMT
    if (pixeldrift::ledRmtBegin(Terminal)){
        ledDriverInUse = pixeldrift::LED_DRIVER_PIXELDRIFT;
        Terminal.printf("[leds] LED driver: PixelDrift RMT\n");
    }
    else{
        Terminal.printf("[leds] the PixelDrift LED driver couldn't start, so the LEDs stay off\n");
    }
    #else
    ledDriverInUse = pixeldrift::LED_DRIVER_FASTLED;
    Terminal.printf("[leds] LED driver: FastLED\n");
    #endif
    carRgbwCount = pixeldrift::config.outputs[pixeldrift::OUT_CAR_RGBW].count;
    carLedCount  = carRgbwCount + pixeldrift::config.outputs[pixeldrift::OUT_CAR_RGB].count;
    addLedOutput(pixeldrift::OUT_CAR_RGBW, carledsOut, carRgbwCount, true);
    addLedOutput(pixeldrift::OUT_CAR_RGB, carledsOut + carRgbwCount, carLedCount - carRgbwCount, false);
    // The underglow output is set up whenever it has LEDs, so the underglow switch in config.json
    // can turn it on and off without a reboot. Its length needs one.
    ugLedCount = pixeldrift::config.outputs[pixeldrift::OUT_UNDERGLOW].count;
    addLedOutput(pixeldrift::OUT_UNDERGLOW, ugledsOut, ugLedCount, false);
    // The spectator bar, the same way: its switch is live, its length needs a reboot
    specLedCount = pixeldrift::config.outputs[pixeldrift::OUT_SPECTATOR].count;
    addLedOutput(pixeldrift::OUT_SPECTATOR, specledsOut, specLedCount, false);
    // The board's own RGB LED, for the status LED: a 1-LED WS2812 strip in the PixelDrift driver,
    // set up whatever config.json says so it can be switched on and off without a reboot
    if (ONBOARD_RGB_PIN != pixeldrift::PIN_NONE){
        if (ledDriverInUse == pixeldrift::LED_DRIVER_PIXELDRIFT){
            const RmtTiming t = rmtTimingFor(LT_WS2812);
            onboardLedStrip = pixeldrift::ledRmtAddStrip(ONBOARD_RGB_PIN, 1, 3, t.t1, t.t2, t.t3, t.resetUs);
        }
        Terminal.printf("[leds] Board's RGB LED (GPIO%u): %s\n", ONBOARD_RGB_PIN,
                        onboardLedStrip >= 0 ? "ready for the status LED" : "off (needs the PixelDrift LED driver)");
    }

    Terminal.println("LED init complete...");

    // Wi-Fi access point for the settings page: on for config.json's wifi.apWindowS seconds,
    // and until the page's Done button if a phone joins. Once it's off, the BOOT button turns it
    // back on (see web.h).
    pixeldrift::webBegin(Terminal, webStatus, BOOT_BUTTON_PIN);

    // No waiting for the receiver here: until its signal arrives the car counts as stopped
    // (see updateRcSignal()), and the settings page works without one.
    
    ugLevel = pixeldrift::config.underglow.brightness; 

    Terminal.println("Controller Running");   
};

void loop(){
    pixeldrift::otaLoop();
    #if defined (BATT_VOLTAGE_LVC)
        // Waits for a firmware update that's being written, then cuts off
        if (pixeldrift::batteryLoop(pixeldrift::otaBusy())){
            batteryCutoff();
        }
    #endif
    if (pixeldrift::webLoop()){
        // Settings changed on the page. Most are read straight from pixeldrift::config; these are copied out.
        ugLevel = pixeldrift::config.underglow.brightness;        
        SerialRC_SetChannelLimts();
        // New ranges: measure the throttle and steering centre again
        if (rcIsSerial()) SerialRC_checkRangesChanged();
        else PwmRC_checkRangesChanged();
    }
    // The settings page's "flash this lamp", colour-order test and colour preview. Checked first,
    // so the LED power stays on this loop. If more than one is asked for, the first of those wins.
    uint16_t identifyLamp = 0;
    bool identifyLit = false;
    const bool identifying = pixeldrift::webIdentify(identifyLamp, identifyLit) && identifyLamp < carLedCount;
    uint8_t testOutput = 0, testRgb = 0;
    const bool orderTesting = !identifying && pixeldrift::webOrderTest(testOutput, testRgb);
    uint8_t previewSlot = 0;
    const bool previewing = !identifying && !orderTesting && pixeldrift::webColourPreview(previewSlot);
    uint8_t previewUgFx = 0;
    const bool previewingUg = !identifying && !orderTesting && !previewing && ugLedCount > 0 &&
                              pixeldrift::webUnderglowPreview(previewUgFx);
    pageShowingLeds = identifying || orderTesting || previewing || previewingUg;

    updateRCValues();
    updateCarStates();
    serviceSignalLamps();        
    serviceStatusLed();   // over the lamp colours, so it wins whatever the lights are doing
    
    if (previewingUg){
        // The Lamps screen's "Show on the car": that effect on the underglow, lit even with the lights off
        LEDpwr(ON);
        ugSourceNow = UG_BY_PREVIEW;
        serviceUnderglow(previewUgFx);
    }
    applyLedColourOrder();
    const bool onboardTesting = orderTesting && testOutput == pixeldrift::ORDER_TEST_ONBOARD;
    if (orderTesting && !onboardTesting){
        LEDpwr(ON);
        showOrderTest(testOutput, testRgb);
    }
    if (previewing){
        LEDpwr(ON);
        showColourPreview(previewSlot);
    }
    if (identifying){
        // Only that lamp, in white, so it's easy to spot whatever the lights are doing. Done on
        // the output copy (white and off are the same in any colour order), so the lights carry on
        // from where they were afterwards.
        LEDpwr(ON);
        fill_solid(carledsOut, carLedCount, CRGB::Black);
        carledsOut[identifyLamp] = identifyLit ? CRGB::White : CRGB::Black;
    }
    applyPowerLimit();  // the brightness cap from the config, dimmed further to stay under the power limit
    FastLED.show();
    // The board's RGB LED: the status LED, or pure red, green or blue for its colour-order test (at
    // least 64, so it's easy to tell apart)
    CRGB onboard = onboardLedWant;
    if (onboardTesting){
        onboard = CRGB::Black;
        const uint8_t level = pixeldrift::config.statusLed.brightness;
        onboard.raw[testRgb < 3 ? testRgb : 0] = level < 64 ? 64 : level;
    }
    sendOnboardLed(onboard);
    serviceLedDriverStats();
}
