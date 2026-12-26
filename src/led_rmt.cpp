// PixelDrift's own RMT LED driver for the ESP32-S3. See led_rmt.h for what it does and why.
//
// It drives the RMT registers directly instead of using ESP-IDF's rmt_tx driver, because that
// driver's interrupt isn't cache-safe in Arduino's build, it re-sends old data on a late refill,
// and it can't share the RMT's memory the way we want. So nothing else may use the RMT while
// this driver is running: main.cpp uses either this driver or FastLED's, never both.
//
// Everything the interrupt touches is in IRAM (code) or internal RAM (data), and it uses no
// switch statements (jump tables live in flash), no 64-bit maths and no library calls except
// esp_rom_gpio_connect_out_signal(), which is in ROM.
#include "led_rmt.h"

#if PD_LED_RMT   // led_rmt.h

#include "esp_attr.h"
#include "esp_cpu.h"
#include "esp_heap_caps.h"
#include "esp_intr_alloc.h"
#include "esp_rom_gpio.h"
#include "freertos/FreeRTOS.h"
#include "soc/gpio_sig_map.h"
#include "soc/interrupts.h"
#include "soc/reg_base.h"
#include "soc/rmt_struct.h"
#include "soc/soc.h"
#include "soc/system_reg.h"

namespace pixeldrift {

namespace {

constexpr uint8_t  MAX_STRIPS     = 8;
constexpr uint8_t  NUM_SLOTS      = 2;
constexpr uint8_t  NO_STRIP       = 0xFF;
constexpr uint8_t  NO_PIN         = 0xFF;
constexpr uint16_t WORDS_PER_BLOCK = 48;     // RMT memory block size on the S3, in 32-bit symbols
constexpr uint32_t START_BITS     = 2;       // allowance for the hardware starting a little after startAt, in bits
constexpr uint32_t STUCK_MS       = 100;     // a strip that hasn't finished by then resets the driver
constexpr uint32_t RMT_TICK_HZ    = 80000000; // RMT clock: APB, 80 MHz, divider 1 (12.5 ns per tick)

// The RMT's memory: 8 blocks of 48 words, transmit channels 0-3 then receive channels 4-7
// (ESP-IDF's linker script puts RMTMEM at DR_REG_RMT_BASE + 0x800 on the S3)
volatile uint32_t* const RMT_RAM = reinterpret_cast<volatile uint32_t*>(DR_REG_RMT_BASE + 0x800);

// Interrupt status bits for transmit channel ch (as in ESP-IDF's rmt_ll.h for the S3). Macros, so
// the interrupt never calls an out-of-line copy in flash.
#define evDone(ch)  (1u << (ch))
#define evError(ch) (1u << ((ch) + 4))
#define evThres(ch) (1u << ((ch) + 8))
#define evAll(ch)   (evDone(ch) | evError(ch) | evThres(ch))

enum : uint8_t { STRIP_IDLE, STRIP_QUEUED, STRIP_SENDING };

struct Strip {
    uint8_t*  data;
    uint16_t  ledCount;
    uint8_t   bytesPerLed;
    uint8_t   pin;
    uint32_t  bit0, bit1;        // the RMT symbol for a 0 bit and a 1 bit
    uint32_t  cyclesPerBit;      // CPU cycles one bit takes on the wire
    uint32_t  resetCycles;       // the low time between frames, in CPU cycles
    uint32_t  sendBytes;         // bytes in the frame being sent
    volatile uint8_t  state;
    volatile uint32_t doneAt;    // CPU cycle count when its last frame ended (interrupt core)
};

// A transmit channel and the memory it owns
struct Slot {
    uint8_t   ch;                // RMT transmit channel
    uint8_t   blocks;            // memory blocks it uses (its own and the ones after it)
    uint16_t  words;             // = blocks x 48 symbols
    uint16_t  lim;               // threshold interrupt every lim symbols sent
    volatile uint32_t* mem;
    uint8_t   strip;             // the strip it's sending, or NO_STRIP
    uint8_t   pin;               // the GPIO its output is routed to, or NO_PIN
    uint16_t  wpos;              // next word to write in its memory (it holds an end marker until then)
    bool      ended;             // every LED is written, so the end marker is the real one
    bool      timed;             // startAt was taken on the interrupt's core
    uint32_t  byteIdx;           // next byte of the strip to write
    uint32_t  written;           // symbols written this frame
    uint32_t  sentLow;           // symbols surely sent
    uint32_t  counted;           // the same, from the threshold interrupts alone: lim for each
    uint32_t  startAt;           // CPU cycle count at the start
};

Strip strips[MAX_STRIPS];
uint8_t stripCount = 0;

// Channel 0 takes blocks 0-2 (144 symbols), channel 3 takes blocks 3-7 (240 symbols: the S3
// lets a transmit channel borrow the receive channels' memory). Channels 1 and 2 can't be used
// then, which is how RMT4 limited the number of strips sent at once.
Slot slots[NUM_SLOTS] = {
    {0, 3, 3 * WORDS_PER_BLOCK, 24, nullptr, NO_STRIP, NO_PIN, 0, false, false, 0, 0, 0, 0, 0},
    {3, 5, 5 * WORDS_PER_BLOCK, 48, nullptr, NO_STRIP, NO_PIN, 0, false, false, 0, 0, 0, 0, 0},
};

// Strips waiting for a free slot, oldest first
uint8_t queue[MAX_STRIPS];
uint8_t queueHead = 0, queueCount = 0;

portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
intr_handle_t irq = nullptr;
bool begun = false;
uint32_t cpuMhz = 240;

struct Counters {
    volatile uint32_t frames, cut, stale, errors, stuck;
    volatile uint32_t minSlackCycles;
    uint8_t irqLevel, irqCore;
} counters = {0, 0, 0, 0, 0, UINT32_MAX, 0, 0};

inline uint32_t IRAM_ATTR cycles() { return esp_cpu_get_cycle_count(); }

// ---- Channel registers: always written as whole 32-bit words (the S3's peripheral registers
// don't take byte writes, which a bitfield write can turn into) ----

inline void IRAM_ATTR chResetPointer(uint8_t ch) {
    rmt_chnconf0_reg_t c;
    c.val = RMT.chnconf0[ch].val;
    c.tx_start_chn = 0;
    c.conf_update_chn = 0;
    c.mem_rd_rst_chn = 1;
    c.apb_mem_rst_chn = 1;
    RMT.chnconf0[ch].val = c.val;
    c.mem_rd_rst_chn = 0;
    c.apb_mem_rst_chn = 0;
    RMT.chnconf0[ch].val = c.val;
}

inline void IRAM_ATTR chStart(uint8_t ch) {
    rmt_chnconf0_reg_t c;
    c.val = RMT.chnconf0[ch].val;
    c.conf_update_chn = 1;
    RMT.chnconf0[ch].val = c.val;
    c.val = RMT.chnconf0[ch].val;
    c.tx_start_chn = 1;
    RMT.chnconf0[ch].val = c.val;
}

inline void IRAM_ATTR chStop(uint8_t ch) {
    rmt_chnconf0_reg_t c;
    c.val = RMT.chnconf0[ch].val;
    c.tx_start_chn = 0;
    c.tx_stop_chn = 1;
    RMT.chnconf0[ch].val = c.val;
    c.val = RMT.chnconf0[ch].val;
    c.conf_update_chn = 1;
    RMT.chnconf0[ch].val = c.val;
}

inline void IRAM_ATTR intEnable(uint32_t mask)  { RMT.int_ena.val = RMT.int_ena.val | mask; }
inline void IRAM_ATTR intDisable(uint32_t mask) { RMT.int_ena.val = RMT.int_ena.val & ~mask; }
inline void IRAM_ATTR intClear(uint32_t mask)   { RMT.int_clr.val = mask; }

// ---- Filling a slot's memory ----

// One byte, most significant bit first, at the slot's write position (wrapping round). The word at
// `hold` is skipped: fillSlot() writes that one last.
inline void IRAM_ATTR putByte(Slot& s, const Strip& st, uint8_t v, uint16_t hold) {
    volatile uint32_t* const mem = s.mem;
    const uint16_t n = s.words;
    uint16_t w = s.wpos;
    for (uint8_t m = 0x80; m != 0; m >>= 1) {
        if (w != hold) mem[w] = (v & m) ? st.bit1 : st.bit0;
        if (++w == n) w = 0;
    }
    s.wpos = w;
}

// Writes as many whole LEDs as fit in the memory the hardware has surely finished with, then an end
// marker (a symbol with zero length, which stops the channel and raises its done interrupt). So the
// data always has an end marker after it: if the next refill is late, the hardware stops there, on a
// whole LED, instead of running on into old data. The marker from the last fill is where these LEDs
// start, and it's replaced last, once everything after it is in place.
void IRAM_ATTR fillSlot(Slot& s, const Strip& st) {
    uint32_t room = s.words - 1u - (s.written - s.sentLow);   // one word is kept for the end marker
    const uint32_t ledBits = uint32_t(st.bytesPerLed) * 8u;
    if (s.byteIdx < st.sendBytes && room >= ledBits) {
        const uint16_t start = s.wpos;
        const uint32_t first = (st.data[s.byteIdx] & 0x80) ? st.bit1 : st.bit0;
        while (s.byteIdx < st.sendBytes && room >= ledBits) {
            for (uint8_t b = 0; b < st.bytesPerLed; b++) {
                putByte(s, st, st.data[s.byteIdx++], start);
            }
            s.written += ledBits;
            room -= ledBits;
        }
        s.mem[s.wpos] = 0;
        s.mem[start] = first;
    }
    if (s.byteIdx >= st.sendBytes && !s.ended) {
        s.ended = true;
        intDisable(evThres(s.ch));
    }
}

// Starts strip `id` on slot s. Called with the lock held, from the task or the interrupt.
void IRAM_ATTR startOnSlot(Slot& s, uint8_t id, bool onIrqCore) {
    Strip& st = strips[id];
    const uint8_t ch = s.ch;
    // Route the channel to the strip's pin. The pin it had goes back to its GPIO output, which
    // is held low. If the other slot had this pin, it's this slot's now.
    if (s.pin != st.pin) {
        if (s.pin != NO_PIN) {
            esp_rom_gpio_connect_out_signal(s.pin, SIG_GPIO_OUT_IDX, false, false);
        }
        for (uint8_t i = 0; i < NUM_SLOTS; i++) {
            if (slots[i].pin == st.pin) slots[i].pin = NO_PIN;
        }
        esp_rom_gpio_connect_out_signal(st.pin, RMT_SIG_OUT0_IDX + ch, false, false);
        s.pin = st.pin;
    }
    chResetPointer(ch);
    s.strip = id;
    s.wpos = 0;
    s.byteIdx = 0;
    s.written = 0;
    s.sentLow = 0;
    s.counted = 0;
    s.ended = false;
    s.timed = onIrqCore;
    fillSlot(s, st);
    intClear(evAll(ch));
    intEnable(s.ended ? (evDone(ch) | evError(ch)) : evAll(ch));
    st.state = STRIP_SENDING;
    s.startAt = cycles();
    chStart(ch);
}

// The slot's strip has finished (or was stopped): mark it done and start the next one waiting
void IRAM_ATTR finishSlot(Slot& s, uint32_t now) {
    Strip& st = strips[s.strip];
    st.doneAt = now;
    st.state = STRIP_IDLE;
    counters.frames = counters.frames + 1;
    s.strip = NO_STRIP;
    intDisable(evAll(s.ch));
    if (queueCount > 0) {
        const uint8_t next = queue[queueHead];
        if (++queueHead == MAX_STRIPS) queueHead = 0;
        queueCount--;
        startOnSlot(s, next, true);
    }
}

// Stops a channel now (the hardware ran past the data, or an error). A stop doesn't wait for the
// end marker; any done interrupt it raises is cleared before the slot is used again.
void IRAM_ATTR stopSlot(Slot& s) {
    chStop(s.ch);
    for (uint8_t i = 0; i < 8; i++) {
        (void)RMT.chnstatus[s.ch].val;   // a few register reads (~1 us) for the stop to land
    }
    intClear(evAll(s.ch));
}

void IRAM_ATTR rmtIsr(void*) {
    const uint32_t status = RMT.int_st.val;
    intClear(status);
    const uint32_t now = cycles();
    portENTER_CRITICAL_ISR(&lock);
    for (uint8_t i = 0; i < NUM_SLOTS; i++) {
        Slot& s = slots[i];
        const uint8_t ch = s.ch;
        if ((status & evAll(ch)) == 0 || s.strip == NO_STRIP) continue;
        Strip& st = strips[s.strip];

        if (status & evError(ch)) {
            counters.errors = counters.errors + 1;
            stopSlot(s);
            finishSlot(s, now);
            continue;
        }

        if (status & evDone(ch)) {
            // Stopped at the end marker. If there were LEDs still to write, the refill was too late:
            // the LEDs not sent keep last frame's colours.
            if (!s.ended) counters.cut = counters.cut + 1;
            finishSlot(s, now);
            continue;
        }

        if ((status & evThres(ch)) && !s.ended) {
            // Symbols sent: at least lim per threshold interrupt. If this one was held up, several
            // thresholds went by and only one counts, so the clock says how far it really is.
            s.counted += s.lim;
            if (s.counted > s.sentLow) s.sentLow = s.counted;
            uint32_t slack;   // how long until the hardware reaches the end marker
            if (s.timed) {
                const uint32_t elapsed = now - s.startAt;
                const uint32_t endAt = s.written * st.cyclesPerBit;
                slack = elapsed < endAt ? endAt - elapsed : 0;
                if (elapsed > endAt + s.words * st.cyclesPerBit) {
                    // It should have stopped long ago, so it missed the marker and is going round
                    // its memory. Stop it now. (Not expected: the marker is always there.)
                    counters.stale = counters.stale + 1;
                    stopSlot(s);
                    finishSlot(s, now);
                    continue;
                }
                uint32_t sent = elapsed / st.cyclesPerBit;
                sent = sent > START_BITS ? sent - START_BITS : 0;
                if (sent > s.sentLow) s.sentLow = sent;
            } else {
                slack = s.written > s.sentLow ? (s.written - s.sentLow) * st.cyclesPerBit : 0;
            }
            if (s.sentLow > s.written) s.sentLow = s.written;
            if (slack < counters.minSlackCycles) counters.minSlackCycles = slack;
            fillSlot(s, st);
        }
    }
    portEXIT_CRITICAL_ISR(&lock);
}

uint32_t nsToTicks(uint32_t ns) { return (ns * (RMT_TICK_HZ / 1000000u) + 500u) / 1000u; }

// Puts the driver back to a clean state after a strip got stuck
void recover() {
    const uint32_t now = cycles();
    portENTER_CRITICAL(&lock);
    for (uint8_t i = 0; i < NUM_SLOTS; i++) {
        stopSlot(slots[i]);
        intDisable(evAll(slots[i].ch));
        slots[i].strip = NO_STRIP;
    }
    queueCount = 0;
    queueHead = 0;
    for (uint8_t i = 0; i < stripCount; i++) {
        strips[i].state = STRIP_IDLE;
        strips[i].doneAt = now;
    }
    counters.stuck = counters.stuck + 1;
    portEXIT_CRITICAL(&lock);
}

}  // namespace

bool ledRmtAvailable() { return true; }

bool ledRmtBegin(Print& log) {
    if (begun) return true;
    cpuMhz = getCpuFrequencyMhz();

    // Clock the RMT and reset it. Nothing else in this firmware uses the RMT.
    REG_SET_BIT(SYSTEM_PERIP_CLK_EN0_REG, SYSTEM_RMT_CLK_EN);
    REG_SET_BIT(SYSTEM_PERIP_RST_EN0_REG, SYSTEM_RMT_RST);
    REG_CLR_BIT(SYSTEM_PERIP_RST_EN0_REG, SYSTEM_RMT_RST);

    // Group clock: APB (80 MHz), divider 1; memory powered and written directly (not as a FIFO)
    rmt_sys_conf_reg_t sys;
    sys.val = RMT.sys_conf.val;
    sys.clk_en = 1;
    sys.mem_clk_force_on = 1;
    sys.mem_force_pd = 0;
    sys.mem_force_pu = 0;
    sys.apb_fifo_mask = 1;
    sys.sclk_sel = 1;
    sys.sclk_div_num = 0;
    sys.sclk_div_a = 0;
    sys.sclk_div_b = 0;
    sys.sclk_active = 1;
    RMT.sys_conf.val = sys.val;
    RMT.int_ena.val = 0;
    RMT.int_clr.val = 0xFFFFFFFF;

    for (uint8_t i = 0; i < NUM_SLOTS; i++) {
        Slot& s = slots[i];
        s.mem = RMT_RAM + uint32_t(s.ch) * WORDS_PER_BLOCK;
        rmt_chnconf0_reg_t c;
        c.val = RMT.chnconf0[s.ch].val;
        c.tx_start_chn = 0;
        c.tx_stop_chn = 0;
        c.conf_update_chn = 0;
        c.div_cnt_chn = 1;
        c.mem_size_chn = s.blocks;
        c.tx_conti_mode_chn = 0;
        c.mem_tx_wrap_en_chn = 1;      // the memory is a ring the interrupt keeps topping up
        c.idle_out_lv_chn = 0;         // the line sits low between frames
        c.idle_out_en_chn = 1;
        c.carrier_en_chn = 0;
        c.dma_access_en_chn = 0;
        RMT.chnconf0[s.ch].val = c.val;
        c.conf_update_chn = 1;
        RMT.chnconf0[s.ch].val = c.val;
        rmt_chn_tx_lim_reg_t l;
        l.val = RMT.chn_tx_lim[s.ch].val;
        l.tx_lim_chn = s.lim;
        l.tx_loop_cnt_en_chn = 0;
        l.loop_stop_en_chn = 0;
        RMT.chn_tx_lim[s.ch].val = l.val;
        RMT.ref_cnt_rst.val = RMT.ref_cnt_rst.val | (1u << s.ch);   // restart its clock divider
        chResetPointer(s.ch);
    }

    // One interrupt for the whole RMT, cache-safe, at the highest level C code can use (3).
    // It's allocated on this core (setup() runs on Arduino's loop core).
    const int levels[] = {ESP_INTR_FLAG_LEVEL3, ESP_INTR_FLAG_LEVEL2, ESP_INTR_FLAG_LEVEL1};
    const uint8_t levelNumbers[] = {3, 2, 1};
    esp_err_t err = ESP_FAIL;
    for (uint8_t i = 0; i < 3 && err != ESP_OK; i++) {
        err = esp_intr_alloc(ETS_RMT_INTR_SOURCE, ESP_INTR_FLAG_IRAM | levels[i], rmtIsr, nullptr, &irq);
        if (err == ESP_OK) counters.irqLevel = levelNumbers[i];
    }
    if (err != ESP_OK) {
        log.printf("[leds] PixelDrift RMT driver: couldn't get an interrupt (%d)\n", int(err));
        return false;
    }
    counters.irqCore = uint8_t(xPortGetCoreID());
    begun = true;
    log.printf("[leds] PixelDrift RMT driver: 2 channels (%u and %u symbols), interrupt level %u on core %u\n",
               slots[0].words, slots[1].words, counters.irqLevel, counters.irqCore);
    return true;
}

int ledRmtAddStrip(uint8_t pin, uint16_t ledCount, uint8_t bytesPerLed,
                   uint16_t t1Ns, uint16_t t2Ns, uint16_t t3Ns, uint16_t resetUs) {
    if (!begun || stripCount >= MAX_STRIPS || ledCount == 0 || (bytesPerLed != 3 && bytesPerLed != 4)) return -1;
    // Internal RAM, so the interrupt can read it while the flash (and PSRAM) cache is off
    uint8_t* data = static_cast<uint8_t*>(heap_caps_calloc(uint32_t(ledCount) * bytesPerLed, 1,
                                                            MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    if (data == nullptr) return -1;
    const uint32_t hi0 = nsToTicks(t1Ns), lo0 = nsToTicks(uint32_t(t2Ns) + t3Ns);
    const uint32_t hi1 = nsToTicks(uint32_t(t1Ns) + t2Ns), lo1 = nsToTicks(t3Ns);
    Strip& st = strips[stripCount];
    st.data = data;
    st.ledCount = ledCount;
    st.bytesPerLed = bytesPerLed;
    st.pin = pin;
    // RMT symbol: bits 0-14 first duration, bit 15 first level, bits 16-30 second duration, bit 31 second level
    st.bit0 = (hi0 & 0x7FFF) | (1u << 15) | ((lo0 & 0x7FFF) << 16);
    st.bit1 = (hi1 & 0x7FFF) | (1u << 15) | ((lo1 & 0x7FFF) << 16);
    const uint32_t ticksPerBit = hi0 + lo0;   // the same for a 1 (FastLED's timings are built that way)
    st.cyclesPerBit = (ticksPerBit * cpuMhz + 40u) / 80u;
    st.resetCycles = uint32_t(resetUs) * cpuMhz;
    st.sendBytes = 0;
    st.state = STRIP_IDLE;
    st.doneAt = cycles() - st.resetCycles;
    // The pin sits low as a GPIO output until the strip is first sent (and between uses of a slot)
    pinMode(pin, OUTPUT);
    digitalWrite(pin, LOW);
    return stripCount++;
}

uint16_t ledRmtLedCount(int strip) {
    return (strip >= 0 && strip < stripCount) ? strips[strip].ledCount : 0;
}

uint8_t ledRmtBytesPerLed(int strip) {
    return (strip >= 0 && strip < stripCount) ? strips[strip].bytesPerLed : 0;
}

uint8_t* ledRmtFrame(int strip) {
    if (strip < 0 || strip >= stripCount) return nullptr;
    Strip& st = strips[strip];
    const uint32_t startMs = millis();
    while (st.state != STRIP_IDLE) {
        if (millis() - startMs > STUCK_MS) {
            recover();
            break;
        }
    }
    // Its reset time (the line low between frames). doneAt was taken on the interrupt's core;
    // from another core the cycle counts don't match, so wait the whole time.
    if (uint8_t(xPortGetCoreID()) == counters.irqCore) {
        while (cycles() - st.doneAt < st.resetCycles) {}
    } else {
        delayMicroseconds(st.resetCycles / cpuMhz);
    }
    return st.data;
}

void ledRmtSend(int strip, uint16_t leds) {
    if (strip < 0 || strip >= stripCount) return;
    Strip& st = strips[strip];
    if (leds > st.ledCount) leds = st.ledCount;
    if (leds == 0 || st.state != STRIP_IDLE) return;
    st.sendBytes = uint32_t(leds) * st.bytesPerLed;
    const bool onIrqCore = uint8_t(xPortGetCoreID()) == counters.irqCore;
    portENTER_CRITICAL(&lock);
    // A free slot: the one already on this pin if there is one, else the one with more memory
    Slot* pick = nullptr;
    for (uint8_t i = 0; i < NUM_SLOTS; i++) {
        Slot& s = slots[i];
        if (s.strip != NO_STRIP) continue;
        if (pick == nullptr || s.pin == st.pin || (pick->pin != st.pin && s.words > pick->words)) pick = &s;
    }
    if (pick != nullptr) {
        startOnSlot(*pick, uint8_t(strip), onIrqCore);
    } else {
        uint8_t tail = queueHead + queueCount;
        if (tail >= MAX_STRIPS) tail -= MAX_STRIPS;
        queue[tail] = uint8_t(strip);
        queueCount++;
        st.state = STRIP_QUEUED;
    }
    portEXIT_CRITICAL(&lock);
}

void ledRmtStats(LedRmtStats& out, bool resetMinSlack) {
    out.frames = counters.frames;
    out.cut = counters.cut;
    out.stale = counters.stale;
    out.errors = counters.errors;
    out.stuck = counters.stuck;
    const uint32_t slack = counters.minSlackCycles;
    out.minSlackUs = slack == UINT32_MAX ? 0xFFFF : (slack / cpuMhz > 0xFFFE ? 0xFFFE : slack / cpuMhz);
    out.irqLevel = counters.irqLevel;
    out.irqCore = counters.irqCore;
    if (resetMinSlack) counters.minSlackCycles = UINT32_MAX;
}

}  // namespace pixeldrift

#else  // not an ESP32-S3 with ESP-IDF 5: FastLED's driver only

namespace pixeldrift {
bool ledRmtAvailable() { return false; }
bool ledRmtBegin(Print&) { return false; }
int ledRmtAddStrip(uint8_t, uint16_t, uint8_t, uint16_t, uint16_t, uint16_t, uint16_t) { return -1; }
uint16_t ledRmtLedCount(int) { return 0; }
uint8_t ledRmtBytesPerLed(int) { return 0; }
uint8_t* ledRmtFrame(int) { return nullptr; }
void ledRmtSend(int, uint16_t) {}
void ledRmtStats(LedRmtStats& out, bool) { out = LedRmtStats{0, 0, 0, 0, 0, 0xFFFF, 0, 0}; }
}  // namespace pixeldrift

#endif
