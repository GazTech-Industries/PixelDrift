#pragma once
// Stand-ins for the decoder libraries: the test hands over frames and pulses itself
#include "Arduino.h"

namespace gti {
template <class Data>
class TestSerialRx {
public:
    TestSerialRx(HardwareSerial*, int8_t, int8_t) {}
    void Begin() {}
    void feed(const Data& d) { d_ = d; fresh_ = true; }
    bool Read() { const bool f = fresh_; fresh_ = false; return f; }
    Data data() const { return d_; }
    uint32_t bad_frames() const { return 0; }
private:
    Data d_{};
    bool fresh_ = false;
};
struct SbusData {
    static constexpr int8_t NUM_CH = 16;
    bool lost_frame, failsafe, ch17, ch18;
    uint16_t ch[NUM_CH];
};
struct SslData {
    static constexpr int8_t NUM_CH = 4;
    uint16_t ch[NUM_CH];
};
struct IbusData {
    static constexpr int8_t NUM_CH = 18;
    uint16_t ch[NUM_CH];
};
using SbusRx = TestSerialRx<SbusData>;
using SslRx = TestSerialRx<SslData>;
using IbusRx = TestSerialRx<IbusData>;

struct PwmData { uint16_t us; uint32_t count; };
class PwmRx {
public:
    bool Begin(const uint8_t*, uint8_t) { return true; }
    void pulse(uint8_t input, uint16_t us) { d_[input].us = us; d_[input].count++; }
    PwmData data(uint8_t input) const { return d_[input]; }
    const char* method() const { return "test"; }
private:
    PwmData d_[8] = {};
};
}  // namespace gti
