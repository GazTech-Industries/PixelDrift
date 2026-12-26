// The two app slots, in memory.
#pragma once
#include <stdint.h>
#include <string.h>
#include <vector>

typedef int esp_err_t;
constexpr esp_err_t ESP_OK = 0, ESP_FAIL = -1;

struct esp_partition_t {
    uint32_t address;
    uint32_t size;
    const char* label;
};

constexpr uint32_t TEST_SLOT_BYTES = 0x1C0000;
inline esp_partition_t testSlots[2] = {{0x10000, TEST_SLOT_BYTES, "app0"}, {0x1D0000, TEST_SLOT_BYTES, "app1"}};
inline std::vector<uint8_t> testFlash[2] = {std::vector<uint8_t>(TEST_SLOT_BYTES, 0xFF),
                                            std::vector<uint8_t>(TEST_SLOT_BYTES, 0xFF)};

inline esp_err_t esp_partition_read(const esp_partition_t* p, size_t at, void* out, size_t len) {
    if (at + len > p->size) return ESP_FAIL;
    memcpy(out, &testFlash[p - testSlots][at], len);
    return ESP_OK;
}
inline esp_err_t esp_partition_erase_range(const esp_partition_t* p, size_t at, size_t len) {
    if (at % 4096 || len % 4096 || at + len > p->size) return ESP_FAIL;
    memset(&testFlash[p - testSlots][at], 0xFF, len);
    return ESP_OK;
}
