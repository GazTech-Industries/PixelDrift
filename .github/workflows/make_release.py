"""Turns the build job's firmware artifacts into the files of a GitHub Release (release.yml).

Usage: make_release.py <artifacts dir> <out dir> <tag> <commit sha> <boards.json> [<repo>]

<artifacts dir> is what actions/download-artifact leaves: one folder per board, or (with only one
board) that board's files straight in the folder. Each build's firmware-info.json says which board,
version and chip it is (see publish_firmware.py for why the folder name can't be trusted).

<tag> is the git tag, e.g. v1.20.0 (or V1.20.0), or v1.20.0-beta.1 for a pre-release. The version in it (without
the "v" and the "-..." part) must match the version every board was built with (src/main.cpp), so
a tag on the wrong commit fails here instead of publishing mislabelled files.

Writes into <out dir>:
    pixeldrift-<board>-v<version>.bin          the app: Wi-Fi update (OTA), or USB at 0x10000
    pixeldrift-<board>-v<version>-factory.bin  everything in one file: USB at 0x0 (the installer)
    release.json                               version, tag, commit and boards (read by the installer page)
    SHA256SUMS.txt                             checksums of the .bin files
    notes.md                                   the release description (not uploaded as a file)
"""

import datetime
import hashlib
import json
import os
import re
import shutil
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from publish_firmware import find_builds  # noqa: E402

TAG = re.compile(r"^[vV](?P<version>\d+\.\d+\.\d+)(?P<pre>-[0-9A-Za-z.-]+)?$")

# PlatformIO's mcu name -> ESP Web Tools' chipFamily
CHIP_FAMILY = {
    "esp32": "ESP32",
    "esp32s2": "ESP32-S2",
    "esp32s3": "ESP32-S3",
    "esp32c2": "ESP32-C2",
    "esp32c3": "ESP32-C3",
    "esp32c5": "ESP32-C5",
    "esp32c6": "ESP32-C6",
    "esp32h2": "ESP32-H2",
    "esp32p4": "ESP32-P4",
}


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 16), b""):
            h.update(block)
    return h.hexdigest()


def load_boards(path):
    with open(path, encoding="utf-8") as f:
        return {k: v for k, v in json.load(f).items() if not k.startswith("_")}


def main():
    if len(sys.argv) < 6:
        sys.exit(__doc__)
    artifacts, out, tag, sha, boards_json = sys.argv[1:6]
    repo = sys.argv[6] if len(sys.argv) > 6 else os.environ.get("GITHUB_REPOSITORY", "")

    m = TAG.match(tag)
    if not m:
        sys.exit(f"tag {tag!r} isn't a version tag: use vMAJOR.MINOR.FIX, e.g. v1.20.0 (or v1.20.0-beta.1)")
    version, prerelease = m["version"], bool(m["pre"])

    labels = load_boards(boards_json)
    os.makedirs(out, exist_ok=True)
    boards, problems = [], []
    for board, built, folder in find_builds(artifacts):
        if built != version:
            problems.append(f"{board} was built as v{built}, but the tag says v{version}")
            continue
        info_path = os.path.join(folder, "firmware-info.json")
        info = json.load(open(info_path)) if os.path.exists(info_path) else {}
        mcu = info.get("chip", "esp32s3")
        factory_src = os.path.join(folder, "firmware-factory.bin")
        if not os.path.exists(factory_src):
            problems.append(f"{board} has no firmware-factory.bin (see the build log), so it can't be installed from the page")
            continue
        app = f"pixeldrift-{board}-v{version}.bin"
        factory = f"pixeldrift-{board}-v{version}-factory.bin"
        shutil.copyfile(os.path.join(folder, "firmware.bin"), os.path.join(out, app))
        shutil.copyfile(factory_src, os.path.join(out, factory))
        label = labels.get(board, {})
        boards.append({
            "env": board,
            "name": label.get("name", board),
            "order": label.get("order", 99),
            "chip": mcu,
            "chipFamily": CHIP_FAMILY.get(mcu, mcu.upper()),
            "ota": label.get("ota", board),
            "app": app,
            "factory": factory,
            "appSize": os.path.getsize(os.path.join(out, app)),
            "factorySize": os.path.getsize(os.path.join(out, factory)),
        })
        print(f"{board}: {app}, {factory} ({boards[-1]['chipFamily']})")

    if problems:
        for p in problems:
            print(f"::error::{p}")
        sys.exit("not making a release: fix the version in src/main.cpp or the tag, then tag again")
    if not boards:
        print("artifacts dir holds:", sorted(os.listdir(artifacts)))
        sys.exit("no firmware artifacts found")
    boards.sort(key=lambda b: (b["order"], b["env"]))

    date = datetime.datetime.now(datetime.timezone.utc)
    release = {
        "name": "PixelDrift",
        "version": version,
        "tag": tag,
        "prerelease": prerelease,
        "commit": sha,
        "date": date.strftime("%Y-%m-%d"),
        "repo": repo,
        "boards": boards,
    }
    with open(os.path.join(out, "release.json"), "w", encoding="utf-8") as f:
        json.dump(release, f, indent=2)
        f.write("\n")

    bins = sorted(n for n in os.listdir(out) if n.endswith(".bin"))
    with open(os.path.join(out, "SHA256SUMS.txt"), "w") as f:
        for n in bins:
            f.write(f"{sha256(os.path.join(out, n))}  {n}\n")

    owner, _, name = repo.partition("/")
    page = f"https://{owner.lower()}.github.io/{name}/" if owner and name else ""
    lines = [f"PixelDrift firmware **{version}**, built {date.strftime('%d.%m.%Y')} from {sha[:7]}.", ""]
    if prerelease:
        lines += ["> Pre-release: for testing. The install page keeps offering the latest full release.", ""]
    if page:
        lines += [f"**Install from your browser:** [{page}]({page}) (Chrome or Edge on a computer, board on USB).", ""]
    lines += [
        "| Board | First install over USB (flash at 0x0) | Wi-Fi update (Setup > Firmware) |",
        "|---|---|---|",
    ]
    for b in boards:
        lines.append(f"| {b['name']} (`{b['env']}`) | `{b['factory']}` | `{b['app']}` |")
    lines += [
        "",
        "Pick the files for your board. Both S3 builds run on the same chip, so nothing stops the wrong",
        "one being flashed over USB, but the car's Wi-Fi updater only takes firmware for the board it",
        "is running. Moving a car to another board's build (e.g. SuperMini to PCB) needs one USB install.",
        "",
        "The full image keeps `config.json` and the profiles (they're in LittleFS, past the app), unless",
        "you erase the chip first. Checksums are in `SHA256SUMS.txt`.",
        "",
    ]
    with open(os.path.join(out, "notes.md"), "w", encoding="utf-8") as f:
        f.write("\n".join(lines))

    gh_out = os.environ.get("GITHUB_OUTPUT")
    if gh_out:
        with open(gh_out, "a") as f:
            f.write(f"version={version}\nprerelease={'true' if prerelease else 'false'}\n")
    print(f"release {tag}: {len(boards)} board(s), version {version}{' (pre-release)' if prerelease else ''}")


if __name__ == "__main__":
    main()
