# Changelog

## 0.4.24 (candidate)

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
