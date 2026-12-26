// Shared by the tests: made-up firmware files, uploads, restarts and USB flashing.
#pragma once
#include "ota.h"
#include <Preferences.h>
#include <Update.h>
#include <esp_ota_ops.h>

inline std::vector<uint8_t> makeFirmware(const char* tag, uint8_t fill, size_t size = 300000) {
    std::vector<uint8_t> image(size, fill);
    image[0] = 0xE9;
    const uint32_t desc = 0xABCD5432;
    memcpy(&image[32], &desc, sizeof desc);
    memcpy(&image[100007], tag, strlen(tag));   // across no particular boundary, as in a real build
    testGoodImages.push_back(image);
    return image;
}

inline bool upload(const std::vector<uint8_t>& file, String& error) {
    if (!pixeldrift::otaStart(file.size(), error)) return false;
    for (size_t at = 0; at < file.size(); at += 1436) {
        const size_t len = std::min<size_t>(1436, file.size() - at);
        if (!pixeldrift::otaWrite(&file[at], len, at, error)) return false;
    }
    return pixeldrift::otaFinish(error);
}

inline std::string said(const char* key) {
    JsonObject out;
    pixeldrift::otaDescribe(out);
    return out[key].text;
}

inline int failures = 0;
#define CHECK(cond)                                        \
    do {                                                   \
        if (!(cond)) {                                     \
            printf("FAIL line %d: %s\n", __LINE__, #cond); \
            failures++;                                    \
        }                                                  \
    } while (0)
