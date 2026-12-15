# T-Embedded CC1101 – 0.1.0-alpha.5

LilyGO T-Embed CC1101, PlatformIO / Arduino. Portrait 170x320, 433.92 MHz radio initialization (standby only), no SD.

## First boot
Back up existing firmware and data: initial USB provisioning changes the partition table. The provision environment permits LittleFS formatting on mount failure. Use only for initial setup.

```sh
pio run -e provision
pio run -e provision -t upload
pio device monitor -b 115200
```

## WLAN
On first boot join the open CC1101-Setup-* access point. Open http://192.168.4.1 if captive portal does not open. Select a 2.4 GHz network or enter SSID manually, enter its password. No setup code is required. Any client connected to the open setup AP can configure Wi-Fi; use only in a trusted environment. Credentials are tested before saving to NVS namespace rfstudio. LittleFS /config/wifi.conf stores non-secret metadata only. After reboot connect to the home network and use displayed IP or http://cc1101.local (mDNS support required). Admin login uses the persistent password shown on display. Hold USER button during boot to force setup, or setup starts after connection failure. Setup disables file management and OTA. Open AP and HTTP are not encrypted; use only in a trusted environment. WPA-Enterprise unsupported.

## OTA
Build regular environment with `pio run -e T_Embed_CC1101`; upload `.pio/build/T_Embed_CC1101/firmware.bin` in web UI. Verify data survives. Regular environment does not format on mount failure. Rollback and signed images not implemented. Alpha.5 build and hardware tests pending. Rotation 2, eight-item scrollable menu; Files, WLAN / OTA and System status have active detail screens. Battery, RF capture, scanner and transmission pending. SD CS held high; electrical shorts need repair.

Hardware reference: https://github.com/Xinyuan-LilyGO/T-Embed-CC1101 (examples/utilities.h and original board manifest).
