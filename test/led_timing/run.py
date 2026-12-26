#!/usr/bin/env python3
"""Checks the bit timing each LED chip is sent (main.cpp) against the chip's datasheet.

Needs g++. Run: python3 test/led_timing/run.py [path to another main.cpp to test instead]
"""
import re
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = Path(__file__).resolve().parents[2] / "src"

# Datasheet limits in ns, (min, max): 0 bit high, 0 bit low, 1 bit high, 1 bit low.
# Then the shortest whole bit and the shortest reset (us).
DATASHEETS = {
    # https://community.robotshop.com/forum/uploads/default/original/3X/0/5/0570524c7ed0aa173c085e78ea6af4f6f14df4cd.pdf
    "APA104": ((200, 500), (1210, 1510), (1210, 1510), (200, 500), 0, 24),
    # https://www.superlightingled.com/PDF/SPEC/WS2814A-Datasheet.pdf
    "WS2814": ((220, 380), (580, 1000), (580, 1000), (580, 1000), 1250, 280),
    # https://akizukidenshi.com/goodsaffix/ws2815b.pdf
    "WS2815": ((220, 380), (580, 1600), (580, 1600), (220, 420), 0, 280),
}


def cut(text, start, end):
    m = re.search(re.escape(start) + r".*?" + end, text, re.S)
    assert m, f"{start} not found"
    return m.group(0) + "\n"


def timings(main_cpp):
    """{chip: (0 bit high, 0 bit low, 1 bit high, 1 bit low, reset us)}, from the firmware's own code"""
    config, main = (SRC / "config.h").read_text(encoding="utf-8"), Path(main_cpp).read_text(encoding="utf-8")
    code = ("#include <cstdint>\n#include <cstdio>\nnamespace pixeldrift {\n"
            + cut(config, "enum LedChip : uint8_t {", r"\n};")
            + cut(config, "inline constexpr const char* LED_CHIP_NAMES", r"};")
            + "}\n"
            + cut(main, "enum LedTiming : uint8_t", r"};")
            + cut(main, "static LedTiming ledTimingFor(", r"\n}")
            + cut(main, "struct RmtTiming", r"};")
            + cut(main, "static RmtTiming rmtTimingFor(", r"\n}")
            + """int main() {
    for (int c = 0; c < pixeldrift::NUM_LED_CHIPS; c++) {
        const RmtTiming t = rmtTimingFor(ledTimingFor(c));
        printf("%s %d %d %d %d %d\\n", pixeldrift::LED_CHIP_NAMES[c], t.t1, t.t2 + t.t3, t.t1 + t.t2, t.t3, t.resetUs);
    }
}""")
    with tempfile.TemporaryDirectory() as tmp:
        src, exe = Path(tmp) / "timings.cpp", Path(tmp) / "timings"
        src.write_text(code, encoding="utf-8")
        subprocess.run(["g++", "-std=gnu++17", src, "-o", exe], check=True)
        lines = subprocess.run([exe], check=True, capture_output=True, text=True).stdout.splitlines()
    return {name: tuple(map(int, rest)) for name, *rest in map(str.split, lines)}


def main():
    sent = timings(sys.argv[1] if len(sys.argv) > 1 else SRC / "main.cpp")
    failed = 0
    for chip, (*limits, bit_min, reset_min) in DATASHEETS.items():
        *t, reset = sent[chip]
        wrong = [f"{what} is {ns} ns, datasheet {lo} to {hi}" for what, ns, (lo, hi) in
                 zip(("0 bit high", "0 bit low", "1 bit high", "1 bit low"), t, limits) if not lo <= ns <= hi]
        if min(t[0] + t[1], t[2] + t[3]) < bit_min:
            wrong.append(f"a bit takes {min(t[0] + t[1], t[2] + t[3])} ns, datasheet at least {bit_min}")
        if sum(round(ns / 12.5) for ns in t[:2]) != sum(round(ns / 12.5) for ns in t[2:]):
            wrong.append("a 0 bit and a 1 bit aren't the same length in RMT ticks, which led_rmt.cpp needs")
        if reset < reset_min:
            wrong.append(f"reset is {reset} us, datasheet at least {reset_min}")
        failed += bool(wrong)
        print(f"{chip}: {'; '.join(wrong) or 'within its datasheet'}")
    print(f"{failed} of {len(DATASHEETS)} chips FAILED" if failed else "All passed")
    return failed != 0


if __name__ == "__main__":
    sys.exit(main())
