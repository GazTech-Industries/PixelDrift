#!/usr/bin/env python3
"""Check how steadily the car's settings page answers, from a laptop joined to the car's Wi-Fi.

It does what the settings page does on the Status screen, and times it:
  - listens to /api/live (the readings the car streams about ten times a second),
  - asks for /api/status twice a second and /api/config every five seconds.
Then it reports failed or slow requests and the longest gap in the stream. If the page hangs on
a phone but this runs clean, the trouble is between the phone and the car, not in the car.

    python tools/web_check.py                 # 120 seconds against http://192.168.4.1
    python tools/web_check.py --seconds 600 --host 192.168.4.1

Only the standard library, so it runs with the Python that PlatformIO installs.
"""
import argparse
import http.client
import threading
import time

SLOW_S = 1.0       # a request slower than this counts as slow
TIMEOUT_S = 6.0    # the settings page gives up after 6 s too


def stream(host, stop, out):
    """Read /api/live, noting when each reading arrives. Reconnects like a browser would."""
    while not stop.is_set():
        try:
            conn = http.client.HTTPConnection(host, timeout=TIMEOUT_S)
            conn.request("GET", "/api/live", headers={"Accept": "text/event-stream"})
            res = conn.getresponse()
            if res.status != 200:
                out["errors"].append("live: HTTP %d" % res.status)
                time.sleep(1)
                continue
            out["connects"] += 1
            while not stop.is_set():
                line = res.fp.readline()
                if not line:
                    out["errors"].append("live: the car closed the stream")
                    break
                if line.startswith(b"event: status"):
                    out["times"].append(time.monotonic())
        except Exception as e:   # timeout, reset, no route
            out["errors"].append("live: %s" % (e.__class__.__name__))
            time.sleep(1)


def fetch(host, path):
    start = time.monotonic()
    try:
        conn = http.client.HTTPConnection(host, timeout=TIMEOUT_S)
        conn.request("GET", path)
        res = conn.getresponse()
        res.read()
        conn.close()
        return res.status == 200, time.monotonic() - start, "HTTP %d" % res.status
    except Exception as e:
        return False, time.monotonic() - start, e.__class__.__name__


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--host", default="192.168.4.1")
    ap.add_argument("--seconds", type=int, default=120)
    args = ap.parse_args()

    live = {"times": [], "errors": [], "connects": 0}
    stop = threading.Event()
    threading.Thread(target=stream, args=(args.host, stop, live), daemon=True).start()

    results = {"/api/status": [], "/api/config": []}
    failures = []
    t0 = time.monotonic()
    next_config = t0
    print("Checking http://%s for %d s..." % (args.host, args.seconds))
    while time.monotonic() - t0 < args.seconds:
        paths = ["/api/status"]
        if time.monotonic() >= next_config:
            paths.append("/api/config")
            next_config += 5
        for p in paths:
            ok, took, why = fetch(args.host, p)
            results[p].append(took)
            if not ok:
                failures.append("%6.1f s  %s failed after %.1f s (%s)" % (time.monotonic() - t0, p, took, why))
            elif took > SLOW_S:
                failures.append("%6.1f s  %s slow: %.1f s" % (time.monotonic() - t0, p, took))
        time.sleep(0.5)
    stop.set()

    print()
    for p, times in results.items():
        if times:
            times.sort()
            print("%-12s %4d requests, median %4.0f ms, slowest %5.0f ms" %
                  (p, len(times), 1000 * times[len(times) // 2], 1000 * times[-1]))
    t = live["times"]
    gaps = [b - a for a, b in zip(t, t[1:])]
    print("/api/live     %4d readings (%.1f a second), %d connection(s), longest gap %.1f s" %
          (len(t), len(t) / args.seconds, live["connects"], max(gaps) if gaps else 0))
    problems = failures + live["errors"]
    print()
    print("No failed or slow requests." if not problems else "Problems:\n  " + "\n  ".join(problems))


if __name__ == "__main__":
    main()
