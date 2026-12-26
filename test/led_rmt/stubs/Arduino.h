// Just enough Arduino for led_rmt.cpp. Time is the simulation's (test_led_rmt.cpp).
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#define OUTPUT 3
#define LOW 0
struct Print { template <class... A> void printf(const char*, A...) {} };
uint32_t millis();
void delayMicroseconds(uint32_t us);
inline void pinMode(int, int) {}
inline void digitalWrite(int, int) {}
inline uint32_t getCpuFrequencyMhz() { return 240; }
