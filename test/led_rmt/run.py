#!/usr/bin/env python3
"""Tests the LED driver (src/led_rmt.cpp) on a PC against a simulated ESP32-S3 RMT.

Needs g++. Run: python3 test/led_rmt/run.py [path to another led_rmt.cpp to test instead]
"""
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
SRC = HERE.parents[1] / "src"

# name, % of interrupts held up, by up to this many us, may frames be cut short
CASES = [
    ("Interrupts on time", 0, 0, 0),
    ("All held up a little (up to 45 us)", 100, 45, 0),
    ("A third held up to 60 us", 33, 60, 0),
    ("A few held up to 90 us", 3, 90, 0),
    ("A few held up to 400 us (past the buffer)", 5, 400, 1),
    ("A few held up to 2 ms", 2, 2000, 1),
]


def main():
    driver = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else SRC / "led_rmt.cpp"
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / "test_led_rmt"
        subprocess.run(["g++", "-std=gnu++17", "-O2", "-Wall", "-DCONFIG_IDF_TARGET_ESP32S3",
                        "-I", HERE / "stubs", "-I", SRC, HERE / "test_led_rmt.cpp", driver, "-o", exe], check=True)
        failed = 0
        for name, percent, us, cuts in CASES:
            for seed in (1, 2):
                args = [f"{name}, run {seed}", percent, us, cuts, seed]
                failed += subprocess.run([exe, *map(str, args)]).returncode != 0
    print(f"{failed} of {len(CASES) * 2} runs failed" if failed else "All passed")
    return failed != 0


if __name__ == "__main__":
    sys.exit(main())
