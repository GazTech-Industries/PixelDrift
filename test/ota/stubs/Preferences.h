// NVS, kept in memory. It survives the tests' "restarts" and USB flashing, as on the board.
#pragma once
#include <Arduino.h>
#include <map>

inline std::map<std::string, std::string> testNvs;

struct Preferences {
    bool begin(const char*, bool) { return true; }
    void end() {}
    void putString(const char* k, const char* v) { testNvs[k] = v; }
    String getString(const char* k, const char* d) { return testNvs.count(k) ? String(testNvs[k]) : String(d); }
    void putUChar(const char* k, uint8_t v) { testNvs[k] = std::string(1, char(v)); }
    uint8_t getUChar(const char* k, uint8_t d) { return testNvs.count(k) ? uint8_t(testNvs[k][0]) : d; }
    void remove(const char* k) { testNvs.erase(k); }
};
