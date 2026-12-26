#!/usr/bin/env python3
"""PC tests for the receiver code in src/main.cpp and src/config.cpp. Not part of the firmware build.

    python3 test/receiver/run.py                 every test_*.cpp here
    python3 test/receiver/run.py test_name.cpp   just that one

Needs g++. The receiver code is cut out of main.cpp as it is and built with stand-ins for the Arduino
core and the decoder libraries (stubs/), so the tests feed it frames and pulses and move its clock.
ArduinoJson comes from .pio/libdeps, or is downloaded there once.
"""
import glob
import os
import subprocess
import sys
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
OUT = os.path.join(ROOT, ".pio", "receiver_test")
JSON_URL = "https://github.com/bblanchon/ArduinoJson/releases/download/v7.4.2/ArduinoJson-v7.4.2.h"

# The parts of main.cpp under test: from the line starting with the first text, up to the second
PARTS = [
    ("// Channel layout. A serial receiver sends", "// What each lamp does (the type column"),
    ("enum CarStates{", "// NEW FUNCTIONS BELOW THIS MARKER"),
    ("// Which position a multi-position switch is in", "// Called every loop, after initRunningMode()"),
]


def cut_out_receiver():
    with open(os.path.join(ROOT, "src", "main.cpp"), encoding="utf-8") as f:
        text = f.read()
    out = []
    for start, end in PARTS:
        a = text.find("\n" + start)
        b = text.find("\n" + end, a)
        if a < 0 or b < 0:
            sys.exit(f"main.cpp has changed: can't find {start!r} .. {end!r} (see PARTS)")
        out.append(f'#line {text.count(chr(10), 0, a) + 2} "src/main.cpp"\n' + text[a + 1:b + 1])
    with open(os.path.join(OUT, "receiver_code.inc"), "w", encoding="utf-8") as f:
        f.write("\n".join(out))


def json_dir():
    for d in glob.glob(os.path.join(ROOT, ".pio", "libdeps", "*", "ArduinoJson", "src")):
        return d
    path = os.path.join(OUT, "ArduinoJson.h")
    if not os.path.exists(path):
        urllib.request.urlretrieve(JSON_URL, path)
    return OUT


def main():
    os.makedirs(OUT, exist_ok=True)
    cut_out_receiver()
    json = json_dir()
    tests = [os.path.join(HERE, t) for t in sys.argv[1:]] or sorted(glob.glob(os.path.join(HERE, "test_*.cpp")))
    failed = 0
    for t in tests:
        exe = os.path.join(OUT, os.path.basename(t)[:-4])
        subprocess.run(["g++", "-std=gnu++17", "-O1", "-DESP32", "-DCONFIG_IDF_TARGET_ESP32S3",
                        "-I" + os.path.join(HERE, "stubs"), "-I" + HERE, "-I" + OUT,
                        "-idirafter", os.path.join(ROOT, "src"), "-idirafter", json, t, "-o", exe], check=True)
        print("==", os.path.basename(t), flush=True)
        failed += subprocess.run([exe]).returncode != 0
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
