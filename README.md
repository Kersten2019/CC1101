# CC1101 RF Studio – 0.1.0-alpha.1

LilyGO T-Embed CC1101, PlatformIO / Arduino. Portrait 170x320, 433.92 MHz radio initialization (standby only), no SD.

## First boot
Back up existing firmware and data: this changes the partition table. The provision environment permits LittleFS formatting on mount failure. Use only for initial setup.

```sh
pio run -e provision
pio run -e provision -t upload
pio device monitor -b 115200
```
Turn encoder to WLAN screen. Join the displayed access point with the displayed password. Open http://192.168.4.1 (or displayed IP). Login admin with the same password. Password changes on reboot. Local HTTP only; do not expose to Internet. Test storage with dummy files.

## OTA
Build regular environment with `pio run -e T_Embed_CC1101`; upload `.pio/build/T_Embed_CC1101/firmware.bin` in web UI. Verify data survives. Regular environment does not format on mount failure. Rollback and signed images not implemented. Build and hardware tests pending. Rotation 0 is provisional (2 if upside down). WiFi client, battery, RF capture, scanner and transmission pending. SD CS held high; electrical shorts need repair.

Hardware reference: https://github.com/Xinyuan-LilyGO/T-Embed-CC1101 (examples/utilities.h and original board manifest).
