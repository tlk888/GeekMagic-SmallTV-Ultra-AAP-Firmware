# GeekMagic SmallTV Ultra AAP Custom Firmware

Unofficial firmware for the ESP-12F SmallTV Ultra with 4 MiB flash and a 240 x 240 ST7789 display. Check your board layout and recovery options before installing.

## 0.4.27

GIF reads use a fixed 1 KiB buffer. LZW 3 remains the default. When playback resumes with a compact dictionary, the player retries the wide dictionary between frames every three seconds if memory permits and the HTTP queue is idle. Check gif_promotions, gif_wide_dictionary and gif_lzw_short at /status.json. HTTP responses release their body after the last copied write while the socket waits for acknowledgement. Control release: 0.4.24.

## Features

- Analog calendar clock, day and month progress, NTP and weather.
- Local web controls, brightness and automatic screen carousel.
- Animated GIF and WebP import with browser-side cropping, scaling and palette reduction.
- Up to 16 animation slots subject to available LittleFS storage. GIF is the only playback format. Old files can be downloaded or removed manually.
- Firmware-only OTA and recovery mode. No computer needed for playback.

## Build

Use Python 3.10 or later with venv and an internet connection for the first build. Run from the repository root in PowerShell.

    python .\tools\build_aap.py

The script generates the browser assets, creates a virtual environment and installs PlatformIO. It checks firmware length, entry point, CRC and gzip round-trip before exporting BIN, BIN.GZ and SHA-256 files to dist/. It does not flash a device.

The first build creates **include/aap_device.h** with a random password. Preserve this private file for subsequent builds. The web username is **aap**. The device uses the same password for web access, setup AP and recovery OTA. Keep firmware binaries private since they contain the password. Use only a trusted LAN. HTTP Basic authentication does not encrypt traffic.

## Updating an existing AAP installation

Keep a known working image and its password. Use stable power. Open /update on the device, select the newly validated .bin.gz with a compatible AAP updater, and wait for confirmation. Never select a filesystem image. Verify /v.json after reboot. Stock firmware compatibility is not guaranteed. If the device can no longer boot or reach Wi-Fi, serial recovery may be necessary.

## Animation checks

Open /album after a full refresh. Select an empty slot. The browser sends 16 KiB parts and confirms the final save separately. Initialization erases the filesystem. Use /status.json to compare animation_format, gif_avg_fps, gif_period_ms, gif_wide_dictionary, free_heap and gif_failures. Start with the same GIF and 240 px for a fair comparison. Try 216 px if needed. Frame rate depends on the source.

## Host checks

Use Node.js 20+ and Python. These tests do not require a device.

    python tools/pack_web.py
    node tools/test_upload.js
    node tools/test_gif_only.js
    python tools/test_streams.py

## Hardware and third-party components

Target layout uses CS 15, DC 0, reset 2, backlight 5 and display rotation 2. See platformio.ini for ESP8266 and Adafruit dependencies. Weather data is provided by [Open-Meteo](https://open-meteo.com/). Glyph masks were rendered from locally installed Bahnschrift and Segoe UI Semibold fonts. No font files are included. Third-party components retain their own terms.

This repository is independent of GeekMagic. No project license has been selected.
