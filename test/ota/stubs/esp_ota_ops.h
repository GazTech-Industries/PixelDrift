// Which slot runs and which boots next. A slot passes the ESP-IDF's check (its SHA-256) if it holds
// one of `testGoodImages`.
#pragma once
#include <esp_partition.h>

typedef enum { ESP_OTA_IMG_VALID, ESP_OTA_IMG_PENDING_VERIFY } esp_ota_img_states_t;
struct esp_app_desc_t {
    uint32_t magic_word;
};

inline int testRunning = 0, testBootNext = 0;
inline int testInvalid = -1;   // the slot the bootloader has given up on
inline std::vector<std::vector<uint8_t>> testGoodImages;

inline bool testImagePasses(int slot) {
    for (const auto& image : testGoodImages) {
        if (memcmp(image.data(), testFlash[slot].data(), image.size()) == 0) return true;
    }
    return false;
}

inline const esp_partition_t* esp_ota_get_running_partition() { return &testSlots[testRunning]; }
inline const esp_partition_t* esp_ota_get_next_update_partition(const esp_partition_t*) { return &testSlots[1 - testRunning]; }
inline const esp_partition_t* esp_ota_get_last_invalid_partition() { return testInvalid < 0 ? nullptr : &testSlots[testInvalid]; }
inline esp_err_t esp_ota_get_state_partition(const esp_partition_t*, esp_ota_img_states_t* s) {
    *s = ESP_OTA_IMG_VALID;
    return ESP_OK;
}
inline esp_err_t esp_ota_get_partition_description(const esp_partition_t* p, esp_app_desc_t* d) {
    esp_partition_read(p, 32, d, sizeof *d);
    return d->magic_word == 0xABCD5432 ? ESP_OK : ESP_FAIL;
}
inline esp_err_t esp_ota_set_boot_partition(const esp_partition_t* p) {
    if (!testImagePasses(int(p - testSlots))) return ESP_FAIL;
    testBootNext = int(p - testSlots);
    return ESP_OK;
}
inline esp_err_t esp_ota_mark_app_valid_cancel_rollback() { return ESP_OK; }
