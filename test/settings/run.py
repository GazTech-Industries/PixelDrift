#!/usr/bin/env python3
"""PC test for saving and loading the settings and profiles (src/config.cpp). Not part of the firmware build.

    python3 test/settings/run.py

Needs g++. config.cpp is built as it is, with stand-ins for the Arduino core and LittleFS (stubs/) that can
run out of memory or space, or lose power part-way through a save. ArduinoJson comes from .pio/libdeps, or
is downloaded once.
"""
import glob
import os
import subprocess
import sys
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
OUT = os.path.join(ROOT, ".pio", "settings_test")
JSON_URL = "https://github.com/bblanchon/ArduinoJson/releases/download/v7.4.2/ArduinoJson-v7.4.2.h"


def json_dir():
    for d in glob.glob(os.path.join(ROOT, ".pio", "libdeps", "*", "ArduinoJson", "src")):
        return d
    path = os.path.join(OUT, "ArduinoJson.h")
    if not os.path.exists(path):
        urllib.request.urlretrieve(JSON_URL, path)
    return OUT


def main():
    os.makedirs(OUT, exist_ok=True)
    exe = os.path.join(OUT, "test_settings")
    subprocess.run(["g++", "-std=gnu++17", "-O1", "-Wall", "-I" + os.path.join(HERE, "stubs"),
                    "-I" + os.path.join(ROOT, "src"), "-I" + json_dir(),
                    os.path.join(HERE, "test_settings.cpp"), "-o", exe], check=True)
    sys.exit(subprocess.run([exe]).returncode)


if __name__ == "__main__":
    main()
