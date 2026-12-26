#pragma once
// Why the car last started, and the throttle and steering centre kept across restarts.
//
// A car that restarts on its own while it's driving (a brownout when the battery sags under load,
// a crash, a watchdog) used to measure its throttle and steering centre again from the first frames
// after the restart, with the driver's thumb still on the throttle. 20 % throttle then read as the
// centre for the rest of the run: brake lights at rest, idle lights at 20 % throttle. With Wi-Fi
// already off by then, nothing showed that the car had restarted.
//
// So:
//   - the last trusted centre for each receiver type is saved in NVS (only when it moves), and a
//     restart that wasn't a power-up or a restart the page asked for keeps it, without measuring
//   - restarts like that are counted in NVS, with the last one's reason, so the Setup page can show
//     them after the run (Wi-Fi comes back at the next power-up)

#include <Arduino.h>
#include <esp_system.h>

namespace pixeldrift {

// Reads why the chip started, counts it if it was unexpected, and logs it. Call early in setup().
void bootInfoBegin(Print& log);

// Why the chip started this time, as ESP-IDF says
esp_reset_reason_t bootReason();

// True if the chip restarted on its own: a brownout, power glitch, crash or watchdog. False for a
// power-up, a deep-sleep wake, a restart the firmware asked for (page reboot, Drive, update), USB or JTAG.
bool bootWasUnexpected();

// A short name for a reset reason: "power-up", "brownout", "crash", "watchdog", ...
const char* resetReasonName(esp_reset_reason_t r);

// Unexpected restarts counted since the count was last cleared, and the last one's reason
uint32_t unexpectedRestarts();
esp_reset_reason_t lastUnexpectedReason();
void clearUnexpectedRestarts();

// The throttle or steering centre saved for a receiver type (config.h RC_PROTO_*), in that
// receiver's units. which = 0 steering, 1 throttle. Returns false if none is saved.
bool neutralLoad(uint8_t protocol, uint8_t which, uint16_t& value);
// Saves it, if it differs from the saved one by more than a couple of counts (to spare the flash)
void neutralSave(uint8_t protocol, uint8_t which, uint16_t value);

}  // namespace pixeldrift
