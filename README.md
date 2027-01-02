# GeekMagic SmallTV Ultra · AAP Firmware

**v0.5.0** · [Русский](README.ru.md) · [Changelog](CHANGELOG.md) · [Security](SECURITY.md)

A desktop clock, weather display and animated GIF player for the ESP-12F SmallTV Ultra. Set up the display from a phone or computer on your LAN. Playback runs on the device.

<p align="center"><img src="docs/screens/smalltv-clock.jpg" width="480" alt="SmallTV Ultra with the AAP clock and weather screen (mockup)"></p>

| Clock | 24 hours | Five days | Sun and Moon |
|:---:|:---:|:---:|:---:|
| ![Clock](docs/screens/clock-en.png) | ![24 hours](docs/screens/forecast-en.png) | ![Five days](docs/screens/daily-en.png) | ![Sun and Moon](docs/screens/sky-en.png) |

*240 × 240 renders from the firmware drawing code with sample data. The physical display may differ.*

## Choose what plays

| Screen | What you get |
|---|---|
| Calendar clock | Roman numerals, digital time, current weather, week and month progress |
| 24-hour charts | Temperature, precipitation probability, wind speed and local pressure in mmHg |
| Five-day forecast | Date, weekday, temperatures, precipitation, maximum wind speed and prevailing direction |
| Sun and Moon | Lunar phase and illumination, sunrise, sunset and three twilight levels in city time |
| GIF album | Up to 16 slots, limited by storage. Pick one slot or play the list in order |
| Auto carousel | Selected screens and one full pass through all occupied GIF slots |

The letters show where the wind comes from. The arrow follows the air. For example, **S ↑** means a southerly wind blowing north. Lunar phase and twilight times are approximate. A dash means the Sun does not cross that altitude on this date.

### Mobile controls

- **Display** — pick a mode and tap Apply.
- **Album** — choose one slot or the ordered playlist. Set 5–120 seconds for each GIF. In standalone album mode a single selected file loops continuously.
- **Carousel** — enable screens and set 5–120 seconds for each. The album plays its full selection using its own per-file durations.
- **Settings** — select the language, brightness, time zone and weather location. Diagnostics and storage controls are here too. To switch from Russian, choose **Настройки → Язык → English → Save settings**. City names stay as entered.
- **Update** — install firmware. Use trusted LAN HTTP. Shortcut and fullscreen support depend on the browser.

On the clock, wind speed is in m/s, humidity in percent and pressure in mmHg. The lunar screen shows the current quarter of the lunar cycle and the illuminated fraction.

### Album storage

The original 1000 KiB LittleFS region remains the default. A routine update requires no formatting. **Formatting at either capacity erases the entire album.** To expand, first download your GIFs using their slot links. In Settings → Album storage, select 2024 KiB, confirm erasure, format, then upload the GIFs again. Filesystem overhead and reserved space reduce usable capacity. Back up files before downgrading. Older OTA layouts may overwrite part of the expanded volume.

## Chasing 25 FPS

**14.06 → 24.83 FPS (+77%)** on a 240 × 240 test GIF. ESP8266, 160 MHz CPU, 40 MHz SPI. These are averages from individual runs on the device. Frame content and GIF delays affect playback speed.

| Version | Change | FPS |
|---|---|---:|
| 0.4.22 | Switched from packed 12-bit LZW parent indices to 16-bit entries when RAM allowed | 14.06 |
| 0.4.23 | Prepared the next pixels while SPI sent the previous batch | 17.71 |
| 0.4.24 | Batched up to four rows per transfer at the same SPI clock | 19.96 |
| 0.4.25 | Emitted short LZW sequences directly | 22.44 |
| 0.4.28 | Decoded long sequences in one pass without retracing prefixes | 23.56 |
| 0.4.29 | Unrolled 16 FIFO writes for full bursts | 24.35 |
| 0.4.30 | Replaced sleep with `yield()` in the last millisecond before the frame deadline | **24.83** |

**The last half FPS mattered.** Late frames dropped from 100 of 685 (14.6%) in 0.4.29 to 40 of 671 (6.0%) in 0.4.30. The GIF’s own delays stayed intact.

**What we dropped.** Our custom AAP files were larger than GIFs in testing. A 2 KiB read buffer showed no clear advantage. We kept standard GIFs and a 1 KiB buffer.

**Album playback.** In 0.4.31 we reused buffers across files and skipped the screen clear before an opaque full-screen first frame. Acceleration has been automatic since 0.4.32. Check `gif_avg_fps` in `/status.json` and `gap_ms` in `/perf.json` for the time between files.

## Release history

0.4.34 RC retains the original filesystem and a separate weather page. 0.5.0 groups settings and supports optional album expansion. Download the GIFs before downgrading.

| Version | Changes | FPS | Downloads |
|---|---|---:|---|
| 0.5.0 | Settings, per-item timing and optional LittleFS expansion | — | [GitHub](https://github.com/tlk888/GeekMagic-SmallTV-Ultra-AAP-Firmware/releases/tag/v0.5.0) · [GitVerse](https://gitverse.ru/tlk/GeekMagic-SmallTV-Ultra-AAP-Firmware/releases/tag/v0.5.0) |
| 0.4.34 RC | Weather, GIF editing and two languages | — | [GitHub](https://github.com/tlk888/GeekMagic-SmallTV-Ultra-AAP-Firmware/releases/tag/v0.4.34-rc.1) · [GitVerse](https://gitverse.ru/tlk/GeekMagic-SmallTV-Ultra-AAP-Firmware/releases/tag/v0.4.34-rc.1) |
| 0.4.33 | Automatic acceleration and full album rotation. | — | [GitHub](https://github.com/tlk888/GeekMagic-SmallTV-Ultra-AAP-Firmware/releases/tag/v0.4.33) · [GitVerse](https://gitverse.ru/tlk/GeekMagic-SmallTV-Ultra-AAP-Firmware/releases/tag/v0.4.33) |
| 0.4.30 | Experimental. Select Test FIFO 16 + deadline at /gif-cpu. Switching files may pause playback. | 24.83 | [GitHub](https://github.com/tlk888/GeekMagic-SmallTV-Ultra-AAP-Firmware/releases/tag/v0.4.30-public) · [GitVerse](https://gitverse.ru/tlk/GeekMagic-SmallTV-Ultra-AAP-Firmware/releases/tag/v0.4.30-public) |
| 0.4.27 | 1 KiB reads. Restores the wide dictionary when memory recovers. Measured in LZW 6 mode. | ≈22.5 | [GitHub](https://github.com/tlk888/GeekMagic-SmallTV-Ultra-AAP-Firmware/releases/tag/v0.4.27-public) · [GitVerse](https://gitverse.ru/tlk/GeekMagic-SmallTV-Ultra-AAP-Firmware/releases/tag/v0.4.27-public) |
| 0.4.24 | Up to four rows per SPI batch. GIF-only playback. Legacy AAP files no longer play. | 19.96 | [GitHub](https://github.com/tlk888/GeekMagic-SmallTV-Ultra-AAP-Firmware/releases/tag/v0.4.24-public) · [GitVerse](https://gitverse.ru/tlk/GeekMagic-SmallTV-Ultra-AAP-Firmware/releases/tag/v0.4.24-public) |
| 0.4.22 | Wide LZW dictionary when memory permits. Album uploads use 16 KiB chunks. | 14.06 | [GitHub](https://github.com/tlk888/GeekMagic-SmallTV-Ultra-AAP-Firmware/releases/tag/v0.4.22-public) · [GitVerse](https://gitverse.ru/tlk/GeekMagic-SmallTV-Ultra-AAP-Firmware/releases/tag/v0.4.22-public) |
| 0.3.4 | Clock and weather without GIF playback. Partial updates reduce the work per second-hand tick. | — | [GitHub](https://github.com/tlk888/GeekMagic-SmallTV-Ultra-AAP-Firmware/releases/tag/v0.3.4-public) · [GitVerse](https://gitverse.ru/tlk/GeekMagic-SmallTV-Ultra-AAP-Firmware/releases/tag/v0.3.4-public) |

## Before installing

Check the hardware first. This build targets an ESP8266 ESP-12F, 4 MiB flash and a 240 × 240 ST7789. Other SmallTV models may use incompatible hardware. Keep a working backup and a recovery plan. These instructions cover **existing AAP installations**. Compatibility with a factory updater is unverified. A failed boot may require serial recovery.

### Public OTA files

Use only files ending in **-public.bin.gz** or **-public.bin** from a matching release. Check the SHA-256 digest before flashing. The compressed file is smaller. Open \`/update\` on your device, upload one firmware file on stable power and verify \`/v.json\` after reboot. Never upload a filesystem image. In 0.4.34 the update page leaves playback running until upload or explicit service activation. Wait for flash confirmation after transfer. In 0.4.33, opening the update page pauses playback for up to five minutes. Use the resume button to leave early.

The public variant creates a device-specific password on its first start and displays it for 30 seconds. Save it. The username is **aap**. A public build uses its own password even when replacing a private build. The setup access point shows the password on the display. Keep the device on a trusted LAN. HTTP does not encrypt credentials.

### Build from source

Run from the root with Python 3.10+ and internet access on first use.

~~~powershell
python .\tools\build_aap.py
~~~

This builds a private image in \`dist/\`. Preserve \`include/aap_device.h\` for later builds. **Never share personal firmware files.** They include your password. For a distributable image, run \`python .\tools\build_aap.py --public\`. Only the separate \`dist/public/\` outputs are intended for releases. Neither command uploads to a device.

## Animation and diagnostics

Import an animated GIF or WebP in \`/album\`. Resize or crop in the browser. The device stores GIFs. Initializing LittleFS erases existing album files. The default square crop outputs 240 × 240. Use Fit to keep the whole frame. Drag either trim handle or type frame numbers. Previews pause during drag and resume after encoding. Hold Original in Color adjustments to compare. Smoothing softens edges and dithering helps gradients with limited palettes. Either can increase file size. Trim the clip, lower FPS or reduce colors to fit the 800 KiB limit and remaining storage.

Automatic decoding uses up to 160 MHz and SPI at 40 MHz. Single-pass LZW, FIFO bursts and deadline scheduling are automatic. Actual FPS depends on the source timing and frame complexity. Use \`/perf.json\` for timing and transitions, \`/status.json\` for memory, Wi-Fi and playback errors.

## Host checks

Use Node.js 20+ and Python. These tests do not require a device.

    python tools/pack_web.py
    node tools/test_album.js
    node tools/test_ui.js
    node tools/test_upload.js
    node tools/test_gif_only.js
    python tools/test_streams.py

## Hardware and third-party components

Target layout uses CS 15, DC 0, reset 2, backlight 5 and display rotation 2. See platformio.ini for ESP8266 and Adafruit dependencies. Weather data is provided by [Open-Meteo](https://open-meteo.com/). Glyph masks were rendered from locally installed Bahnschrift and Segoe UI Semibold fonts. No font files are included. Third-party components retain their own terms.

This repository is independent of GeekMagic. Original project code is licensed under the [MIT License](LICENSE).

[Contributing](CONTRIBUTING.md) | [Code of conduct](CODE_OF_CONDUCT.md) | [GitHub](https://github.com/tlk888/GeekMagic-SmallTV-Ultra-AAP-Firmware/releases) | [GitVerse](https://gitverse.ru/tlk/GeekMagic-SmallTV-Ultra-AAP-Firmware/releases)
