#pragma once
// LittleFS in memory. Like the real one: a file's new contents only replace the old ones when it closes, a
// rename replaces its target in one step, and writes are buffered, so a write that doesn't fit can go
// unnoticed until the file closes (and close() doesn't say).
#include "Arduino.h"
#include <map>
#include <memory>

struct Flash {
    std::map<std::string, std::string> files;
    size_t capacity = 0x60000;
    int changes = 0;        // changes to the flash so far
    int cutAfter = -1;      // the power goes after this many: nothing later reaches the flash
    size_t used() const {
        size_t n = 0;
        for (const auto& f : files) n += f.second.size();
        return n;
    }
    bool powered() { return cutAfter < 0 || changes++ < cutAfter; }
};
inline Flash flash;

class File {
    struct State {
        std::string path, data;
        size_t pos = 0;
        bool writing = false;
    };
    std::shared_ptr<State> s;

public:
    File() {}
    File(const std::string& path, bool writing) : s(new State) {
        s->path = path;
        s->writing = writing;
        if (writing && flash.powered() && flash.files.count(path) == 0) flash.files[path] = "";
        if (!writing) s->data = flash.files[path];
    }
    explicit operator bool() const { return s != nullptr; }
    size_t write(uint8_t c) { return write(&c, 1); }
    size_t write(const uint8_t* b, size_t n) {
        s->data.append(reinterpret_cast<const char*>(b), n);
        return n;   // into the buffer
    }
    int read() { return s->pos < s->data.size() ? uint8_t(s->data[s->pos++]) : -1; }
    size_t readBytes(char* b, size_t n) {
        n = s->data.copy(b, n, s->pos);
        s->pos += n;
        return n;
    }
    size_t size() const { return s->data.size(); }
    void close() {
        if (s && s->writing && flash.used() - flash.files[s->path].size() + s->data.size() <= flash.capacity &&
            flash.powered()) {
            flash.files[s->path] = s->data;
        }
        s.reset();
    }
};

struct TestFS {
    bool begin(bool) { return true; }
    bool exists(const char* path) { return flash.files.count(path) > 0; }
    File open(const char* path, const char* mode) {
        if (mode[0] == 'r' && !exists(path)) return File();
        return File(path, mode[0] == 'w');
    }
    bool remove(const char* path) {
        if (!exists(path)) return false;
        if (flash.powered()) flash.files.erase(path);
        return true;
    }
    bool rename(const char* from, const char* to) {
        if (!exists(from)) return false;
        if (flash.powered()) {
            flash.files[to] = flash.files[from];
            flash.files.erase(from);
        }
        return true;
    }
};
inline TestFS LittleFS;
