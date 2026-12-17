#!/usr/bin/env python3
"""Send firmware.bin to a car over Wi-Fi, from a laptop joined to the car's Wi-Fi.

It does what Setup > Firmware > Install does on the settings page: the same checks on the file,
then POST /api/update. The car checks the file again, writes it to its other firmware slot and
reboots into it. Settings and profiles are kept.

Use it for cars on 1.0.0 to 1.4.0, whose settings page refuses every file with "That file isn't
PixelDrift firmware." (the page's own check was broken; the car's check is fine). Once a car is on
1.4.1 or later, the page works again.

    python tools/ota_upload.py firmware/esp32s3_supermini/pixeldrift-esp32s3_supermini-v1.4.1.bin
    python tools/ota_upload.py firmware.bin --host 192.168.4.1

Only the standard library, so it runs with the Python that PlatformIO installs.
"""
import argparse
import http.client
import json
import re
import sys

TAG = re.compile(rb"PDFW1:([A-Za-z0-9_.\-]+);([A-Za-z0-9_.\-]+);")
FACTORY_TABLE_AT = 0x8000


def ask(host, method, path, body=None, timeout=10):
    conn = http.client.HTTPConnection(host, timeout=timeout)
    headers = {"Content-Type": "application/octet-stream"} if body is not None else {}
    conn.request(method, path, body=body, headers=headers)
    res = conn.getresponse()
    text = res.read().decode("utf-8", "replace")
    try:
        return res.status, json.loads(text)
    except ValueError:
        return res.status, {"error": text.strip() or "HTTP %d" % res.status}


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("file", help="firmware.bin (the app, not firmware-factory.bin)")
    ap.add_argument("--host", default="192.168.4.1", help="the car's address (default 192.168.4.1)")
    args = ap.parse_args()

    data = open(args.file, "rb").read()
    if not data or data[0] != 0xE9:
        sys.exit("That isn't an ESP32 firmware file. Pick firmware.bin from the build download.")
    if data[FACTORY_TABLE_AT:FACTORY_TABLE_AT + 2] == b"\xAA\x50":
        sys.exit("That's firmware-factory.bin, for flashing over USB. Pick firmware.bin from the same download.")
    tag = TAG.search(data)
    if not tag:
        sys.exit("That file isn't PixelDrift firmware (no PDFW1 tag).")
    board, version = tag.group(1).decode(), tag.group(2).decode()

    try:
        status, car = ask(args.host, "GET", "/api/update")
    except OSError as e:
        sys.exit("Can't reach the car at %s (%s). Join its Wi-Fi first." % (args.host, e))
    if status != 200:
        sys.exit("The car answered %d to GET /api/update: %s" % (status, car.get("error")))
    if car.get("busy"):
        sys.exit("The car is already taking an update. Try again in a minute.")
    if board != car.get("board"):
        sys.exit("That firmware is for %s, and this car is %s. Pick the download named after %s."
                 % (board, car.get("board"), car.get("board")))
    if car.get("maxBytes") and len(data) > car["maxBytes"]:
        sys.exit("That file is too big for this board (%d KB, room for %d KB)."
                 % (len(data) // 1024, car["maxBytes"] // 1024))

    print("Car: %s, firmware %s. Sending %s %s (%d KB), about a minute..."
          % (car.get("board"), car.get("version"), board, version, len(data) // 1024))
    try:
        status, r = ask(args.host, "POST", "/api/update", body=data, timeout=300)
    except OSError as e:
        sys.exit("The upload stopped (%s). The car keeps the firmware it had." % e)
    if status == 200 and r.get("ok"):
        print("Firmware %s installed. The car is restarting: rejoin its Wi-Fi in a few seconds."
              % r.get("version", version))
    else:
        sys.exit("Not updated, the car kept its firmware: %s" % r.get("error", "HTTP %d" % status))


if __name__ == "__main__":
    main()
