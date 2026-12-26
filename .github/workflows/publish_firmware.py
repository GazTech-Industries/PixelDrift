"""Copies each board's built firmware into firmware/<board>/ for the publish job in build-firmware.yml.

Usage: publish_firmware.py <artifacts dir> <firmware dir> <commit sha> <branch>

<artifacts dir> is what actions/download-artifact leaves. With several boards that is one folder
per board artifact:
    firmware-<board>-v<version>-<sha>/firmware.bin, firmware-factory.bin, firmware-info.json, ...
but when only one artifact matches, its files land straight in <artifacts dir> with no folder,
so the artifact's name is lost. Each build therefore also ships firmware-info.json
({"board": ..., "version": ...}); the folder name is only a fallback for older artifacts.
For each board this writes
    firmware/<board>/pixeldrift-<board>-v<version>.bin          (app: OTA, or flash at 0x10000)
    firmware/<board>/pixeldrift-<board>-v<version>-factory.bin  (everything: flash at 0x0)
and removes that board's older .bin files (they stay in git history). Firmware of boards that aren't
built any more goes too, so the folder only offers the latest build. It also rewrites
firmware/VERSION and firmware/README.md.
"""

import datetime
import json
import os
import re
import shutil
import sys

NAME = re.compile(r"^firmware-(?P<board>.+)-v(?P<version>\d+\.\d+\.\d+)-[0-9a-f]+$")


def identify(folder):
    """(board, version) for a folder holding one board's files, or None."""
    info = os.path.join(folder, "firmware-info.json")
    if os.path.exists(info):
        with open(info) as f:
            data = json.load(f)
        return data["board"], data["version"]
    m = NAME.match(os.path.basename(os.path.normpath(folder)))
    return (m["board"], m["version"]) if m else None


def find_builds(artifacts):
    """(board, version, folder) for each board's firmware in <artifacts dir>, in either layout."""
    folders = [artifacts] + [os.path.join(artifacts, e) for e in sorted(os.listdir(artifacts))
                             if os.path.isdir(os.path.join(artifacts, e))]
    builds = []
    for folder in folders:
        if not os.path.exists(os.path.join(folder, "firmware.bin")):
            continue
        found = identify(folder)
        if not found:
            print(f"skipping {folder}: can't tell which board it is (no firmware-info.json)")
            continue
        builds.append((*found, folder))
    return builds


def main():
    artifacts, out, sha, branch = sys.argv[1:5]
    boards = []
    for board, version, src in find_builds(artifacts):
        dst = os.path.join(out, board)
        os.makedirs(dst, exist_ok=True)
        for old in os.listdir(dst):
            if old.endswith(".bin"):
                os.remove(os.path.join(dst, old))
        files = [("firmware.bin", f"pixeldrift-{board}-v{version}.bin"),
                 ("firmware-factory.bin", f"pixeldrift-{board}-v{version}-factory.bin")]
        written = []
        for name, new in files:
            if os.path.exists(os.path.join(src, name)):
                shutil.copyfile(os.path.join(src, name), os.path.join(dst, new))
                written.append(new)
        print(f"{board}: {', '.join(written)}")
        boards.append((board, version, written))

    if not boards:
        print("artifacts dir holds:", sorted(os.listdir(artifacts)))
        sys.exit("no firmware artifacts found")
    # boards platformio.ini no longer builds (the publish job only runs when every board built)
    built = {board for board, _, _ in boards}
    for board in sorted(os.listdir(out)):
        folder = os.path.join(out, board)
        if board in built or not os.path.isdir(folder):
            continue
        for old in os.listdir(folder):
            if old.startswith(f"pixeldrift-{board}-") and old.endswith(".bin"):
                os.remove(os.path.join(folder, old))
        if not os.listdir(folder):
            os.rmdir(folder)
        print(f"{board}: not built any more, old firmware removed")

    version = boards[0][1]
    with open(os.path.join(out, "VERSION"), "w") as f:
        f.write(version + "\n")

    today = datetime.datetime.now(datetime.timezone.utc).strftime("%d.%m.%Y")
    lines = [
        "# Firmware",
        "",
        f"Latest build of `{branch}`: **v{version}**, built {today} from commit `{sha[:7]}`.",
        "GitHub Actions updates this folder after every push to that branch (e.g. a merged PR);",
        "don't edit it by hand. Older builds are in this folder's git history.",
        "",
        "| Board | App (OTA update page, or flash at 0x10000) | Full image (flash at 0x0) |",
        "|-------|----------------------------------------|---------------------------|",
    ]
    for board, _, written in boards:
        app = next((w for w in written if not w.endswith("-factory.bin")), "")
        full = next((w for w in written if w.endswith("-factory.bin")), "")
        cell = lambda w: f"[{w}]({board}/{w})" if w else "-"
        lines.append(f"| {board} | {cell(app)} | {cell(full)} |")
    lines += [
        "",
        "Flash the full image with esptool, e.g.",
        "`esptool --chip esp32s3 write-flash 0x0 pixeldrift-<board>-v<version>-factory.bin`",
        "The full image fills 0x0 up to the end of the app, so it also clears the NVS area (saved",
        "Preferences). The LittleFS area with config.json and the profiles is past it and is kept.",
        "",
    ]
    with open(os.path.join(out, "README.md"), "w") as f:
        f.write("\n".join(lines))


if __name__ == "__main__":
    main()
