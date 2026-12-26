#!/usr/bin/env python3
"""Runs release.yml's publishing steps on a PC with a pretend GitHub, so nothing is published.

    python3 test/release/run.py [path to another release.yml to test instead]

The last two steps of release.yml (create the release, update the install page) are cut out of the
file and run in bash. "gh" is a stand-in that keeps the releases in a JSON file, and picks the latest
release as GitHub does (never a draft or a pre-release). Needs bash and Python only.
"""
import json
import os
import subprocess
import sys
import tempfile
import textwrap
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
STEPS = ("Create the release (or update its files)", "Update the install page")

FAKE_GH = r'''#!/usr/bin/env python3
import json, os, sys
path, a = os.environ["FAKE_GH"], sys.argv[1:]
state = json.load(open(path))
rel = state["releases"]   # oldest first
cmd, args = a[:2], a[2:]
tag = args[0] if args and not args[0].startswith("-") else None
def opt(name): return args[args.index(name) + 1] if name in args else None
if cmd == ["release", "view"]:
    full = [t for t, r in rel.items() if not r["pre"] and not r.get("draft")]
    tag = tag or (full[-1] if full else None)
    if tag not in rel: sys.exit("release not found")
    print({"body": rel[tag]["body"], "tagName": tag, None: tag}[opt("--json")])
elif cmd == ["release", "create"]:
    rel[tag] = {"pre": "--prerelease" in args, "body": "notes"}
elif cmd == ["release", "upload"]:
    assert tag in rel
elif cmd == ["release", "edit"]:
    if "--notes-file" in args: rel[tag]["body"] = "notes"
    if "--prerelease" in args: rel[tag]["pre"] = True
elif cmd == ["workflow", "run"]:
    state["page"] = opt("-f")[len("tag="):]
else:
    sys.exit("unexpected: gh " + " ".join(a))
json.dump(state, open(path, "w"))
'''


def step_script(text, name):
    """The bash of one step's "run: |" """
    lines = text.split(f"- name: {name}\n", 1)[1].split("\n")
    start = next(i for i, l in enumerate(lines) if l.strip() == "run: |")
    indent = len(lines[start]) - len(lines[start].lstrip())
    body = []
    for line in lines[start + 1:]:
        if line.strip() and len(line) - len(line.lstrip()) <= indent:
            break
        body.append(line)
    return textwrap.dedent("\n".join(body))


def release(workflow, tag, releases):
    """Releases `tag` with these releases already on GitHub; returns GitHub's state afterwards"""
    version, _, suffix = tag.lstrip("vV").partition("-")
    pre = "true" if suffix else "false"
    text = Path(workflow).read_text(encoding="utf-8")
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        (tmp / "gh").write_text(FAKE_GH)
        (tmp / "gh").chmod(0o755)
        (tmp / "sleep").write_text("#!/bin/sh\n")   # no waiting
        (tmp / "sleep").chmod(0o755)
        (tmp / "state").write_text(json.dumps({"releases": releases, "page": None}))
        (tmp / "release").mkdir()
        for name in ("a.bin", "release.json", "SHA256SUMS.txt", "notes.md"):
            (tmp / "release" / name).write_text("x\n")
        env = dict(os.environ, PATH=f"{tmp}:{os.environ['PATH']}", FAKE_GH=str(tmp / "state"), TAG=tag,
                   RUNNER_TEMP=str(tmp), GITHUB_STEP_SUMMARY=str(tmp / "summary"))
        for name in STEPS:
            if name == STEPS[1] and pre == "true":
                continue   # the step's own "if:"
            script = (step_script(text, name).replace("${{ steps.files.outputs.prerelease }}", pre)
                      .replace("${{ needs.check.outputs.version }}", version))
            assert "${{" not in script, script
            subprocess.run(["bash", "-e", "-c", script], env=env, check=True, stdout=subprocess.DEVNULL)
        return json.loads((tmp / "state").read_text())


def main():
    workflow = sys.argv[1] if len(sys.argv) > 1 else ROOT / ".github" / "workflows" / "release.yml"
    full, beta = {"pre": False, "body": "mine"}, {"pre": True, "body": "mine"}
    # what is released, the releases there before, the tag the page is moved to, the latest release after
    cases = [
        ("a new version's tag is pushed", "v1.21.0", {"v1.20.2": full}, "v1.21.0", "v1.21.0"),
        ("a new version is published on GitHub", "v1.21.0", {"v1.20.2": full, "v1.21.0": full}, "v1.21.0", "v1.21.0"),
        ("the latest release is run again", "v1.20.2", {"v1.20.0": full, "v1.20.2": full}, "v1.20.2", "v1.20.2"),
        ("an older release is run again", "v1.20.0", {"v1.20.0": full, "v1.20.2": full}, None, "v1.20.2"),
        ("a beta tag is pushed", "v1.21.0-beta.1", {"v1.20.2": full}, None, "v1.20.2"),
        ("a beta is published on GitHub, pre-release not ticked", "v1.21.0-beta.1",
         {"v1.20.2": full, "v1.21.0-beta.1": full}, None, "v1.20.2"),
        ("published on GitHub with pre-release ticked", "v1.21.0", {"v1.20.2": full, "v1.21.0": beta}, None, "v1.20.2"),
    ]
    failed = 0
    for what, tag, before, page, latest in cases:
        state = release(workflow, tag, json.loads(json.dumps(before)))
        now = [t for t, r in state["releases"].items() if not r["pre"]][-1]
        ok = (state["page"], now) == (page, latest)
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {what}: page {'-> ' + state['page'] if state['page'] else 'left alone'}, "
              f"latest release {now}" + ("" if ok else f" (should be: page {page or 'left alone'}, latest {latest})"))
    print(f"{failed} of {len(cases)} failed" if failed else "All passed")
    return failed != 0


if __name__ == "__main__":
    sys.exit(main())
