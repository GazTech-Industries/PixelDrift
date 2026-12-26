#pragma once
// No file system: config.cpp then runs on the build defaults
#include "Arduino.h"

class File : public Print {
public:
    operator bool() const { return false; }
    int read() { return -1; }
    size_t readBytes(char*, size_t) { return 0; }
    size_t size() { return 0; }
    void close() {}
};
struct TestFS {
    bool begin(bool) { return false; }
    bool exists(const char*) { return false; }
    File open(const char*, const char*) { return File(); }
    bool remove(const char*) { return false; }
    bool rename(const char*, const char*) { return false; }
};
static TestFS LittleFS;
