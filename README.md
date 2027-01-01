# GeekMagic SmallTV Ultra · AAP Firmware

**v0.4.33** · [Русский](README.ru.md) · [Changelog](CHANGELOG.md) · [Security](SECURITY.md)

A desktop clock, weather display and animated GIF player for the ESP-12F SmallTV Ultra. Set up the display from a phone or computer on your LAN. Playback runs on the device.

<p align="center"><img src="docs/screens/smalltv-clock.jpg" width="480" alt="SmallTV Ultra with the AAP clock and weather screen (mockup)"></p>

| Clock / Часы | Forecast / Прогноз | System / Система |
|:---:|:---:|:---:|
| ![Clock](docs/screens/clock.png) | ![Forecast](docs/screens/forecast.png) | ![System](docs/screens/system.png) |

*240 × 240 renders from the firmware drawing code with sample data. The physical display may differ.*

## Choose what plays

| Screen | What you get |
|---|---|
| Calendar clock | Roman numerals, digital time, current weather, week and month progress |
| Forecast | Hourly temperature and precipitation, five-day outlook, sunrise and sunset |
| GIF album | Up to 16 slots, limited by storage. Pick one slot or play the list in order |
| Auto carousel | Selected screens and one full pass through all occupied GIF slots |

In **GIF & carousel**, choose **Playlist (slot order)**. With two GIFs selected for playback, a full cycle can be clock → forecast → GIF 1 → GIF 2 → clock. **Seconds per GIF** controls each file. **Seconds per screen** controls the other screens and a fixed GIF slot.

## Before installing

Check the hardware first. This build targets an ESP8266 ESP-12F, 4 MiB flash and a 240 × 240 ST7789. Other SmallTV models may use incompatible hardware. Keep a working backup and a recovery plan. These instructions cover **existing AAP installations**. Compatibility with a factory updater is unverified. A failed boot may require serial recovery.

### Public OTA files

Use only files ending in **-public.bin.gz** or **-public.bin** from a matching release. Check the SHA-256 digest before flashing. The compressed file is smaller. Open \`/update\` on your device, upload one firmware file on stable power and verify \`/v.json\` after reboot. Never upload a filesystem image. In 0.4.33, opening the update page pauses playback for up to five minutes. Use the resume button to leave early.

The public variant creates a device-specific password on its first start and displays it for 30 seconds. Save it. The username is **aap**. A public build uses its own password even when replacing a private build. The setup access point shows the password on the display. Keep the device on a trusted LAN. HTTP does not encrypt credentials.

### Build from source

Run from the root with Python 3.10+ and internet access on first use.

~~~powershell
python .\tools\build_aap.py
~~~

This builds a private image in \`dist/\`. Preserve \`include/aap_device.h\` for later builds. **Never share personal firmware files.** They include your password. For a distributable image, run \`python .\tools\build_aap.py --public\`. Only the separate \`dist/public/\` outputs are intended for releases. Neither command uploads to a device.

## Animation and diagnostics

Import an animated GIF or WebP in \`/album\`. Resize or crop in the browser. The device stores GIFs. Initializing LittleFS erases existing album files. Start with 240 px and reduce the size if needed.

Automatic decoding uses up to 160 MHz and SPI at 40 MHz. Single-pass LZW, FIFO bursts and deadline scheduling are automatic. Actual FPS depends on the source timing and frame complexity. Use \`/perf.json\` for timing and transitions, \`/status.json\` for memory, Wi-Fi and playback errors.

## Host checks

Use Node.js 20+ and Python. These tests do not require a device.

    python tools/pack_web.py
    node tools/test_upload.js
    node tools/test_gif_only.js
    python tools/test_streams.py

## Hardware and third-party components

Target layout uses CS 15, DC 0, reset 2, backlight 5 and display rotation 2. See platformio.ini for ESP8266 and Adafruit dependencies. Weather data is provided by [Open-Meteo](https://open-meteo.com/). Glyph masks were rendered from locally installed Bahnschrift and Segoe UI Semibold fonts. No font files are included. Third-party components retain their own terms.

This repository is independent of GeekMagic. Original project code is licensed under the [MIT License](LICENSE).

[Contributing](CONTRIBUTING.md) | [Code of conduct](CODE_OF_CONDUCT.md) | [GitHub](https://github.com/tlk888/GeekMagic-SmallTV-Ultra-AAP-Firmware/releases) | [GitVerse](https://gitverse.ru/tlk/GeekMagic-SmallTV-Ultra-AAP-Firmware/releases)
