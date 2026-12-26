// Runs the real src/led_rmt.cpp against a simulated ESP32-S3 RMT, with interrupts that are held up for
// a random time, and checks every frame that comes out of every pin. Run it with run.py.
//
// The simulated transmitter does what the S3's does: it reads one symbol after another from its
// memory, a few ahead of the one it's sending, round and round, until it reads an end marker. It
// raises the threshold interrupt every tx_lim symbols and the done interrupt when it stops. Time is
// counted in CPU cycles and only moves when the driver reads the clock or touches a register.
#include <algorithm>
#include <cstdio>
#include <deque>
#include <random>
#include <vector>

#include "Arduino.h"
#include "esp_intr_alloc.h"
#include "led_rmt.h"
#include "soc/rmt_struct.h"

typedef std::vector<uint32_t> Symbols;

constexpr uint64_t NONE = ~0ull;
constexpr uint32_t CYCLES_PER_US = 240;
constexpr size_t PREFETCH = 4;               // symbols the transmitter reads ahead

volatile uint32_t simRam[8 * 48];
SimRmt RMT = {{{{0}}, {{1}}, {{2}}, {{3}}}, {{{4}}, {{5}}, {{6}}, {{7}}}, {{{8}}, {{9}}, {{10}}, {{11}}},
              {{SIM_INT_ST}}, {{SIM_INT_ENA}}, {{SIM_INT_CLR}}, {{SIM_OTHER}}, {{SIM_OTHER}}};

static std::mt19937 rng;
static uint32_t below(uint32_t n) { return n ? rng() % n : 0; }

static uint64_t now = 0;
static int failures = 0;
static void check(bool ok, const char* what) {
    if (ok) return;
    if (failures++ < 10) fprintf(stderr, "    FAILED at %llu us: %s\n", (unsigned long long)(now / CYCLES_PER_US), what);
}

// ---- The interrupt line ----
static uint32_t intRaw = 0, intEna = 0;
static bool masked = false, inIsr = false;
static void (*isr)(void*) = nullptr;
static uint64_t isrAt = NONE;                // when the pending interrupt gets to run
static uint32_t latePercent = 0, lateMaxUs = 0;

static void raise(uint32_t bit, uint64_t at) {
    const bool wasPending = (intRaw & intEna) != 0;
    intRaw |= bit;
    if (wasPending || (intRaw & intEna) == 0 || isrAt != NONE) return;
    isrAt = at + 240 + below(480);           // 1 to 3 us, plus the hold-up being tested
    if (below(100) < latePercent) isrAt += below(lateMaxUs * CYCLES_PER_US);
}

// ---- The transmitters and the pins ----
struct Channel {
    bool running = false;
    int pin = -1;
    uint32_t words = 48, lim = 24, readAt = 0, sent = 0, conf = 0;
    uint64_t next = 0;                       // when the symbol on the wire ends
    bool sending = false;
    std::deque<uint32_t> ahead;
} ch[4];
struct Pin {
    Symbols now;
    std::vector<Symbols> frames;
    uint64_t lastEnd = NONE, minGap = NONE;
} pins[64];

static void finish(int c, uint64_t at) {
    Pin& p = pins[ch[c].pin];
    p.frames.push_back(p.now);
    p.now.clear();
    p.lastEnd = at;
    ch[c].running = false;
    raise(1u << c, at);
}

static void step(int c) {
    Channel& h = ch[c];
    const uint64_t at = h.next;
    if (h.sending && ++h.sent % h.lim == 0) raise(1u << (c + 8), at);
    h.sending = false;
    while (h.ahead.size() < PREFETCH) {
        h.ahead.push_back(uint32_t(simRam[c * 48 + h.readAt]));
        h.readAt = (h.readAt + 1) % h.words;
    }
    const uint32_t w = h.ahead.front();
    h.ahead.pop_front();
    if ((w & 0x7FFF) == 0) { finish(c, at); return; }
    pins[h.pin].now.push_back(w);
    h.sending = true;
    h.next = at + 3ull * ((w & 0x7FFF) + ((w >> 16) & 0x7FFF));   // 80 MHz ticks -> 240 MHz cycles
}

static void runHardware(uint64_t to) {
    for (;;) {
        int c = -1;
        for (int i = 0; i < 4; i++) {
            if (ch[i].running && ch[i].next <= to && (c < 0 || ch[i].next < ch[c].next)) c = i;
        }
        if (c < 0) break;
        step(c);
    }
    now = to;
}

static void pass(uint32_t cycles) {
    uint64_t end = now + cycles;
    while (now < end) {
        runHardware(std::min(end, now + 30));
        if (inIsr || masked || isrAt == NONE || now < isrAt) continue;
        isrAt = NONE;
        if ((intRaw & intEna) == 0) continue;
        const uint64_t began = now;
        inIsr = true;
        isr(nullptr);
        inIsr = false;
        end += now - began;
        if (intRaw & intEna) isrAt = now + 100;
    }
}

SimReg::operator uint32_t() const {
    pass(20);
    if (id < SIM_TX_LIM) return ch[id].conf;
    if (id < SIM_STATUS) return ch[id - SIM_TX_LIM].lim;
    if (id == SIM_INT_ST) return intRaw & intEna;
    if (id == SIM_INT_ENA) return intEna;
    return 0;
}

const SimReg& SimReg::operator=(uint32_t v) const {
    pass(12);
    if (id < SIM_TX_LIM) {
        Channel& h = ch[id];
        rmt_chnconf0_reg_t c;
        c.val = v;
        h.words = c.mem_size_chn * 48;
        if (c.mem_rd_rst_chn) { h.readAt = 0; h.sent = 0; h.ahead.clear(); }
        if (c.conf_update_chn && c.tx_stop_chn) {
            c.tx_stop_chn = 0;
            if (h.running) finish(id, now);
        }
        if (c.tx_start_chn) {
            check(!h.running && h.pin >= 0, "a channel was started while running, or with no pin");
            Pin& p = pins[h.pin];
            if (p.lastEnd != NONE) p.minGap = std::min(p.minGap, now - p.lastEnd);
            h.running = true;
            h.sending = false;
            h.next = now + 30;
        }
        c.tx_start_chn = c.mem_rd_rst_chn = c.apb_mem_rst_chn = c.conf_update_chn = 0;
        h.conf = c.val;
    } else if (id < SIM_STATUS) {
        ch[id - SIM_TX_LIM].lim = v & 0x1FF;
    } else if (id == SIM_INT_ENA) {
        intEna = v;
        if ((intRaw & intEna) && isrAt == NONE) isrAt = now + 100;
    } else if (id == SIM_INT_CLR) {
        intRaw &= ~v;
    }
    return *this;
}

// ---- What led_rmt.cpp calls ----
uint32_t esp_cpu_get_cycle_count() {
    const uint32_t count = uint32_t(now + 0xFFF00000u);   // so the 32-bit counter wraps early in the test
    pass(inIsr ? 60 + below(240) : 10);                   // in the interrupt: up to ~1 us before it acts on it
    return count;
}
uint32_t millis() { pass(120); return uint32_t(now / (CYCLES_PER_US * 1000)); }
void delayMicroseconds(uint32_t us) { pass(us * CYCLES_PER_US); }
void simLock() { masked = true; }
void simUnlock() { masked = false; pass(5); }
esp_err_t esp_intr_alloc(int, int, void (*handler)(void*), void*, intr_handle_t*) { isr = handler; return ESP_OK; }
void esp_rom_gpio_connect_out_signal(uint32_t pin, uint32_t signal, bool, bool) {
    for (Channel& h : ch) {
        if (h.pin != int(pin)) continue;
        check(!h.running, "a pin was taken from a channel that is still sending");
        h.pin = -1;
    }
    if (signal != 256) ch[signal - 81].pin = int(pin);
}

// ---- The test ----
struct Strip {
    int id, leds, bytes;
    uint32_t bit[2];
    std::vector<Symbols> want;
};

int main(int argc, char** argv) {
    if (argc < 6) return 2;
    const char* name = argv[1];
    latePercent = atoi(argv[2]);
    lateMaxUs = atoi(argv[3]);
    const bool cutsAllowed = atoi(argv[4]) != 0;
    rng.seed(atoi(argv[5]));

    // The car's outputs at their longest (RGBW lamps, RGB lamps, underglow, spectator bar) and the
    // board's own LED, with the five chip timings main.cpp uses
    const uint16_t timing[5][3] = {{300, 600, 300}, {250, 625, 375}, {250, 350, 650}, {500, 700, 1300}, {375, 1000, 375}};
    const int leds[5] = {64, 64, 60, 20, 1};
    Print log;
    pixeldrift::ledRmtBegin(log);
    std::vector<Strip> strips;
    for (int i = 0; i < 5; i++) {
        const uint16_t* t = timing[i == 4 ? 1 : (i + rng() % 5) % 5];
        Strip s;
        s.leds = leds[i];
        s.bytes = i == 0 ? 4 : 3;
        s.id = pixeldrift::ledRmtAddStrip(2 + i, s.leds, s.bytes, t[0], t[1], t[2], 300);
        auto ticks = [](uint32_t ns) { return (ns * 80 + 500) / 1000; };
        s.bit[0] = ticks(t[0]) | 0x8000 | ticks(t[1] + t[2]) << 16;
        s.bit[1] = ticks(t[0] + t[1]) | 0x8000 | ticks(t[2]) << 16;
        strips.push_back(s);
    }

    for (int frame = 0; frame < 150; frame++) {
        for (Strip& s : strips) {
            uint8_t* out = pixeldrift::ledRmtFrame(s.id);
            Symbols want;
            for (int i = 0; i < s.leds * s.bytes; i++) {
                out[i] = uint8_t(rng());
                for (int m = 0x80; m; m >>= 1) want.push_back(s.bit[(out[i] & m) != 0]);
            }
            s.want.push_back(want);
            pass(s.leds * 200);                  // working out the colours
            pixeldrift::ledRmtSend(s.id, s.leds);
        }
        pass(below(2000 * CYCLES_PER_US));       // the rest of the loop
    }
    for (Strip& s : strips) pixeldrift::ledRmtFrame(s.id);

    int whole = 0, cut = 0, wrong = 0;
    for (size_t i = 0; i < strips.size(); i++) {
        const Strip& s = strips[i];
        const Pin& p = pins[2 + i];
        check(p.frames.size() == s.want.size(), "a strip got too many or too few frames");
        check(p.minGap >= 300 * CYCLES_PER_US, "the line wasn't low for 300 us between two frames");
        for (size_t f = 0; f < std::min(p.frames.size(), s.want.size()); f++) {
            const Symbols &got = p.frames[f], &want = s.want[f];
            if (got == want) whole++;
            else if (got.size() < want.size() && got.size() % (s.bytes * 8) == 0 &&
                     std::equal(got.begin(), got.end(), want.begin())) cut++;
            else wrong++;
        }
    }
    pixeldrift::LedRmtStats stats;
    pixeldrift::ledRmtStats(stats);
    check(wrong == 0, "wrong colours reached a strip");
    check(cutsAllowed || cut == 0, "a frame was cut short, with interrupts late by less than the driver allows for");
    check(int(stats.cut) >= cut - 1 && int(stats.cut) <= cut + 1, "the 'cut' counter is wrong");
    check(stats.stale == 0 && stats.errors == 0 && stats.stuck == 0, "the driver counted glitches, errors or resets");
    printf("%-44s %4d frames: %4d whole, %3d cut between LEDs, %3d with wrong colours  %s\n", name,
           whole + cut + wrong, whole, cut, wrong, failures ? "FAILED" : "ok");
    return failures != 0;
}
