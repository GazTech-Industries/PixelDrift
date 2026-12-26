#!/usr/bin/env python3
"""PC tests for the Wi-Fi firmware update code (src/ota.cpp). Not part of the firmware build.

    python3 test/ota/run.py

Needs g++ on Linux. ota.cpp is built as it is, with stand-ins for the flash, the boot selection and
the Arduino Update library (stubs/), so the tests can upload firmware, damage it and "restart".
"""
import glob
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
OUT = os.path.join(ROOT, ".pio", "ota_test")


def main():
    os.makedirs(OUT, exist_ok=True)
    failed = 0
    for t in sorted(glob.glob(os.path.join(HERE, "test_*.cpp"))):
        exe = os.path.join(OUT, os.path.basename(t)[:-4])
        # The two-task test looks for memory shared without a lock, the others for bad memory use
        check = "thread" if t.endswith("_tasks.cpp") else "address,undefined"
        subprocess.run(["g++", "-std=gnu++17", "-g", "-O1", "-w", "-pthread", "-fsanitize=" + check,
                        "-I" + os.path.join(HERE, "stubs"), "-I" + os.path.join(ROOT, "src"),
                        t, os.path.join(ROOT, "src", "ota.cpp"), "-o", exe], check=True)
        print("==", os.path.basename(t), flush=True)
        failed += subprocess.run([exe]).returncode != 0
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
