"""Builds the browser install page (GitHub Pages) from a release's files (installer-page.yml).

Usage: build_installer.py <release dir> <installer dir> <esp-web-tools dir> <site dir>

<release dir>      holds release.json and each board's -factory.bin (make_release.py writes them;
                   installer-page.yml downloads them from the GitHub Release)
<installer dir>    the page's source: installer/ in the repo (index.html, boards.json, images)
<esp-web-tools dir> ESP Web Tools' dist/web folder (from its npm package), served from the site
                   itself so the page doesn't depend on a CDN
<site dir>         output, uploaded to GitHub Pages as it is

The firmware images have to be on the same site as the page: ESP Web Tools downloads them with
fetch(), and GitHub Release downloads don't allow that from another site (no CORS headers). So the
site carries the latest release's full images, plus one ESP Web Tools manifest per board:
    firmware/manifest-<board>.json, firmware/pixeldrift-<board>-v<version>-factory.bin
and release.json (with the boards.json descriptions merged in) for the page to read.
"""

import json
import os
import shutil
import sys


def main():
    if len(sys.argv) != 5:
        sys.exit(__doc__)
    release_dir, installer, ewt, site = sys.argv[1:5]

    with open(os.path.join(release_dir, "release.json"), encoding="utf-8") as f:
        release = json.load(f)
    with open(os.path.join(installer, "boards.json"), encoding="utf-8") as f:
        labels = {k: v for k, v in json.load(f).items() if not k.startswith("_")}

    if os.path.exists(site):
        shutil.rmtree(site)
    shutil.copytree(installer, site, ignore=shutil.ignore_patterns("boards.json", "README.md", "release.json", "firmware"))
    shutil.copytree(ewt, os.path.join(site, "esp-web-tools"))
    fw = os.path.join(site, "firmware")
    os.makedirs(fw)

    repo = release.get("repo", "")
    tag = release["tag"]
    for b in release["boards"]:
        shutil.copyfile(os.path.join(release_dir, b["factory"]), os.path.join(fw, b["factory"]))
        manifest = {
            "name": f"PixelDrift ({b['name']})",
            "version": release["version"],
            # the firmware has no Improv Wi-Fi, so don't wait for it after flashing
            "new_install_improv_wait_time": 0,
            # ask whether to erase first; the page explains that erasing clears the saved settings
            "new_install_prompt_erase": True,
            "builds": [{
                "chipFamily": b["chipFamily"],
                "parts": [{"path": b["factory"], "offset": 0}],
            }],
        }
        name = f"manifest-{b['env']}.json"
        with open(os.path.join(fw, name), "w", encoding="utf-8") as f:
            json.dump(manifest, f, indent=2)
            f.write("\n")
        label = labels.get(b["env"], {})
        b.update({k: label[k] for k in ("summary", "detail") if k in label})
        b["manifest"] = f"firmware/{name}"
        if repo:
            base = f"https://github.com/{repo}/releases/download/{tag}/"
            b["appUrl"] = base + b["app"]
            b["factoryUrl"] = base + b["factory"]
        print(f"{b['env']}: {name} -> {b['factory']} ({b['chipFamily']})")

    if repo:
        release["releaseUrl"] = f"https://github.com/{repo}/releases/tag/{tag}"
        release["repoUrl"] = f"https://github.com/{repo}"
    with open(os.path.join(site, "release.json"), "w", encoding="utf-8") as f:
        json.dump(release, f, indent=2)
        f.write("\n")
    # GitHub Pages: serve files as they are (no Jekyll)
    open(os.path.join(site, ".nojekyll"), "w").close()
    print(f"site for {tag} in {site}: {len(release['boards'])} board(s)")


if __name__ == "__main__":
    main()
