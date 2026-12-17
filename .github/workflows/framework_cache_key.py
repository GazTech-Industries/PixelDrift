"""Cache key for one board's rebuilt Arduino framework libraries (used by build-firmware.yml).

custom_sdkconfig / custom_component_* in platformio.ini make pioarduino rebuild the Arduino
framework libraries (ESP-IDF) for the board, about 10 minutes. The rebuilt libraries land in
~/.platformio/packages/framework-arduinoespressif32-libs, and pioarduino only reuses them if the
project folder holds the sdkconfig.defaults it wrote with them. A fresh checkout on GitHub has no
sdkconfig.defaults, so without this cache every run rebuilt the framework.

The key is a hash of everything that goes into the rebuilt libraries: the env's resolved settings
from platformio.ini (platform pin, framework, board, all board_* options (flash size and mode go
into the IDF config), custom_sdkconfig,
custom_component_*, lib_ignore, ...), the project's own board file if it has one, and a salt to
throw every cache away by hand. Settings that only affect the app built on top (build_flags,
lib_deps, extra_scripts, upload/monitor options) are left out, so changing them doesn't cost a
rebuild. Anything not on that list counts, so a new setting can only cause an extra rebuild, never
a stale framework.

If the platform isn't pinned to a fixed release (e.g. ".../stable/platform-espressif32.zip"), the
same platformio.ini can mean a different framework from one day to the next, so the cache is turned
off and every run rebuilds, as before.

Usage: python framework_cache_key.py <env> <salt>
Writes enabled=, key= and paths= to $GITHUB_OUTPUT (or prints them).
"""

import hashlib
import json
import os
import re
import sys

from platformio.project.config import ProjectConfig

# settings that don't change the framework libraries (the app is built on top of them)
APP_ONLY = re.compile(
    r"^(build_flags|build_src_flags|build_src_filter|src_filter"
    r"|lib_deps|lib_extra_dirs|lib_ldf_mode|lib_compat_mode|lib_archive|extra_scripts|extends"
    r"|upload_.*|monitor_.*|test_.*|debug_.*|check_.*|targets|description)$"
)

# a platform that always means the same files: a release download with a version in the path,
# name@x.y.z, or a git URL pinned to a tag or commit
PINNED = re.compile(r"/download/v?\d+\.\d+[^/]*/|@v?\d+\.\d+\.\d+|#[0-9A-Za-z._-]+$")


def main():
    env, salt = sys.argv[1], sys.argv[2]
    cfg = ProjectConfig("platformio.ini")
    items = cfg.items(env=env, as_dict=True)

    kept = {k: v for k, v in sorted(items.items()) if not APP_ONLY.match(k)}
    platform = str(items.get("platform", ""))
    board = str(items.get("board", ""))
    board_file = os.path.join("boards", board + ".json")
    board_hash = ""
    if board and os.path.exists(board_file):
        with open(board_file, "rb") as f:
            board_hash = hashlib.sha256(f.read()).hexdigest()

    # custom_sdkconfig can name a file ("file://my.defaults"): its contents count too
    ref_hashes = {}
    for line in str(items.get("custom_sdkconfig", "")).splitlines():
        line = line.strip()
        if line.startswith("file://"):
            ref = line[7:]
            try:
                with open(ref, "rb") as f:
                    ref_hashes[ref] = hashlib.sha256(f.read()).hexdigest()
            except OSError:
                ref_hashes[ref] = "missing"

    rebuilt = any(k in items for k in ("custom_sdkconfig", "custom_component_remove",
                                        "custom_component_add"))
    pinned = bool(PINNED.search(platform))

    blob = json.dumps({"salt": salt, "env": env, "settings": kept, "board_file": board_hash,
                       "files": ref_hashes},
                      sort_keys=True, default=str)
    digest = hashlib.sha256(blob.encode()).hexdigest()[:24]

    print("Settings in the framework key:")
    for k, v in kept.items():
        print(f"  {k} = {v!r}"[:300])
    if board_hash:
        print(f"  ({board_file} sha256 {board_hash[:16]})")

    enabled = pinned
    if not pinned:
        print(f"::warning title=Framework cache off::platform '{platform}' isn't pinned to a "
              "release, so the framework can change under the same platformio.ini. The framework "
              "is installed (and rebuilt, if custom_sdkconfig is set) on every run.")

    paths = ["~/.platformio/packages/framework-arduinoespressif32",
             "~/.platformio/packages/framework-arduinoespressif32-libs"]
    if rebuilt:
        # pioarduino's record of what the libs were built with; it compares this before reusing them
        paths.append("sdkconfig.defaults")

    out = {
        "enabled": "true" if enabled else "false",
        "rebuilt": "true" if rebuilt else "false",
        "key": f"pio-framework-{env}-{digest}",
    }
    lines = [f"{k}={v}" for k, v in out.items()]
    lines += ["paths<<EOF_PATHS", *paths, "EOF_PATHS"]
    print("\n".join(lines))
    gh_out = os.environ.get("GITHUB_OUTPUT")
    if gh_out:
        with open(gh_out, "a", encoding="utf-8") as f:
            f.write("\n".join(lines) + "\n")


if __name__ == "__main__":
    main()
