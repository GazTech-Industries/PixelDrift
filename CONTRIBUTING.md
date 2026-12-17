# Contributing

## Firmware version (MAJOR.MINOR.FIX)

The PixelDrift firmware has one version number, set in
`src/main.cpp` near the top:

```cpp
#define VERSION_MAJOR 0
#define VERSION_MINOR 4
#define VERSION_FIX 0
```

That is the only place it is written. The car shows it as `Build Ver 0.4.0 25.11.2026`
(version, then the build date as DD.MM.YYYY) on the welcome page and on the Setup screen,
prints it on the serial log at boot, and sends it in `GET /api/status` as `"version"` and
`"buildDate"`. The build date is filled in at build time by `tools/build_date.py`; don't edit it.

**Every PR bumps the version.** Pick the bump from what the PR does:

| The PR...                                                           | Bump  | Example         |
|---------------------------------------------------------------------|-------|-----------------|
| fixes a bug or makes a small tweak, no new feature                   | FIX   | 0.4.0 -> 0.4.1  |
| adds a feature, setting, page or API call (FIX goes back to 0)       | MINOR | 0.4.1 -> 0.5.0  |
| breaks something existing, e.g. old `config.json`, profiles or exports no longer load, or the API changes in a way an older page can't use (MINOR and FIX go back to 0) | MAJOR | 0.5.0 -> 1.0.0 |

- Start from the version on the PR's base branch and bump once per PR, not once per commit.
- If two open PRs pick the same number, the one merged second bumps again when it is updated.
- Note the new version in the PR description.

History: up to 0.3.17 the last number was the PR number. 0.4.0 (the PR that added this rule and
the "Build Ver" line) is the first version under MAJOR.MINOR.FIX.

## Builds on GitHub (CI)

`.github/workflows/build-firmware.yml` builds every `[env:...]` in `platformio.ini` on GitHub
Actions, on pull requests and on pushes to `main` and `dev-*` branches (except changes that only touch `firmware/` or
Markdown files), and by hand from the Actions tab. A PR shows one check per board. No laptop is needed to check that a change compiles.

- **Download a build:** open the run (Actions tab, or the PR's checks > Details > Summary) and scroll
  to *Artifacts*. Each board's zip has `firmware.bin` (the app: flash at `0x10000` or upload over
  OTA), `firmware-factory.bin` (everything in one file: flash at `0x0`), and the separate
  `bootloader.bin`, `partitions.bin` and `boot_app0.bin`. They're kept for 30 days.
- **`firmware/` folder:** after each push to `main` (a merged PR, or a direct push) that builds
  cleanly, a bot commit puts each board's new app and full image
  into `firmware/<board>/`, named with the version, and updates `firmware/README.md`. Pull before
  pushing to `main`, as the bot commit lands a few minutes after yours. Don't edit
  `firmware/` by hand; old builds are in its git history.
- **Receiver libraries:** SBUS, Sanwa SSL and RC PWM decoding live in their own public repos under
  GazTech-Industries (`SBUS_decoder`, `Sanwa_SSL_Decoder`, `RC_PWM_Decoder`). `platformio.ini` pulls
  them by git URL in `lib_deps`, so CI and laptops need nothing extra. A change to a decoder goes in
  its library repo first: bump `version` in its library.json and library.properties, and merging
  that tags `vX.Y.Z` automatically. Then a PixelDrift PR moves the `#vX.Y.Z` tag here.
- **Build time and caches:** a build takes about 5 minutes. `custom_sdkconfig` makes PlatformIO
  rebuild the Arduino framework (ESP-IDF, ~10 more minutes), so CI keeps the rebuilt framework in
  the Actions cache under a key made from the settings that go into it (platform pin, board,
  `custom_sdkconfig`, `custom_component_*`; see `.github/workflows/framework_cache_key.py`). Change
  one of those and the next run rebuilds it once and caches it again. The run's Summary says, per
  board, whether the framework was reused or rebuilt, with a fingerprint of its libraries. Pushes
  to `dev-*` branches build too, so PRs into them start with a warm cache. If a cache ever looks
  wrong, delete it under Actions > Caches, or bump `FRAMEWORK_CACHE_SALT` in the workflow.
- **Agents:** check a branch's build with the PR's checks, or with the Actions API
  (list the workflow runs for the branch, then read the failed job's log).
