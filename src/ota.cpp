// Firmware updates over Wi-Fi. See ota.h.

#include "ota.h"

#include <atomic>
#include <mutex>
#include <Update.h>
#include <Preferences.h>
#include <sdkconfig.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <esp_random.h>

// "PDFW1:<board>;<version>;", in main.cpp. Every PixelDrift firmware carries one, so an
// upload is checked for it: it must be there (so the car can still be updated afterwards) and
// name this board (so the LED pins and receiver pins match).
extern const char FIRMWARE_TAG[];

#if defined(CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE) || defined(CONFIG_APP_ROLLBACK_ENABLE)
    #define OTA_ROLLBACK 1
    #pragma message("OTA: the bootloader rolls back new firmware that doesn't start")
    // Arduino marks new firmware good as soon as it starts unless this says "later". We mark it
    // good in otaLoop(), once it has run for a while.
    extern "C" bool verifyRollbackLater() { return true; }
#else
    #define OTA_ROLLBACK 0
    #pragma message("OTA: no automatic rollback in this framework's bootloader (going back by hand still works)")
#endif

namespace pixeldrift {

namespace {

constexpr uint32_t OTA_GOOD_AFTER_MS = 5000;   // new firmware that has run this long is kept
constexpr const char* TAG_PREFIX = "PDFW1:";
constexpr size_t TAG_PREFIX_LEN = 6;
constexpr size_t TAG_FIELD_LEN = 24;           // longest board name or version
// firmware-factory.bin has the partition table at 0x8000 (magic AA 50); firmware.bin has app code there
constexpr size_t FACTORY_TABLE_AT = 0x8000;
constexpr const char* NVS_NAMESPACE = "ota";
constexpr uint8_t IMAGE_MAGIC = 0xE9;           // the first byte of every ESP32 app image

Print* logOut = nullptr;
bool   pendingVerify = false;   // this is new firmware that hasn't been marked good yet
std::atomic<bool> busy{false};
// Held while an upload is started, written, finished or stopped. Pieces arrive on the web server's
// task, but the main loop stops an upload when Wi-Fi goes off (Done pressed meanwhile), and the
// Update library has no lock: it would free its buffer while a piece is being copied into it.
std::recursive_mutex updateLock;   // recursive: otaWrite() and otaFinish() call otaAbort()
using UpdateLocked = std::lock_guard<std::recursive_mutex>;
size_t expected = 0;

uint32_t bootId = 0;            // random each boot, so the page can tell the car has restarted

// How the last switch of firmware went, worked out at boot (see otaBegin). Empty if this boot
// didn't follow an update or a "go back".
char lastResult[12] = "";       // "updated", "wentBack", "rolledBack" or "notStarted"
char lastFrom[TAG_FIELD_LEN + 1] = "";
char lastTo[TAG_FIELD_LEN + 1] = "";
bool clearSwitchWhenGood = false;   // keep the "switch" record until this firmware is kept

// The tag of this firmware, read from FIRMWARE_TAG at boot
char runningBoard[TAG_FIELD_LEN + 1] = "";
char runningVersion[TAG_FIELD_LEN + 1] = "";

// Finds "PDFW1:<board>;<version>;" in a stream of pieces (a tag can be split between them).
// The first complete one wins. The page's search string itself ("PDFW1:" and a 0 byte) is
// in every firmware too, and isn't taken for a tag.
struct TagScanner {
    uint8_t matched = 0;           // characters of TAG_PREFIX matched so far
    uint8_t field = 0;             // 0 board, 1 version, while reading the fields
    uint8_t len = 0;
    char    fields[2][TAG_FIELD_LEN + 1] = {};
    bool    found = false;

    void reset() { *this = TagScanner(); }

    void restart() {
        matched = 0;
        field = 0;
        len = 0;
    }

    static bool fieldChar(char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
               c == '_' || c == '-' || c == '.';
    }

    void feed(const uint8_t* data, size_t n) {
        for (size_t i = 0; i < n && !found; i++) {
            const char c = char(data[i]);
            if (matched < TAG_PREFIX_LEN) {
                if (c == TAG_PREFIX[matched]) matched++;
                else matched = c == TAG_PREFIX[0] ? 1 : 0;
                continue;
            }
            if (c == ';' && len > 0) {
                fields[field][len] = '\0';
                if (field == 1) {
                    found = true;
                    return;
                }
                field = 1;
                len = 0;
            } else if (fieldChar(c) && len < TAG_FIELD_LEN) {
                fields[field][len++] = c;
            } else {
                restart();
                if (c == TAG_PREFIX[0]) matched = 1;
            }
        }
    }
};

TagScanner scan;
uint8_t factoryBytes[2] = {0, 0};

// The other app slot: where an upload goes, and what "go back" boots
const esp_partition_t* otherSlot() {
    return esp_ota_get_next_update_partition(nullptr);
}

// The other slot holds firmware that can boot on this board, and the bootloader hasn't given up on
// it. `version` is what its tag says, read from flash: the version saved at the last switch is wrong
// once new firmware has been flashed over USB. "" if it has no tag (firmware before 1.0.0).
bool otherSlotBootable(char (&version)[TAG_FIELD_LEN + 1]) {
    version[0] = '\0';
    const esp_partition_t* other = otherSlot();
    if (other == nullptr) return false;
    uint8_t magic = 0;
    if (esp_partition_read(other, 0, &magic, 1) != ESP_OK || magic != IMAGE_MAGIC) return false;
    esp_app_desc_t desc;
    if (esp_ota_get_partition_description(other, &desc) != ESP_OK) return false;
    const esp_partition_t* failed = esp_ota_get_last_invalid_partition();
    if (failed != nullptr && failed->address == other->address) return false;

    TagScanner tag;   // the tag is in the first 150 KB or so, so this takes a few ms
    uint8_t piece[512];
    for (size_t at = 0; at + sizeof piece <= other->size && !tag.found; at += sizeof piece) {
        if (esp_partition_read(other, at, piece, sizeof piece) != ESP_OK) return false;
        tag.feed(piece, sizeof piece);
    }
    if (!tag.found) return true;
    strlcpy(version, tag.fields[1], sizeof version);
    return strcmp(tag.fields[0], runningBoard) == 0;   // e.g. a SuperMini moved onto the PCB: other LED pins
}

// Remembers, across reboots, the version that was running before the last switch ("prev") and
// the one switched to ("next"), so the page can say how it went and spot a rollback.
// "slot" (the slot switched to) and "kind" ('u' an update, 'b' going back) stay until the next
// boot has worked out how the switch went (see otaBegin).
void rememberSwitch(const char* from, const char* to, const esp_partition_t* slot, char kind) {
    Preferences p;
    if (!p.begin(NVS_NAMESPACE, false)) return;
    p.putString("prev", from);
    p.putString("next", to);
    p.putString("slot", slot ? slot->label : "");
    p.putUChar("kind", uint8_t(kind));
    p.end();
}

void forgetSwitchSlot() {
    Preferences p;
    if (!p.begin(NVS_NAMESPACE, false)) return;
    p.remove("slot");
    p.end();
}

// After a reboot that followed an update or a "go back": did the car start the firmware it
// switched to? Sets lastResult/lastFrom/lastTo for the page.
void checkLastSwitch(const esp_partition_t* running, Print& log) {
    String slot, prev, next;
    uint8_t kind = 'u';
    {
        Preferences p;
        if (!p.begin(NVS_NAMESPACE, true)) return;
        slot = p.getString("slot", "");
        prev = p.getString("prev", "");
        next = p.getString("next", "");
        kind = p.getUChar("kind", 'u');
        p.end();
    }
    if (slot.length() == 0 || running == nullptr) return;   // no switch since the last check

    strlcpy(lastFrom, prev.c_str(), sizeof lastFrom);
    strlcpy(lastTo, next.c_str(), sizeof lastTo);
    if (slot == running->label) {
        strlcpy(lastResult, kind == 'b' ? "wentBack" : "updated", sizeof lastResult);
        // New firmware that still has to prove itself keeps the record until it's kept, so if
        // it crashes in its first seconds the old firmware still finds it and reports it
        if (pendingVerify) {
            clearSwitchWhenGood = true;
            log.printf("[ota] started %s (was %s)\n", lastTo, lastFrom);
            return;
        }
    } else {
        const esp_partition_t* failed = esp_ota_get_last_invalid_partition();
        const bool rolledBack = failed != nullptr && slot == failed->label;
        strlcpy(lastResult, rolledBack ? "rolledBack" : "notStarted", sizeof lastResult);
    }
    log.printf("[ota] last switch to %s: %s\n", lastTo[0] ? lastTo : slot.c_str(), lastResult);
    forgetSwitchSlot();
}

// The version last switched to
String readSwitchedTo() {
    Preferences p;
    if (!p.begin(NVS_NAMESPACE, true)) return "";   // read-only fails until something is saved
    const String next = p.getString("next", "");
    p.end();
    return next;
}

}  // namespace

void otaBegin(Print& log) {
    logOut = &log;
    TagScanner own;
    own.feed(reinterpret_cast<const uint8_t*>(FIRMWARE_TAG), strlen(FIRMWARE_TAG) + 1);
    if (own.found) {
        strlcpy(runningBoard, own.fields[0], sizeof runningBoard);
        strlcpy(runningVersion, own.fields[1], sizeof runningVersion);
    }

    const esp_partition_t* running = esp_ota_get_running_partition();
    log.printf("[ota] running from %s, board %s, version %s\n", running ? running->label : "?", runningBoard,
               runningVersion);
    esp_ota_img_states_t state;
    if (running != nullptr && esp_ota_get_state_partition(running, &state) == ESP_OK &&
        state == ESP_OTA_IMG_PENDING_VERIFY) {
        pendingVerify = true;
        log.printf("[ota] new firmware: kept once it has run for %u s\n", unsigned(OTA_GOOD_AFTER_MS / 1000));
    }
    const esp_partition_t* failed = esp_ota_get_last_invalid_partition();
    if (failed != nullptr) log.printf("[ota] firmware in %s didn't start and was rolled back\n", failed->label);
    bootId = esp_random() | 1;   // never 0, which the page reads as "not known"
    checkLastSwitch(running, log);
}

void otaLoop() {
    if (!pendingVerify || millis() < OTA_GOOD_AFTER_MS) return;
    pendingVerify = false;
#if OTA_ROLLBACK
    const esp_err_t err = esp_ota_mark_app_valid_cancel_rollback();
    if (logOut != nullptr) logOut->println(err == ESP_OK ? "[ota] new firmware kept" : "[ota] couldn't mark the new firmware as good");
#endif
    if (clearSwitchWhenGood) {
        clearSwitchWhenGood = false;
        forgetSwitchSlot();
    }
}

uint32_t otaBootId() {
    return bootId;
}

void otaDescribe(JsonObject out) {
    const esp_partition_t* running = esp_ota_get_running_partition();
    const esp_partition_t* other = otherSlot();
    out["version"] = runningVersion;
    out["board"] = runningBoard;
    out["slot"] = running ? running->label : "";
    out["maxBytes"] = other ? other->size : 0;
    out["autoRollback"] = OTA_ROLLBACK != 0;
    out["busy"] = busy.load();
    out["boot"] = bootId;
    // How the switch before this boot went (an update or "go back"), if there was one
    if (lastResult[0]) {
        JsonObject last = out["last"].to<JsonObject>();
        last["result"] = lastResult;
        last["from"] = lastFrom;
        last["to"] = lastTo;
    }

    const String next = readSwitchedTo();
    char previous[TAG_FIELD_LEN + 1];
    const bool canGoBack = !busy && otherSlotBootable(previous);
    out["canGoBack"] = canGoBack;
    // The version in the other slot, if it says
    if (canGoBack && previous[0] && strcmp(previous, runningVersion) != 0) out["previous"] = previous;
    // An update to `next` that the bootloader rolled back
    const esp_partition_t* failed = esp_ota_get_last_invalid_partition();
    if (failed != nullptr && other != nullptr && failed->address == other->address && next.length() &&
        next != runningVersion) {
        out["failed"] = next;
    }
}

bool otaStart(size_t size, String& error) {
    UpdateLocked l(updateLock);
    if (busy) {
        error = "An update is already being sent";
        return false;
    }
    const esp_partition_t* other = otherSlot();
    if (other == nullptr) {
        error = "This board's flash has no second firmware slot";
        return false;
    }
    if (size == 0) {
        error = "That file is empty";
        return false;
    }
    if (size > other->size) {
        error = "That file is too big for this board (" + String(size / 1024) + " KB, room for " +
                String(other->size / 1024) + " KB)";
        return false;
    }
    if (!Update.begin(size, U_FLASH)) {
        error = String("Couldn't start the update: ") + Update.errorString();
        return false;
    }
    scan.reset();
    factoryBytes[0] = factoryBytes[1] = 0;
    expected = size;
    busy = true;
    if (logOut != nullptr) logOut->printf("[ota] receiving %u bytes into %s\n", unsigned(size), other->label);
    return true;
}

bool otaWrite(const uint8_t* data, size_t len, size_t index, String& error) {
    UpdateLocked l(updateLock);
    if (!busy) {
        error = "The update was stopped";
        return false;
    }
    if (index == 0 && len > 0 && data[0] != IMAGE_MAGIC) {
        otaAbort();
        error = "That isn't an ESP32 firmware file. Pick firmware.bin from the build download.";
        return false;
    }
    // Note the two bytes where firmware-factory.bin keeps its partition table
    for (size_t k = 0; k < 2; k++) {
        if (FACTORY_TABLE_AT + k >= index && FACTORY_TABLE_AT + k < index + len) {
            factoryBytes[k] = data[FACTORY_TABLE_AT + k - index];
        }
    }
    if (index + len > FACTORY_TABLE_AT + 1 && factoryBytes[0] == 0xAA && factoryBytes[1] == 0x50) {
        otaAbort();
        error = "That's firmware-factory.bin, for flashing over USB. Pick firmware.bin from the same download.";
        return false;
    }
    scan.feed(data, len);
    if (Update.write(const_cast<uint8_t*>(data), len) != len) {
        error = String("Couldn't write the update: ") + Update.errorString();
        otaAbort();
        return false;
    }
    return true;
}

bool otaFinish(String& error) {
    UpdateLocked l(updateLock);
    if (!busy) {
        error = "The update was stopped";
        return false;
    }
    if (Update.progress() != expected) {
        error = "Only part of the file arrived (" + String(unsigned(Update.progress())) + " of " +
                String(unsigned(expected)) + " bytes)";
        otaAbort();
        return false;
    }
    if (!scan.found) {
        error = "That file isn't PixelDrift firmware, so the car couldn't be updated from the page again";
        otaAbort();
        return false;
    }
    if (strcmp(scan.fields[0], runningBoard) != 0) {
        error = String("That firmware is for a different board (") + scan.fields[0] + "; this car is " + runningBoard +
                "). Pick the download named after this board.";
        otaAbort();
        return false;
    }
    // Checks the image (chip, length, SHA-256) and sets it to boot next
    if (!Update.end()) {
        error = String("The firmware didn't pass its check: ") + Update.errorString();
        otaAbort();
        // The library writes the image's first bytes before that check, so the slot now looks like
        // working firmware. Clear them, or the page offers to go back to it and nothing happens.
        esp_partition_erase_range(otherSlot(), 0, 4096);
        return false;
    }
    busy = false;
    rememberSwitch(runningVersion, scan.fields[1], otherSlot(), 'u');
    if (logOut != nullptr) logOut->printf("[ota] firmware %s checked and set to boot next\n", scan.fields[1]);
    return true;
}

void otaAbort() {
    UpdateLocked l(updateLock);
    if (Update.isRunning()) Update.abort();
    if (busy && logOut != nullptr) logOut->println("[ota] update stopped, keeping the running firmware");
    busy = false;
}

bool otaBusy() {
    return busy;
}

const char* otaNewVersion() {
    return scan.found ? scan.fields[1] : "";
}

bool otaCanGoBack() {
    char version[TAG_FIELD_LEN + 1];
    return !busy && otherSlotBootable(version);
}

bool otaRollBack() {
    UpdateLocked l(updateLock);
    char version[TAG_FIELD_LEN + 1];
    if (busy || !otherSlotBootable(version)) return false;
    const esp_partition_t* other = otherSlot();
    if (esp_ota_set_boot_partition(other) != ESP_OK) return false;
    rememberSwitch(runningVersion, version, other, 'b');
    if (logOut != nullptr) logOut->println("[ota] going back to the firmware in the other slot");
    return true;
}

}  // namespace pixeldrift
