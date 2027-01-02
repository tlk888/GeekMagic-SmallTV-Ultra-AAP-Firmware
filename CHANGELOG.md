# Changelog

## 0.5.0

- Five mobile tabs with inline icons. Settings groups diagnostics, language, brightness, time zone, weather and album storage.
- Each GIF and carousel screen has its own duration. A complete album selection occupies one carousel turn.
- Optional destructive LittleFS reformat at 1000 or 2024 KiB. Existing devices default to the old region. The build verifies the OTA boundary and EEPROM address.
- Clock wind speed is centred against the arrow and bearing together. Charts use spaced ranges. Sun and Moon shows the lunar quarter and larger rise and set times.
## 0.4.34 RC (v0.4.34-rc.1)

- This snapshot has separate Display and Weather tabs and the original 1000 KiB filesystem.
- Browser previews pause during drag. Smooth edges, brightness, contrast, saturation, warmth and hue are applied before GIF palette reduction.

- Light blue mobile dashboard. Album defaults to square crop at 240 × 240, with optional ordered dithering and dual trim handles linked to frame numbers. Oversize clips require explicit editing.
- Wind arrows follow the airflow on the clock and in the forecast. Compass labels identify the source (S ↑, NW ↘).

- The clock shows wind direction, speed, humidity, local pressure in mmHg and the daily temperature range. Month length is on the right.
- Hourly charts pair temperature with precipitation probability and wind with pressure. Five-day rows include weekdays, dominant wind direction and maximum speed.
- Sun & Moon shows local rise and set times, three twilight levels and approximate lunar illumination. Select new screens in Album to include them in an existing carousel.
- The mobile UI includes home-screen icons, a manifest and a fullscreen control on supported browsers. Direct LAN HTTP only. Installation depends on the browser.
- GIF and animated WebP editing includes frame trimming, frame-rate limiting, speed adjustment, white square crop, encoded preview and estimated storage after upload.
- OTA shows transfer progress separately from the firmware acknowledgement.

- Opening /update leaves the carousel running. Service mode starts on firmware upload or through the explicit ArduinoOTA button.

## 0.4.33

Public distribution builds support a device-generated password. Private builds keep the existing header.

Auto carousel plays all occupied GIF slots once in ascending order before returning to other screens. Seconds per GIF controls each playlist item. Seconds per screen controls the other screens and a fixed GIF selection. A GIF-only carousel loops continuously.

## 0.4.32

The dial, streamed text and large solid fills on all screens use the shared FIFO 16 path for full bursts. GIF acceleration is automatic. CPU speed rises to 160 MHz during decoding and returns to the previous speed afterwards. Eligible opaque frames use grouped SPI transfers, single-pass LZW with the wide dictionary, and unrolled FIFO writes. The compact dictionary remains available under memory pressure. Deadline scheduling and album transition optimizations are enabled at startup. The old /gif-cpu bookmark opens the dashboard. Use /perf.json and /status.json for diagnostics.

## 0.4.31 (experimental)

Automatic GIF rotation finishes the current frame, looks up the next slot in advance and reuses decoder buffers. Full-screen opaque first frames replace the previous image without clearing the display. /perf.json reports changes, gap_ms and max_gap_ms between completed frames across file changes, including the first frame of the new file.

## 0.4.30 (experimental)

Compare Single-pass + FIFO 16 (0.4.29) with Test FIFO 16 + deadline at /gif-cpu on the same animation. The test yields instead of sleeping during the last millisecond before a frame or when overdue. It preserves the GIF delay and continues to service HTTP. Check deadline and fifo16 in /perf.json. Reboot restores the original defaults.

## 0.4.29 (experimental)

Select Test single-pass + FIFO 16 under /gif-cpu. Compare against Single-pass LZW (0.4.28) on the same GIF. The optional path unrolls 16 FIFO writes for aligned full bursts only. Boot settings and SPI clock are unchanged. /perf.json reports fifo16 (requested), wifi_at_ms, sync_start_ms and ntp_at_ms (first events since boot, zero if pending) and observed wifi_drops.

## 0.4.28 (experimental)

Select Test single-pass LZW at /gif-cpu to try decoding long phrases without retracing their prefixes. Compare gif_single_pass, gif_wide_dictionary, gif_long_phrases and gif_avg_fps on the same animation. LZW 3 remains the boot default.

## 0.4.27

GIF reads use a fixed 1 KiB buffer. LZW 3 remains the default. When playback resumes with a compact dictionary, the player retries the wide dictionary between frames every three seconds if memory permits and the HTTP queue is idle. Check gif_promotions, gif_wide_dictionary and gif_lzw_short at /status.json. HTTP responses release their body after the last copied write while the socket waits for acknowledgement.

## 0.4.26 (experimental)

GIF playback defaults to LZW 3 with 1 KiB reads. Use /gif-cpu to test LZW 6, 2 KiB reads or both until reboot. Compare the same GIF and check gif_read_bytes for actual capacity, gif_lzw_extended for the requested decoder and gif_long_phrases for accelerated 4-6 pixel sequences in the last frame. Low memory can force 1 KiB reads. The control release remains 0.4.24.

## 0.4.25 (experimental)

- Optional direct output for short LZW phrases. Compare Test LZW + SPI x4 with the baseline at /gif-cpu. Hardware speed is not yet verified.

## 0.4.24 (control release)

- Test result on one 240 x 240 GIF at 160 MHz with SPI x4: 19.96 FPS. Performance depends on content.

- GIF-only playback and export. Existing obsolete files remain available for manual download or deletion.
- Shared SPI burst writer for clock, weather labels and opaque GIFs. Up to four GIF rows per batch with 32 pixels per full transfer. Select synchronous or single-row operation at /gif-cpu.

## 0.4.23

- Session-only opt-in SPI overlap for opaque, non-interlaced GIF rows at least 96 pixels wide. Use /gif-cpu to test. Normal 160 MHz or a reboot restores synchronous SPI. Tested on one 240 x 240 GIF at 160 MHz.

## 0.4.22

- GIF output by default, optional 216 px and existing AAP choices.
- Direct 16-bit LZW parent table when heap permits, with 12-bit fallback. Unchanged SPI output.
- Album uploads use sequential 16 KiB parts, duplicate acknowledgement and final validation. Refresh the browser editor after upgrading.
- Keep the device password in a private local header. Keep the header and firmware out of public releases.

## 0.4.21

AAP2 packed indices and adjustable palette limits.

## 0.4.19 and 0.4.20

AAP1 playback, 16 slots and browser-side file size comparison.
