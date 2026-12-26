// Just enough of the Arduino core for src/ota.cpp on a PC.
#pragma once
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <string>

inline uint32_t testMs = 0;
inline uint32_t millis() { return testMs; }

class String {
public:
    String(const char* s = "") : v(s) {}
    String(const std::string& s) : v(s) {}
    explicit String(unsigned n) : v(std::to_string(n)) {}
    explicit String(unsigned long n) : v(std::to_string(n)) {}
    size_t length() const { return v.size(); }
    const char* c_str() const { return v.c_str(); }
    bool operator==(const char* s) const { return v == s; }
    bool operator!=(const char* s) const { return v != s; }
    friend String operator+(const String& a, const String& b) { return String(a.v + b.v); }
private:
    std::string v;
};

struct Print {
    void printf(const char*, ...) {}
    void println(const char*) {}
};

inline size_t testStrlcpy(char* out, const char* in, size_t size) {
    if (size > 0) snprintf(out, size, "%s", in);
    return strlen(in);
}
#define strlcpy testStrlcpy
