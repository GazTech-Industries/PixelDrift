#pragma once
// Just enough of the Arduino core to build config.cpp on a PC
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

inline size_t testStrlcpy(char* dst, const char* src, size_t size) {
    const size_t n = strlen(src);
    if (size > 0) {
        const size_t c = n < size - 1 ? n : size - 1;
        memcpy(dst, src, c);
        dst[c] = '\0';
    }
    return n;
}
#define strlcpy testStrlcpy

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
};
inline Print Serial;
