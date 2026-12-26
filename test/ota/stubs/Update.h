// The Arduino Update library, in the order the real one works (read from the machine code of the
// 1.20.2 build): it holds back the image's first 16 bytes until end(), writes them, and only then
// has the ESP-IDF check the image. Like the real one it has no lock of its own.
#pragma once
#include <Arduino.h>
#include <esp_ota_ops.h>

#define U_FLASH 0

struct UpdateClass {
    bool begin(size_t size, int) {
        if (total > 0) return false;
        buffer = new uint8_t[4096];
        used = done = 0;
        total = size;
        error = "No Error";
        return true;
    }
    size_t write(uint8_t* data, size_t len) {
        if (total == 0) return 0;
        for (size_t i = 0; i < len; i++) {
            buffer[used++] = data[i];
            if (used == 4096 || done + used == total) flush();
        }
        return len;
    }
    bool end() {
        if (total == 0) return false;
        const int slot = 1 - testRunning;
        memcpy(testFlash[slot].data(), head, sizeof head);
        const bool ok = esp_ota_set_boot_partition(&testSlots[slot]) == ESP_OK;
        reset();
        if (!ok) error = "Could Not Activate The Firmware";
        return ok;
    }
    void abort() {
        reset();
        error = "Aborted";
    }
    bool isRunning() { return total > 0; }
    size_t progress() { return done; }
    const char* errorString() { return error; }

private:
    void flush() {
        uint8_t* slot = testFlash[1 - testRunning].data();
        memset(slot + done, 0xFF, 4096);
        size_t skip = 0;
        if (done == 0) {
            memcpy(head, buffer, sizeof head);
            skip = sizeof head;
        }
        memcpy(slot + done + skip, buffer + skip, used - skip);
        done += used;
        used = 0;
    }
    void reset() {
        delete[] buffer;
        buffer = nullptr;
        total = used = done = 0;
    }
    uint8_t* buffer = nullptr;
    uint8_t head[16];
    size_t total = 0, used = 0, done = 0;
    const char* error = "No Error";
};
inline UpdateClass Update;
