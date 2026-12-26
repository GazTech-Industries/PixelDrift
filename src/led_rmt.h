// PixelDrift's own RMT LED driver for the ESP32-S3 (ESP-IDF 5 and later).
//
// Why: FastLED's RMT5 driver gives each of our 4 LED outputs one 48-symbol RMT memory block
// and refills it from an interrupt every ~30 us. When a refill is late, the RMT hardware sends
// the old block again, so a frame comes out 2 LEDs too long and every colour after that point
// lands 2 LEDs later (seen in PulseView captures of the testbench). FastLED's old RMT4 driver
// (IDF 4) was much better at this. This driver does what RMT4 did, and a bit more:
//
//  - Bigger buffers. The S3 lets a transmit channel borrow the memory of the channels after it,
//    including the 4 receive channels we don't use. So there are 2 transmit "slots": channel 0
//    with 3 blocks (144 symbols) and channel 3 with 5 blocks (240 symbols). That gives a refill
//    about 100 us (channel 0) and 200 us (channel 3) of slack, instead of 30 us.
//  - Strips take turns. At most 2 strips are sent at once; the others wait in a queue and the
//    interrupt starts the next one as soon as a slot is free (RMT4 did the same).
//  - One interrupt for the whole RMT, at level 3, allocated as IRAM-safe, with all its code in
//    IRAM and all its data in internal RAM. So it keeps running while the flash is busy (saving
//    settings, Wi-Fi's own flash writes), which stalls ordinary interrupts. It's allocated on the
//    core that calls ledRmtBegin(): Arduino's loop core (1), away from Wi-Fi on core 0.
//  - The pixels are scaled (brightness, dithering, RGBW) before sending, so the interrupt only
//    turns bytes into RMT symbols.
//  - A late refill never re-sends old data. The data in the memory always has an end marker after
//    it, which the next refill replaces. If that refill is too late, the hardware stops at the
//    marker, on a whole LED. The LEDs after that keep their last colour until the next frame, which
//    is invisible (RMT4 did this too). These are counted (LedRmtStats' cut).
//  - A refill that's late but in time catches up: it works out from the CPU clock how much has been
//    sent (every bit of a strip is the same length), so the memory is filled right up again and one
//    held-up interrupt doesn't leave the rest of the frame with less slack.
// test/led_rmt runs the driver on a PC against a simulated RMT, with interrupts held up.
//
// The FastLED side (brightness, dithering, RGBW, colour order, the power limit) is unchanged:
// main.cpp plugs this in as a FastLED controller (RmtLedController).
#pragma once

#include <Arduino.h>
#include "esp_idf_version.h"

// 1 if this build has the PixelDrift driver (ESP32-S3 with ESP-IDF 5 or later). Builds that have it
// leave FastLED's own driver out (main.cpp), which saves about 95 KB of flash; others use FastLED's.
#if defined(CONFIG_IDF_TARGET_ESP32S3) && ESP_IDF_VERSION_MAJOR >= 5
    #define PD_LED_RMT 1
#else
    #define PD_LED_RMT 0
#endif

namespace pixeldrift {

// True if this build has the driver (ESP32-S3 with ESP-IDF 5 or later)
bool ledRmtAvailable();

// Sets up the RMT and its interrupt. Call once, from setup() (Arduino's loop core). False if the
// driver isn't in this build (use FastLED's driver) or the interrupt couldn't be allocated (the LEDs
// stay off: an S3 build has no other driver).
bool ledRmtBegin(Print& log);

// Adds one strip. Timing in nanoseconds, in FastLED's three-phase form: a 0 bit is t1 high then
// t2 + t3 low, a 1 bit is t1 + t2 high then t3 low. resetUs = how long the line stays low between
// frames. Returns the strip's number, or -1 if there's no room (memory, or too many strips).
int ledRmtAddStrip(uint8_t pin, uint16_t ledCount, uint8_t bytesPerLed,
                   uint16_t t1Ns, uint16_t t2Ns, uint16_t t3Ns, uint16_t resetUs);

uint16_t ledRmtLedCount(int strip);
uint8_t ledRmtBytesPerLed(int strip);

// Waits until the strip's last frame has gone out (and its reset time has passed), then returns
// its byte buffer to fill: ledRmtLedCount() x ledRmtBytesPerLed() bytes, in the order they're sent.
// nullptr for a bad strip number.
uint8_t* ledRmtFrame(int strip);

// Sends the first `leds` LEDs of the buffer. Returns straight away: the strip goes out now if a
// slot is free, or as soon as one is.
void ledRmtSend(int strip, uint16_t leds);

struct LedRmtStats {
    uint32_t frames;     // strip frames sent
    uint32_t cut;        // frames ended early on a whole LED because a refill was late (harmless)
    uint32_t stale;      // frames stopped because the hardware missed the end marker (a glitch, not expected)
    uint32_t errors;     // RMT error interrupts
    uint32_t stuck;      // times a strip didn't finish within 100 ms and the driver was reset
    uint32_t minSlackUs; // closest a refill came to being late, in us (since the last reset), or 0xFFFF if none yet
    uint8_t  irqLevel;   // interrupt level in use
    uint8_t  irqCore;    // core it runs on
};
// Copies the counters. resetMinSlack starts minSlackUs again.
void ledRmtStats(LedRmtStats& out, bool resetMinSlack = false);

}  // namespace pixeldrift
