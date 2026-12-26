#pragma once
// Just enough of the Arduino core to build config.cpp and main.cpp's receiver code on a PC
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#define PROGMEM
#define RX 44
#define TX 43

extern uint32_t testMillis;   // the test's clock
inline uint32_t millis() { return testMillis; }
inline void delay(uint32_t ms) { testMillis += ms; }

inline long map(long x, long inMin, long inMax, long outMin, long outMax) {
    return (x - inMin) * (outMax - outMin) / (inMax - inMin) + outMin;
}

#ifndef __APPLE__
inline size_t testStrlcpy(char* dst, const char* src, size_t size) {
    const size_t n = strlen(src);
    if (size) {
        const size_t c = n < size - 1 ? n : size - 1;
        memcpy(dst, src, c);
        dst[c] = '\0';
    }
    return n;
}
#define strlcpy testStrlcpy
#endif

class Print {   // keeps the log, so a test can print it
public:
    std::string text;
    virtual ~Print() {}
    virtual size_t write(uint8_t c) { text += char(c); return 1; }
    virtual size_t write(const uint8_t* b, size_t n) { text.append(reinterpret_cast<const char*>(b), n); return n; }
    size_t print(const char* s) { text += s; return strlen(s); }
    size_t print(int v) { return print(std::to_string(v).c_str()); }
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
};

typedef int hardwareSerial_error_t;
class HardwareSerial : public Print {
public:
    void onReceiveError(void (*)(hardwareSerial_error_t)) {}
};
extern HardwareSerial Serial;
