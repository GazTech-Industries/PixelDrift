#!/usr/bin/env python3
"""Browser test of the settings and welcome pages (ui/). Not part of the firmware build.

    python3 test/pages/run.py [words from a check's name]

Opens the pages at phone size in Chrome or Chromium, against a stand-in for the car that keeps the settings it's
sent. Uses Playwright for Python (downloaded once if it isn't installed) and the Chrome that's already on the PC,
or the browser CHROME points at. car.json is the settings and GET /api/board a SuperMini starts with.
"""
import copy
import http.server
import importlib
import json
import os
import subprocess
import sys
import threading

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
OUT = os.path.join(ROOT, ".pio", "pages_test")
PAGES = {"/": "welcome.html", "/settings": "index.html"}

sys.path.append(OUT)   # where it's downloaded to
try:
    from playwright.sync_api import sync_playwright
except ImportError:
    subprocess.run([sys.executable, "-m", "pip", "install", "-q", "--target", OUT, "playwright"], check=True)
    importlib.invalidate_caches()
    from playwright.sync_api import sync_playwright

with open(os.path.join(HERE, "car.json"), encoding="utf-8") as f:
    CAR = json.load(f)


def merge(into, new):
    for k, v in new.items():
        if isinstance(v, dict) and isinstance(into.get(k), dict):
            merge(into[k], v)
        else:
            into[k] = v


class Car:
    """The parts of src/web.cpp the pages need. `refuse` answers POSTs to those paths with an error."""

    def __init__(self):
        self.config = copy.deepcopy(CAR["config"])
        self.profiles = []
        self.posts = []
        self.refuse = set()
        self.slow = {}      # path -> an Event to wait for before answering
        self.status = {"boot": 7, "version": "1.0.0", "wifi": {"ssid": "PixelDrift-1A2B", "chipSuffix": "1A2B"},
                       "identify": -1, "leds": "404040" * len(self.config["lamps"]),
                       "rc": {"protocol": "SBUS", "channels": 8, "signal": True, "steering": 0, "throttle": 0,
                              "aux": [0, 0, 0, 0, 0], "raw": [992] * 8}}

    def answer(self, method, path, body):
        if method == "POST":
            self.posts.append(path)
            if path in self.refuse:
                return 400, {"ok": False, "error": "no"}
            data = json.loads(body) if body[:1] == b"{" else {}
            if path == "/api/config":
                if "password" in data.get("wifi", {}) and data["wifi"]["password"] == "********":
                    del data["wifi"]["password"]
                merge(self.config, data)
            elif path == "/api/profiles" and "save" in data:
                self.profiles.append(data["save"])
                self.config["profile"] = data["save"]
            return 200, {"ok": True, "reboot": False}
        if path == "/api/config":
            c = copy.deepcopy(self.config)
            if c["wifi"]["password"]:
                c["wifi"]["password"] = "********"
            return 200, c
        if path == "/api/profiles":
            return 200, {"profiles": self.profiles, "current": self.config.get("profile", ""), "recent": self.profiles[-2:]}
        if path == "/api/update":
            return 200, {"boot": 7, "version": "1.0.0", "board": "ESP32-S3-SUPERMINI", "maxBytes": 1966080}
        return (200, {"/api/board": CAR["board"], "/api/status": self.status}[path]) if path in (
            "/api/board", "/api/status") else (404, {})


def serve(car):
    class Handler(http.server.BaseHTTPRequestHandler):
        def do_GET(self):
            path = self.path.split("?")[0]
            body = self.rfile.read(int(self.headers.get("Content-Length") or 0))
            if path in PAGES:
                with open(os.path.join(ROOT, "ui", PAGES[path]), "rb") as f:
                    return self.reply(200, "text/html", f.read())
            if path in car.slow and self.command == "POST":
                car.slow[path].wait(10)
            code, data = car.answer(self.command, path, body)
            self.reply(code, "application/json", json.dumps(data).encode())

        do_POST = do_GET

        def reply(self, code, kind, data):
            try:
                self.send_response(code)
                self.send_header("Content-Type", kind)
                self.send_header("Content-Length", str(len(data)))
                self.end_headers()
                self.wfile.write(data)
            except OSError:
                pass   # the page gave up waiting

        def log_message(self, *a):
            pass

    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    server.daemon_threads = True
    threading.Thread(target=server.serve_forever, daemon=True).start()
    return server


# ---------- the checks: each gets a fresh car and page ----------
def settings(page, screen):
    page.goto(page.base + "/settings#" + screen)
    page.wait_for_function("() => cfg && board && st")
    if screen == "setup":
        page.wait_for_function("() => profiles")


def slide(page, value):
    page.evaluate("v => { $('maxBrightness').value = v; $('maxBrightness').dispatchEvent(new Event('input')); }", value)


def saved(page):
    page.wait_for_function("() => !sending && !queued", timeout=8000)


def number(page, label):
    return page.locator("label.field", has_text=label).first.locator("input")


def lost_link(page, car):
    """A change made while the car is out of reach is sent when it's back"""
    settings(page, "colours")
    page.context.set_offline(True)
    slide(page, 90)
    page.wait_for_function("() => queued && !sending")
    assert page.locator("#savePill").text_content() == "Saving…", "shown as saved"
    page.context.set_offline(False)
    saved(page)
    assert car.config["maxBrightness"] == 90, car.config["maxBrightness"]


def refused(page, car):
    """A change the car turns down goes back to what the car has"""
    settings(page, "colours")
    car.refuse.add("/api/config")
    slide(page, 90)
    page.wait_for_function("() => cfg.maxBrightness === 255")


def done_waits(page, car):
    """Done waits for the last change to reach the car"""
    settings(page, "status")
    car.slow["/api/config"] = threading.Event()
    page.evaluate("() => { change({maxBrightness: 10}); change({maxBrightness: 33}); }")
    page.locator("#done").tap()
    page.wait_for_timeout(300)
    assert "/api/exit" not in car.posts, "Done went before the change"
    car.slow["/api/config"].set()
    page.wait_for_function("() => finished")
    assert car.config["maxBrightness"] == 33, car.config["maxBrightness"]


def done_updating(page, car):
    """Done doesn't cut off a firmware update that's being sent"""
    settings(page, "setup")
    data = b"\xe9" + bytes(4000) + b"PDFW1:ESP32-S3-SUPERMINI;1.0.1;"
    page.locator("#fwFile").set_input_files({"name": "firmware.bin", "mimeType": "application/octet-stream", "buffer": data})
    car.slow["/api/update"] = threading.Event()
    page.locator("#fwInstall").tap()
    page.evaluate("() => { location.hash = 'status'; }")
    page.locator("#done").tap()
    page.wait_for_timeout(300)
    car.slow["/api/update"].set()
    assert "/api/exit" not in car.posts, "Wi-Fi was turned off"


def empty_number(page, car):
    """Emptying the power limit keeps it, rather than turning it off"""
    settings(page, "setup")
    f = number(page, "Limit (mA)")
    was = car.config["power"]["limitMa"]
    f.fill("")
    f.blur()
    saved(page)
    assert car.config["power"]["limitMa"] == was and f.input_value() == str(was), car.config["power"]


def password(page, car):
    """A new Wi-Fi password doesn't get the old one's asterisks in it, and can still be removed"""
    car.config["wifi"]["password"] = "oldpassword"
    settings(page, "setup")
    f = page.locator("#wifi input[type=password]")
    f.focus()
    page.keyboard.press("End")
    page.keyboard.type("extra")
    f.blur()
    saved(page)
    assert car.config["wifi"]["password"] == "oldpassword", car.config["wifi"]
    f.tap()
    page.keyboard.type("newpass99")
    f.blur()
    saved(page)
    assert car.config["wifi"]["password"] == "newpass99", car.config["wifi"]
    f.fill("")
    f.blur()
    saved(page)
    assert car.config["wifi"]["password"] == "", car.config["wifi"]


def next_tap(page, car):
    """After typing an LED count, the tap that leaves the field still lands"""
    settings(page, "setup")
    page.locator("#outputs input[type=number]").nth(3).fill("12")
    page.locator("button", has_text="Test the colour order").nth(1).tap()
    page.locator("text=Colour order test, step 1").wait_for(timeout=2000)


def learn(page, car):
    """Learning ranges ignores the zeros read before the receiver is on"""
    rc = car.status["rc"]
    rc.update(signal=False, raw=[0] * 8)
    settings(page, "rc")
    page.locator("#learn").tap()
    for value in (300, 1700):
        page.wait_for_timeout(400)
        rc.update(signal=True, raw=[value] * 8)
        page.wait_for_function("v => st.rc.raw[0] === v", arg=value)
    page.locator("#learnSave").tap()
    saved(page)
    assert car.config["rc"]["cal"][0] == [300, 1700], car.config["rc"]["cal"][0]


def learn_after_reboot(page, car):
    """Ranges can't be learned from the old receiver once another type is picked"""
    car.status["rc"].update(signal=True, raw=[300] * 8)
    settings(page, "rc")
    before = car.config["rc"]["cal"]
    page.evaluate("change({rc: {protocol: 'SANWA'}})")
    saved(page)
    page.locator("#learn").tap()
    assert not page.evaluate("!!learn"), "learning started"
    page.wait_for_function("() => $('toast').textContent.includes('Reboot first')", timeout=2000)
    assert car.config["rc"]["cal"] == before


def not_settings(page, car):
    """A file with no settings in it isn't reported as imported"""
    settings(page, "setup")
    page.locator("#import").set_input_files({"name": "x.json", "mimeType": "application/json", "buffer": b'{"hello": 1}'})
    page.wait_for_function("() => $('toast').textContent.includes('no PixelDrift settings')", timeout=2000)


def typing_name(page, car):
    """Typing a profile name isn't interrupted when an armed Delete button times out"""
    car.profiles.append("A")
    settings(page, "setup")
    page.locator("#profiles button", has_text="Delete").tap()
    f = page.locator("#profiles input")
    f.fill("")
    f.focus()
    page.keyboard.type("Silvia S15 body", delay=310)
    assert f.input_value() == "Silvia S15 body", f.input_value()


def welcome_retry(page, car):
    """The welcome page tries again if it can't read the profiles"""
    car.profiles.append("S15")
    failed = []
    page.route("**/api/profiles", lambda r: r.continue_() if failed else (failed.append(1), r.abort()))
    page.goto(page.base + "/")
    page.locator(".btn.profile").wait_for(timeout=5000)


def all_screens(page, car):
    """Every screen draws, with no lamps and with the most"""
    lamp = car.config["lamps"][0]
    for lamps in ([], [lamp] * CAR["board"]["maxLamps"]):
        car.config["lamps"] = lamps
        for screen in ("status", "lamps", "colours", "rc", "setup"):
            page.goto("about:blank")
            settings(page, screen)
            text = page.locator("main").text_content()
            assert not any(w in text for w in ("undefined", "NaN", "[object")), screen


CHECKS = [lost_link, refused, done_waits, done_updating, empty_number, password, next_tap, learn, learn_after_reboot, not_settings,
          typing_name, welcome_retry, all_screens]


def launch(p):
    for how in ({"executable_path": os.environ.get("CHROME")}, {"channel": "chrome"}, {}):
        if "executable_path" in how and not how["executable_path"]:
            continue
        try:
            return p.chromium.launch(**how)
        except Exception as e:   # not installed: try the next
            why = e
    sys.exit("No Chrome or Chromium found (set CHROME to its path): " + str(why).splitlines()[0])


def main():
    failed = 0
    wanted = " ".join(sys.argv[1:]).lower()
    with sync_playwright() as p:
        browser = launch(p)
        for check in CHECKS:
            if wanted not in check.__doc__.lower():
                continue
            car = Car()
            server = serve(car)
            context = browser.new_context(viewport={"width": 360, "height": 700}, has_touch=True, is_mobile=True)
            page = context.new_page()
            page.set_default_timeout(10000)
            page.base = "http://127.0.0.1:%d" % server.server_address[1]
            errors = []
            page.on("pageerror", lambda e: errors.append(str(e)))
            try:
                check(page, car)
                assert not errors, errors
                print("pass  " + check.__doc__)
            except Exception as e:
                failed += 1
                print("FAIL  " + check.__doc__ + ": " + str(e).splitlines()[0])
            context.close()
            server.shutdown()
        browser.close()
    print("%d failed" % failed if failed else "All passed")
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
