# Firmware

Latest build of `main`: **v1.20.0**, built 17.12.2026 from commit `5fdf440`.
GitHub Actions updates this folder after every push to that branch (e.g. a merged PR);
don't edit it by hand. Older builds are in this folder's git history.

| Board | App (OTA update page, or flash at 0x10000) | Full image (flash at 0x0) |
|-------|----------------------------------------|---------------------------|
| esp32s3_supermini | [pixeldrift-esp32s3_supermini-v1.20.0.bin](esp32s3_supermini/pixeldrift-esp32s3_supermini-v1.20.0.bin) | [pixeldrift-esp32s3_supermini-v1.20.0-factory.bin](esp32s3_supermini/pixeldrift-esp32s3_supermini-v1.20.0-factory.bin) |
| pixeldrift_rev-1_0 | [pixeldrift-pixeldrift_rev-1_0-v1.20.0.bin](pixeldrift_rev-1_0/pixeldrift-pixeldrift_rev-1_0-v1.20.0.bin) | [pixeldrift-pixeldrift_rev-1_0-v1.20.0-factory.bin](pixeldrift_rev-1_0/pixeldrift-pixeldrift_rev-1_0-v1.20.0-factory.bin) |

Flash the full image with esptool, e.g.
`esptool --chip esp32s3 write-flash 0x0 pixeldrift-<board>-v<version>-factory.bin`
The full image fills 0x0 up to the end of the app, so it also clears the NVS area (saved
Preferences). The LittleFS area with config.json and the profiles is past it and is kept.
