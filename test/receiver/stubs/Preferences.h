#pragma once
// NVS that lives as long as the test does
#include <cstdint>
#include <map>
#include <string>

inline std::map<std::string, uint32_t> testNvs;
class Preferences {
public:
    bool begin(const char*, bool) { return true; }
    void end() {}
    uint32_t getUInt(const char* k, uint32_t d) { return testNvs.count(k) ? testNvs[k] : d; }
    uint16_t getUShort(const char* k, uint16_t d) { return uint16_t(getUInt(k, d)); }
    uint8_t getUChar(const char* k, uint8_t d) { return uint8_t(getUInt(k, d)); }
    void putUInt(const char* k, uint32_t v) { testNvs[k] = v; }
    void putUShort(const char* k, uint16_t v) { testNvs[k] = v; }
    void putUChar(const char* k, uint8_t v) { testNvs[k] = v; }
    void remove(const char* k) { testNvs.erase(k); }
};
