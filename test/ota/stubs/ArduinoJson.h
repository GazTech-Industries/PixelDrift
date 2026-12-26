// A JsonObject that keeps each value as text: all src/ota.cpp needs.
#pragma once
#include <Arduino.h>
#include <map>
#include <memory>

struct JsonObject {
    struct Value {
        std::string text;
        std::shared_ptr<std::map<std::string, Value>> object;
        void operator=(const char* s) { text = s; }
        void operator=(const String& s) { text = s.c_str(); }
        void operator=(bool b) { text = b ? "true" : "false"; }
        void operator=(uint32_t n) { text = std::to_string(n); }
        template <typename T> T to() {
            object = std::make_shared<std::map<std::string, Value>>();
            return T{object};
        }
    };
    std::shared_ptr<std::map<std::string, Value>> values = std::make_shared<std::map<std::string, Value>>();
    Value& operator[](const char* key) { return (*values)[key]; }
};
