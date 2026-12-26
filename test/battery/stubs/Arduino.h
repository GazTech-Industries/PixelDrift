#pragma once
// Just enough of the Arduino core to build battery.cpp on a PC, with a clock and an ADC the test sets
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

inline uint32_t testMs = 0;                       // what millis() says
inline uint32_t (*testPinMv)() = nullptr;         // what one ADC read at the battery pin gives, in mV
inline uint32_t millis() { return testMs; }
inline void delay(uint32_t ms) { testMs += ms; }
inline uint32_t analogReadMilliVolts(uint8_t) { return testPinMv(); }
inline void pinMode(uint8_t, uint8_t) {}
#define INPUT 1
#define ADC_11db 3
inline void analogSetPinAttenuation(uint8_t, int) {}

class Print {
public:
    std::string text;   // keeps the log
    size_t print(const char* s) { text += s; return strlen(s); }
    size_t println(const char* s = "") { return print(s) + print("\n"); }
    int printf(const char* f, ...) __attribute__((format(printf, 2, 3))) {
        char b[512];
        va_list a;
        va_start(a, f);
        const int n = vsnprintf(b, sizeof b, f, a);
        va_end(a);
        text += b;
        return n;
    }
    void flush() {}
};
