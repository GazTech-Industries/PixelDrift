#pragma once
// Battery monitor and low-voltage cutoff (main.cpp's BATT_VOLTAGE_LVC, PixelDrift carrier board).
//
// The battery's voltage comes in through a resistor divider (100k / 15k on the carrier, with 100 nF
// at the pin) on an ADC1 pin, so it can be read with Wi-Fi on. The ESP32-S3's ADC is noisy and a few
// percent out, so:
//   - every 20 ms, 8 readings through the core's calibrated millivolt call (the chip's eFuse curve),
//     the highest and lowest dropped and the rest averaged
//   - a shown reading, smoothed over about 1 s
//   - a cutoff reading that falls slowly (8 s) and rises quickly (1 s), so a motor or LED load that
//     pulls the pack down for a moment doesn't count, but a pack that stays low does
//   - the cutoff only once the cutoff reading has stayed under the line for 10 s, and that wait only
//     starts again once it's back 50 mV a cell above it
//   - a one-point correction from a meter (battery.cal) for what's left of the gain error
// Under about 4.5 V there's no battery (the board is on USB power alone): nothing is cut off. The cell
// count is worked out 2 s after a battery appears (2S..4S from the voltage), unless battery.cells sets it.
//
// The cutoff itself (lights off, LED data lines held low, deep sleep with no wake-up) is main.cpp's
// job: batteryLoop() says when, and batterySleepForever() does the last part.

#include <Arduino.h>
#include <ArduinoJson.h>

namespace pixeldrift {

enum BatteryState : uint8_t {
    BATTERY_NONE,       // under ~4.5 V: no battery, the board is on USB power
    BATTERY_SETTLING,   // just connected: waiting 2 s before working out the cells
    BATTERY_OK,
    BATTERY_LOW,        // within 0.1 V a cell of the cutoff
    BATTERY_CUTTING,    // under the cutoff: counting down to it
    NUM_BATTERY_STATES
};

// pin: an ADC1 GPIO. topOhm / bottomOhm: the divider (battery to pin, pin to ground).
void batteryBegin(uint8_t pin, uint32_t topOhm, uint32_t bottomOhm, Print& log);

// Call every loop: reads the pin every 20 ms and runs the cutoff timer. `hold` = don't cut off yet
// (a firmware update is being written): the timer keeps running and the cutoff happens after.
// Returns true when the lights should go off and the board should sleep.
bool batteryLoop(bool hold);

// For GET /api/status: the readings, the cells, the cutoff voltage and the state. Only reads.
void batteryStatus(JsonObject out);

uint16_t batteryMv();   // the shown reading, in mV (0 = no battery)

// Holds every pin in `pins` low (PIN_NONE ones skipped) through deep sleep, so the LED data lines
// can't float into a colour, then sleeps with no wake-up source: only a reset or a power cycle
// starts the board again. Doesn't return.
[[noreturn]] void batterySleepForever(const uint8_t* pins, uint8_t count);

}  // namespace pixeldrift
