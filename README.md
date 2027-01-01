# AAP 0.4.27 — historical public rebuild

ESP-12F, 4 MiB, ST7789 240×240. For comparison only. Prefer the current stable release.
This snapshot backports the 0.4.33 per-device password to 0.4.27. No private header is needed.
Build with PlatformIO Core 6.1.19 using `pio run -e aap_ultra`. Web assets, where used, are prepacked.
On first use record the password shown for 30 seconds. Login is `aap`.
Existing public credentials in EEPROM are reused. Private credentials will change.
Hardware tests of the original version do not validate this rebuild. Factory OTA compatibility is unknown.
Back up settings and media before a downgrade. Never flash the source ZIP or a filesystem image.
