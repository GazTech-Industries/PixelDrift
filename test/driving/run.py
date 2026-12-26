#!/usr/bin/env python3
"""PC tests for the driving logic in src/main.cpp: from the receiver's readings to the colour of every
lamp, and the LED power switch. Not part of the firmware build.

    python3 test/driving/run.py                 every test_*.cpp here
    python3 test/driving/run.py test_name.cpp   just that one

Needs g++. Built on test/receiver (its run.py, receiver.h and stand-ins): the lamp code is cut out of
main.cpp the same way, and fastled.h here stands in for the bits of FastLED it uses.
"""
import glob
import importlib.util
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
RECEIVER = os.path.join(os.path.dirname(HERE), "receiver")

spec = importlib.util.spec_from_file_location("receiver_run", os.path.join(RECEIVER, "run.py"))
receiver = importlib.util.module_from_spec(spec)
spec.loader.exec_module(receiver)

# The lamp code: from the line starting with the first text, up to the second
LAMP_PARTS = [
    ("// What each lamp does (the type column", "enum CarStates{"),
    ("// True if one of the lamps on the strip is a status LED", "// Which position a multi-position switch is in"),
    ("// Called every loop, after initRunningMode()", "// #####"),
]


def main():
    out = receiver.OUT = os.path.join(receiver.ROOT, ".pio", "driving_test")
    os.makedirs(out, exist_ok=True)
    code = os.path.join(out, "receiver_code.inc")
    parts = receiver.PARTS
    receiver.PARTS = LAMP_PARTS
    receiver.cut_out_receiver()
    os.replace(code, os.path.join(out, "lamp_code.inc"))
    receiver.PARTS = parts
    receiver.cut_out_receiver()
    json = receiver.json_dir()
    tests = [os.path.join(HERE, t) for t in sys.argv[1:]] or sorted(glob.glob(os.path.join(HERE, "test_*.cpp")))
    failed = 0
    for t in tests:
        exe = os.path.join(out, os.path.basename(t)[:-4])
        subprocess.run(["g++", "-std=gnu++17", "-O1", "-DESP32", "-DCONFIG_IDF_TARGET_ESP32S3",
                        "-I" + os.path.join(RECEIVER, "stubs"), "-I" + RECEIVER, "-I" + HERE, "-I" + out,
                        "-idirafter", os.path.join(receiver.ROOT, "src"), "-idirafter", json, t, "-o", exe], check=True)
        print("==", os.path.basename(t), flush=True)
        failed += subprocess.run([exe]).returncode != 0
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
