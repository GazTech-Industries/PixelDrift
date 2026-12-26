// Firmware updates over Wi-Fi (OTA), from the settings page's Setup screen.
//
// The flash has two app slots (app0 and app1 in partitions_4MB_ota.csv). An update is written
// into the slot that isn't running while the car keeps going, then checked: the ESP-IDF checks
// the image (its chip and its SHA-256), and we check that it's PixelDrift firmware for this
// board (FIRMWARE_TAG in main.cpp). Only then does the board switch to the new slot and reboot.
// A failed or cancelled upload leaves the running firmware as it is.
//
// If the framework's bootloader has rollback turned on (CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE),
// new firmware also has to prove itself: it's marked good once it has run for OTA_GOOD_AFTER_MS.
// If it resets before then (a crash at boot), the bootloader goes back to the old slot.
// The page can also switch back to the other slot by hand ("Go back to <version>").
//
// The upload functions run on the web server's task, the rest on the main loop (which also calls
// otaAbort() when Wi-Fi goes off, so ota.cpp keeps the two apart with a lock).

#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>

namespace pixeldrift {

// Call once from setup(): logs which slot is running, and whether the last update rolled back.
void otaBegin(Print& log);
// Call every loop(): marks new firmware as good once it has run for a while (see above).
void otaLoop();
// What GET /api/update sends: the running and previous versions, the largest file that fits,
// and whether going back is possible.
// Also how the last update or "go back" went ("last": {result, from, to}), worked out at boot:
// updated / wentBack (the car started the firmware it switched to), rolledBack (it didn't start
// and the bootloader went back) or notStarted (the car came back on the old firmware anyway).
void otaDescribe(JsonObject out);
// A random number picked at each boot (never 0), so the page can tell the car has restarted
uint32_t otaBootId();

// An upload, in order: otaStart() with the file size, otaWrite() for each piece, then
// otaFinish(), which checks it and sets it to boot next. Each returns false with the reason in
// `error` (in words, for the page) and leaves the running firmware alone. otaAbort() stops one.
bool otaStart(size_t size, String& error);
bool otaWrite(const uint8_t* data, size_t len, size_t index, String& error);
bool otaFinish(String& error);
void otaAbort();
bool otaBusy();                 // an upload has started and not finished
const char* otaNewVersion();    // the version found in the upload so far ("" if none yet)

// The other slot holds firmware for this board that can boot, so otaRollBack() would work
bool otaCanGoBack();
// Set the other slot to boot next, if it holds working firmware. The caller reboots.
bool otaRollBack();

}  // namespace pixeldrift
