# Changelog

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
