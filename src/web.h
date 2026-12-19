// Wi-Fi access point and the config web API.
//
// At power-up the board opens its own access point ("PixelDrift-XXXX" unless config.json
// names one), with its pages at http://192.168.4.1/. If no phone joins within wifi.apWindowS
// seconds, Wi-Fi turns off for the rest of the run. Once a phone joins, the board is in config
// mode: the lights keep running from the RC input, settings changed on the page show on the car
// straight away, and Wi-Fi stays on until the settings page's "Done" button (POST /api/exit),
// a profile button on the welcome page (POST /api/drive) or a power cycle.
//
// While Wi-Fi is off, the board's BOOT button turns it back on, as at power-up: the access point
// opens for wifi.apWindowS seconds and a phone that joins puts the board in config mode. The
// button is only read while Wi-Fi is off, and never at power-up (the chip reads it then to pick
// its boot mode): the pin is set up when Wi-Fi first turns off, and a press only counts once the
// button has been seen up, so holding it through power-up does nothing.
//
// The web server runs in its own task, so it never changes `config` directly. Changes from
// the page are checked and queued, and webLoop() (called from loop()) applies them between
// frames and saves config.json a moment after the last change.

#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>

#include "config.h"   // NUM_LED_OUTPUTS

namespace pixeldrift {

// main.cpp fills in the live part of GET /api/status and /api/live (RC readings, car state).
// Called from the web server's task, and from webLoop() for /api/live, so it should only read
// simple values.
using WebStatusFiller = void (*)(JsonObject out);

// Starts the access point and the web server. Call from setup(), after configBegin().
// bootButtonPin is the board's BOOT button (GPIO0 on the ESP32-S3), or PIN_NONE for none.
void webBegin(Print& log, WebStatusFiller status, uint8_t bootButtonPin);

// Call every loop(). Applies changes from the page, saves them, runs the AP window and the
// page's Done / Reboot buttons. Returns true when `config` has just changed, so main.cpp can
// re-apply anything it copies out of it (like the receiver calibration).
bool webLoop();

bool webWifiOn();      // the access point is up
bool webConfigMode();  // a phone has joined since power-up and hasn't pressed Done
uint8_t webStations(); // phones (or laptops) joined to the access point right now (checked every 250 ms)
bool webPreviewLights(); // the page's "Lights on" switch: show the lights as if switched on

// The page's "flash this lamp" and "flash each lamp in strip order". True while a car lamp
// should be picked out: `lamp` is its place in the strip, and `lit` says whether it is in the
// on or off part of its flash. main.cpp darkens the other car lamps meanwhile.
bool webIdentify(uint16_t& lamp, bool& lit);

// The Colours screen's preview. True while the car should light only what uses colour `slot`
// (a ColourSlot), so a colour can be changed while watching it. The page keeps it going while
// the screen is open; it stops a few seconds after the page stops asking.
bool webColourPreview(uint8_t& slot);

// The Setup screen's colour-order test. True while LED output `output` (a LedOutputId) should
// show pure red, green or blue (`rgb` 0, 1 or 2) through its colour order, with everything else
// dark. Like the colour preview, it stops a few seconds after the page stops asking.
// `output` is ORDER_TEST_ONBOARD for the board's own RGB LED: then only that LED shows it.
constexpr uint8_t ORDER_TEST_ONBOARD = NUM_LED_OUTPUTS;
bool webOrderTest(uint8_t& output, uint8_t& rgb);

// The Lamps screen's "Show on the car". True while the underglow should run effect `fx` (an
// UnderglowFx) whatever its switch says, lit even with the main lights off. Like the colour
// preview, it stops a few seconds after the page stops asking.
bool webUnderglowPreview(uint8_t& fx);

// The Steering dimmer's new underglow brightness, once the steering is let go. Sets it in `config`
// (and in a change from the page that's waiting, so that doesn't put the old one back) and saves
// config.json: straight away if Wi-Fi is off, else a moment later like a change from the page.
void webSetUnderglowBrightness(uint8_t level);

}  // namespace pixeldrift
