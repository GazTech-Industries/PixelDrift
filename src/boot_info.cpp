// Why the car last started, and the throttle and steering centre kept across restarts (see boot_info.h)

#include "boot_info.h"

#include <Preferences.h>

namespace pixeldrift {

namespace {

const char* NVS_NAMESPACE = "pdboot";
const uint16_t NEUTRAL_SAVE_STEP = 2;   // a smaller change isn't worth a flash write

esp_reset_reason_t reason = ESP_RST_UNKNOWN;
uint32_t unexpectedCount = 0;
esp_reset_reason_t lastUnexpected = ESP_RST_UNKNOWN;

void neutralKey(char* key, uint8_t protocol, uint8_t which) {
    key[0] = 'n';
    key[1] = char('0' + protocol % 10);
    key[2] = which == 0 ? 's' : 't';
    key[3] = '\0';
}

}  // namespace

void bootInfoBegin(Print& log) {
    reason = esp_reset_reason();
    Preferences p;
    if (p.begin(NVS_NAMESPACE, false)) {
        unexpectedCount = p.getUInt("unexp", 0);
        lastUnexpected = esp_reset_reason_t(p.getUChar("unexpWhy", ESP_RST_UNKNOWN));
        if (bootWasUnexpected()) {
            unexpectedCount++;
            lastUnexpected = reason;
            p.putUInt("unexp", unexpectedCount);
            p.putUChar("unexpWhy", uint8_t(reason));
        }
        p.end();
    }
    if (bootWasUnexpected()) {
        log.printf("[boot] restarted on its own (%s): unexpected restart number %u\n",
                   resetReasonName(reason), unsigned(unexpectedCount));
    } else {
        log.printf("[boot] started by: %s\n", resetReasonName(reason));
    }
}

esp_reset_reason_t bootReason() {
    return reason;
}

bool bootWasUnexpected() {
    switch (reason) {
    case ESP_RST_PANIC:
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:
    case ESP_RST_BROWNOUT:
    case ESP_RST_PWR_GLITCH:
    case ESP_RST_CPU_LOCKUP:
        return true;
    default:
        return false;
    }
}

const char* resetReasonName(esp_reset_reason_t r) {
    switch (r) {
    case ESP_RST_POWERON:    return "power-up";
    case ESP_RST_EXT:        return "reset pin";
    case ESP_RST_SW:         return "restart asked for";
    case ESP_RST_PANIC:      return "crash";
    case ESP_RST_INT_WDT:    return "interrupt watchdog";
    case ESP_RST_TASK_WDT:   return "task watchdog";
    case ESP_RST_WDT:        return "watchdog";
    case ESP_RST_DEEPSLEEP:  return "wake from sleep";
    case ESP_RST_BROWNOUT:   return "brownout";
    case ESP_RST_SDIO:       return "SDIO";
    case ESP_RST_USB:        return "USB";
    case ESP_RST_JTAG:       return "JTAG";
    case ESP_RST_EFUSE:      return "eFuse error";
    case ESP_RST_PWR_GLITCH: return "power glitch";
    case ESP_RST_CPU_LOCKUP: return "CPU lock-up";
    default:                 return "unknown";
    }
}

uint32_t unexpectedRestarts() {
    return unexpectedCount;
}

esp_reset_reason_t lastUnexpectedReason() {
    return lastUnexpected;
}

void clearUnexpectedRestarts() {
    unexpectedCount = 0;
    lastUnexpected = ESP_RST_UNKNOWN;
    Preferences p;
    if (!p.begin(NVS_NAMESPACE, false)) return;
    p.remove("unexp");
    p.remove("unexpWhy");
    p.end();
}

bool neutralLoad(uint8_t protocol, uint8_t which, uint16_t& value) {
    char key[4];
    neutralKey(key, protocol, which);
    Preferences p;
    if (!p.begin(NVS_NAMESPACE, true)) return false;   // read-only fails until something is saved
    const uint16_t v = p.getUShort(key, 0);
    p.end();
    if (v == 0) return false;
    value = v;
    return true;
}

void neutralSave(uint8_t protocol, uint8_t which, uint16_t value) {
    if (value == 0) return;
    uint16_t old = 0;
    if (neutralLoad(protocol, which, old) && abs(int(old) - int(value)) <= NEUTRAL_SAVE_STEP) return;
    char key[4];
    neutralKey(key, protocol, which);
    Preferences p;
    if (!p.begin(NVS_NAMESPACE, false)) return;
    p.putUShort(key, value);
    p.end();
}

}  // namespace pixeldrift
