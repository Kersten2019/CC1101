# T-Embedded CC1101 – 0.6.0-alpha.10

LilyGO T-Embed CC1101, PlatformIO / Arduino. Portrait 170x320, 433.92 MHz radio initialization and receive-only RSSI scanner, no SD.

## First boot
Back up existing firmware and data: initial USB provisioning changes the partition table. Only one PlatformIO environment is used. LittleFS never formats automatically. If mounting fails, open the Web UI, choose LittleFS / Dateimanager and click LittleFS initialisieren. This explicit action may erase existing LittleFS contents, but leaves NVS and firmware intact. The button is only available when mounting failed. The dashboard has separate OTA, file manager and system pages.

```sh
pio run
pio run -t upload
pio device monitor -b 115200
```

## WLAN
On first boot join the open CC1101-Setup-* access point. Open http://192.168.4.1 if captive portal does not open. Click the WLAN scan button to discover networks, then select a 2.4 GHz network or enter SSID manually, enter its password. No setup code is required. Any client connected to the open setup AP can configure Wi-Fi; use only in a trusted environment. Credentials are tested before saving to NVS namespace rfstudio. LittleFS /config/wifi.conf stores non-secret metadata only. After reboot connect to the home network and use displayed IP or http://cc1101.local (mDNS support required). The Web UI requires no login. Any client with network access can manage files and upload firmware; keep the device on a trusted isolated LAN and never expose it to the Internet. Wi-Fi credentials remain in NVS. A per-boot form token remains for write requests. Hold USER button during boot to force setup, or setup starts after connection failure. Setup disables file management and OTA. Open AP and HTTP are not encrypted; use only in a trusted environment. WPA-Enterprise unsupported.

## OTA
Build regular environment with `pio run -e T_Embed_CC1101`; upload `.pio/build/T_Embed_CC1101/firmware.bin` in web UI. Verify data survives. Regular environment does not format on mount failure. Rollback and signed images not implemented. Alpha.1 build and hardware tests pending. Rotation 2, eight-item scrollable menu; Files, WLAN / OTA and System status have active detail screens. Battery, RF capture and transmission pending. SD CS held high; electrical shorts need repair.

Hardware reference: https://github.com/Xinyuan-LilyGO/T-Embed-CC1101 (examples/utilities.h and original board manifest).

## Build metadata
PlatformIO pre-build script generates Git branch, commit, dirty state and local build timestamp (with UTC offset) in the build directory. System page and serial boot log report the actual installed image metadata, reset reason, chip, CPU, flash, PSRAM, running OTA partition and IDF version. Git metadata falls back to unknown without Git. All administration subpages have explicit home buttons.

## Live log
Web UI Live-Konsole polls a bounded 100-line RAM ring buffer every two seconds, with pause and text download. Logs are also printed to USB serial, cleared on reboot, and never written to flash. Only application logger events are captured; framework logs are not intercepted. The embedded SVG favicon is independent of LittleFS.

## Hardware modules
Display owns TFT initialization and menu rendering; Radio owns the CC1101 and its SPI instance, RF switch setup and initial standby. main.cpp retains power and shared chip-select initialization, encoder handling and application orchestration. Scanner uses direct receive mode for live RSSI.

## Encoder RGB
Eight WS2812 LEDs on GPIO14. Settings provides ten static colors, off and rotating rainbow, brightness 0–100% in 5% steps. Click to edit, turn for live preview, click to save to NVS. Default rainbow at 25%. Animation uses millis without delay; synchronous web operations may interrupt it.

## Frequency scanner
Receive-only sweep 433.050–434.790 MHz, nominal 25 kHz spacing with a final shorter step to the upper endpoint (71 bins). 58 kHz requested RX bandwidth; 8 ms settling and three RSSI readings at 3 ms intervals per bin. Peak is the strongest sampled RSSI, not a decoded carrier frequency. Start/stop, reset peak, back; leaving returns radio to standby and restores default tuning. Scanner buffer is reusable for future spectrum view. No file export yet. Hardware/build verification pending.

## Spectrum
Same receive-only sweep engine as Scanner. Latest RSSI per bin (green), maximum since reset (yellow), fixed -120 to -20 dBm plot, 250 ms redraw using a 170x220 RGB565 sprite (~75 KiB RAM). Start/stop, reset max-hold, back. Sequential measurements, not simultaneous FFT. Build and hardware tests pending.

## Scan profiles
Scanner and Spectrum share the NVS profile (rfscan/profile): Breit 433.050–434.790 MHz, Schmal 433.720–434.120 MHz, Fokus 433.820–434.020 MHz, Fest 433.920 MHz. Select Profil and press to cycle; changing profile stops reception and clears measurements. Fixed mode tunes once and continuously samples RSSI; no sweep count. Build and hardware tests pending.

## Changelog / Fortschritt
- 2026-12-25 (0.5.0-alpha.1): Separate RAW-Auswertung im Webinterface. Nach Messende lädt der Browser das vorhandene RAW-CSV und quantisiert die gemessenen Pegelintervalle mit einstellbarer Symbolzeit (Vorgabe 400 µs aus der URH-Referenz, optional experimentelle Schätzung) und Pausengrenze (Vorgabe 8 Symbole). Alternierende Präambeln ab 12 Bit, explizit gemessene LOW-Pausen und nachfolgende BIN-/HEX-Bitfolgen werden getrennt dargestellt; HEX rechts auf volle Stellen ergänzt, exakte Bitlänge erhalten. Kein Auffüllen von RMT-Blocklücken, keine Protokollvalidierung. Wiederholungen werden in der Anzeige gruppiert, einzelne Zeitinformationen bleiben im Browser-RAM verfügbar. Keine dauerhafte Speicherung; keine Änderungen an der Erfassung oder TFT-Anzeige. JavaScript-Tests: `node tests/raw_analysis.test.js`; erfolgreiche Ausführung. PlatformIO (`pio run`) und Hardwaretest noch ausstehend.

- 2026-12-25 (0.5.0-alpha.2): RAW-Auswertung mit umschaltbarer Ansicht (passende Präambel, beliebige Präambel, alle Signalabschnitte), konfigurierbarer Präambellänge (23 Bit als Messvorgabe), Pausendauer in µs und Symbolzeiten, Kennzeichnung von Abschnitten ohne gemessene Endpause und gemessener Zyklusdauer zwischen direkt zusammenhängenden gleichartigen Präambeln im selben RMT-Block. Keine Überbrückung von Messlücken, keine Ergänzung fehlender Bits, keine Protokollvalidierung. Filter wirkt ausschließlich auf die Anzeige; RAW-Daten bleiben unverändert. JavaScript-Tests einschließlich Filter, Anzeige, Zyklus und Blockgrenzen bestanden. Firmware-Build und Hardwaretest durch Anwender ausstehend.

- 2026-12-25 (0.5.0-alpha.3): Browserbasierte RAW-Pulsdiagnose: Histogramm aller HIGH-/LOW-Intervalle einschließlich Überlaufklasse, Median und mittlere 50 % der zur gewählten Symbolzeit passenden Einzelintervalle, Anteil passender Pulse ohne separat erfasste LOW-Pausen und mittlere absolute Pulsabweichung. Einstellbare Pulstoleranz 5–49 % einer Symbolzeit (Vorgabe 25 %); je dargestellter Gruppe passende Pulse, mittlere/maximale Abweichung und Abbrüche an nicht passenden Pulsen. Der Median ist keine unabhängige Protokoll- oder Symbolzeiterkennung; Fremdsignale können ihn beeinflussen. Keine automatische Übernahme der Statistik, keine Änderung an Empfangshardware, RMT oder TFT. JavaScript-Tests bestanden; Firmware-Build und Hardwaretest durch Anwender ausstehend.

- 2026-12-25 (0.6.0-alpha.1): Versioniertes RFS-Dateiformat für RAW-Messungen ([Formatspezifikation](docs/rfs-format.md)). Nach Stopp und Auswertung kann der Anwender einen Anzeigenamen vergeben und die aktuelle Aufnahme in LittleFS sichern. Speicherung mit eindeutiger ID, originalen Puls- und Blockdaten, Aufnahmeparametern und Analysekonfiguration, CRC32 und verifiziertem temporärem Schreiben vor Umbenennung. Aufnahme-ID verhindert Speichern einer zwischenzeitlich geänderten Aufnahme. Vorhandener Dateimanager zeigt den Namen aus dem Header und erlaubt Download/Löschen. Keine Neuberechnung oder Duplizierung der Analyseergebnisse in der Datei, kein Laden der gespeicherten Signale in RAM und keine Sendefunktion. Empfangsparameter und TFT unverändert. JavaScript- und portable Format-Tests bestanden; Firmware-Build/LittleFS-Hardwaretest durch Anwender ausstehend.

- 2026-12-25 (0.6.0-alpha.2): Lesbare RFS-Dateinamen aus dem Anzeigenamen, Leerzeichen als Unterstrich, deutsche Umlaute umgeschrieben, Kollisionssuffix `_2` usw.; die interne ID im Dateiheader bleibt unverändert. Im Dateimanager kann eine vorhandene RFS-Datei nach CRC-Prüfung explizit umbenannt werden. Kein Überschreiben bestehender Dateien. Portabler Dateiformat-/Namens-Test bestanden; Firmware-Build und LittleFS-Hardwaretest ausstehend.

- 2026-12-25 (0.6.0-alpha.3): RFS v2 mit separatem kompaktem Analysebereich (je beobachteter Bitfolge und Präambel eine Gruppe, exakte Bitlänge/HEX, Wiederholungszahlen und gemessene Zeitbereiche) und optionalem vollständigem RAW-Archiv. Browser speichert Analyse der gewählten Ansicht, standardmäßig mit RAW. Keine Ergänzung fehlender Daten, keine Protokollvalidierung. Dateimanager zeigt Version, RAW-Verfügbarkeit und gespeicherte Analyse nach CRC-Prüfung; RFS-v1-Metadaten bleiben lesbar, Dateien unverändert. Beschränkung auf 64 Analysegruppen/12 KiB, bei Überschreitung expliziter Fehler. JavaScript- und portable Format-Tests bestanden. Kein Boot-RAM-Index, kein TX; Firmware-Build und LittleFS-Hardwaretest durch Anwender ausstehend.

- 2026-12-25 (0.6.0-alpha.4): Dynamisches Menü Fernbedienungen mit alphabetischem RFS-Metadatenindex im RAM (bis 128 Einträge), beim Start aus LittleFS und nach Speichern, Import, Umbenennen oder Löschen aktualisiert. Anzeige von Name, Frequenz, Modulation, RFS-Version, RAW-Verfügbarkeit, Pulszahl und Analysegröße; Auswahl und Zurück per Encoder. Kein Laden der RAW-/Analyse-Nutzdaten beim Boot, vollständige CRC-Prüfung weiterhin beim Lesen der Analyse. Keine Sendefunktion. Index-Refresh erfolgt außerhalb aktiver RF-Aufnahmen. Portabler Navigationstest; Firmware-Build und Hardwaretest ausstehend.

- 2026-12-25 (0.6.0-alpha.5): HF-Timingtest im Signal-Detailmenü. Die gespeicherte Symbolzeit wird für acht fest definierte HIGH/LOW-Testpaare bei 433,92 MHz und niedriger Ausgangsleistung (-30 dBm) verwendet. Keine Übertragung von Aufnahmen oder Nutzdaten. Kein WLAN-TX-Endpunkt, kein automatisches Wiederholen. Nur bei gestopptem Scanner und Sniffer; RMT-TX mit 1 us Auflösung, danach Standby. Portabler Timingtest; Firmware-Build und HF-Hardwaretest ausstehend.

- 2026-12-25 (0.6.0-alpha.6): HF-Timingtest mit fünf identischen fest definierten Testblöcken (je acht HIGH/LOW-Paare), 200 ms Mindestpause im Standby und -10 dBm Ausgangsleistung. Logmeldungen für Start, einzelne Blöcke und Ende inkl. Rückgabecode; nominell 832 ms bei 400 us Symbolzeit, zusätzlich Umschalt- und Log-Zeit. Keine Änderung des Empfangs oder RFS-Formats, keine Übertragung aufgezeichneter Nutzdaten. Portabler Test bestanden; Firmware-Build und HF-Hardwaretest ausstehend.

- 2026-12-26 (0.6.0-alpha.7): Separater synthetischer OOK-Referenztest mit fixer Symbolzeit 400 us, 15 alternierenden Präambelbits, 4400 us LOW, 21 synthetischen Datenbits (HEX 9BA338 mit drei Padding-Bits) und 6400 us LOW. Drei zusammenhängende Referenzzyklen je Block, drei Blöcke mit 200 ms Standby-Pause; 25,2 ms je Zyklus, -10 dBm. Kein Zugriff auf Nutzdaten der RFS-Datei; bisheriger Timingtest und Empfang unverändert. Softwaretests für Timing und RAW-Analyse; Hardwaretest ausstehend.

- 2026-12-26 (0.6.0-alpha.8): CRC32-Prüfung aller aufgenommenen Katalogeinträge beim Start und nach Dateiverwaltungsänderungen; bis 256 KiB PSRAM-Cache für kompakte Analysegruppen, keine RAW-Nutzdaten im RAM-Index. Bei Cachelimit weiterhin geprüfte Metadaten und Gesamtstatistik, Analyse im WebIF verfügbar. TFT zeigt Gruppen, Bitlänge und Zahl strukturell begrenzter Beobachtungen (Präambel und Endpause, keine Protokollvalidierung), HEX/BIN weiterhin nur WebIF. Beide feste HF-Testfunktionen jetzt unter eigenem Menüpunkt HF-Diagnose, jeweils 400 us. RFS-Dateiformat unverändert; portable Tests, Firmware-Build und Hardwaretest ausstehend.

- 2026-12-26 (0.6.0-alpha.9): Build-Korrektur in main.cpp (überzählige schließende Klammer im Encoder-Diagnosezweig entfernt). Host-Syntaxprüfung mit Arduino-Stubs und fünf portable Tests bestanden; tatsächlicher ESP32-Build ausstehend.

- 2026-12-27 (0.6.0-alpha.10): Ausgangsleistung der beiden festen HF-Diagnosetests von -10 auf 0 dBm erhöht (nominell 1 mW). TFT-Anzeige und portabler Timingtest an die gemeinsame Leistungskonstante angepasst. Signalform, Frequenz, Pausen und Empfang unverändert. Kein Senden gespeicherter Nutzdaten. Portabler Timingtest bestanden; ESP32-Firmware-Build und HF-Hardwaretest ausstehend.
