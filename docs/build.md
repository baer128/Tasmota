# Basisbuild für T-Motor

Dieser Build enthält noch keinen eigenen Motor- oder Futterautomaten-Treiber.
Kein Flashen vor Hardwareabgleich und Prüfung des EN-Signals bei Reset/Boot.

Der zusätzliche Compile-/Link-Test `tmotor-compat` ist separat in
[stepper-compatibility.md](stepper-compatibility.md) beschrieben. Er verändert
die Feature-Auswahl der Basis-Environments nicht.

Der gesperrte Adapter-Prototyp wird mit
`./tools/build-tmotor.sh -e tasmota32-tmotor-stepper` gebaut; siehe
[stepper-adapter.md](stepper-adapter.md). Hosttests: `./tools/test-stepper.sh`.

Der aktuelle universelle und ausdrücklich bewegungsfähige TMC2209-Treiber wird
mit `./tools/build-tmotor.sh -e tasmota32-tmc2209` gebaut. Voraussetzungen,
GPIO-Migration und Sicherheitsverhalten stehen in [tmc2209.md](tmc2209.md).
Der zusätzliche generische Kompatibilitätsbuild heißt `tasmota32c3-tmc2209`.
Es verwendet unverändert dasselbe Board-/Partitions-/Safeboot-Layout.

## Einrichtung und Befehle

Python 3.14 wurde auf dem Entwicklungsrechner verwendet. PlatformIO Core 6.2.0
ist nötig: Die zum Release gehörende Plattform lehnt Core 6.1.19 ab.

```sh
python3 -m venv "$HOME/.local/share/tasmota-build-venv"
"$HOME/.local/share/tasmota-build-venv/bin/pip" install -r requirements-build.txt
./tools/build-tmotor.sh -e tmotor-base
./tools/build-tmotor.sh -e tmotor-base-debug
```

Der Wrapper setzt `PLATFORMIO_CORE_DIR` auf
`~/.local/share/tasmota-platformio`. Damit liegen auch Compiler, Frameworks und
Hilfsumgebungen getrennt von `~/.platformio` und der VS-Codium-Installation.
Alternative Pfade sind über `TMOTOR_BUILD_VENV` und `TMOTOR_PIO_CORE_DIR` möglich.
Der Wrapper verändert keine Editor-Einstellungen und startet weder Flashen noch
Pushen, solange nur die oben dokumentierten Buildbefehle benutzt werden.

Historie: Der erste Build vor Einführung dieses Wrappers nutzte `~/.platformio`.
Das Upstream-Installationsskript stellte dort einen Python-Konflikt (3.13/3.14)
fest und erstellte dessen `penv` neu. Dieser bereits erfolgte Eingriff wird nicht
verschwiegen; alle weiteren Builds verwenden den getrennten Core-Pfad.

VS Codium: Projektordner öffnen und im integrierten Terminal die Wrapper-Befehle
oben verwenden. Die gewöhnlichen PlatformIO-Build-Schaltflächen übernehmen den
isolierten Core-Pfad nicht automatisch. Die persönliche Editor-Konfiguration
wird nicht verändert; der Wrapper ist der geprüfte Buildweg.

## Projektdateien und Funktionsauswahl

- `platformio_override.ini`: Standard-Environment.
- `platformio_tasmota_cenv.ini`: Release- und Debug-Environment, abgeleitet vom
  unveränderten `env:tasmota32_base`, ohne `FIRMWARE_TASMOTA32`-Vollausstattung.
- `tasmota/user_config_override.h`: nur bei `TMOTOR_BASE_BUILD` aktive Auswahl.
- `requirements-build.txt`: festgelegte PlatformIO-Version.

Die drei Override-Dateien werden trotz Upstreams Ignore-Regeln gezielt versioniert.
Keine Upstream-Builddatei wird ersetzt. Keine Zugangsdaten oder MQTT-Topics sind
fest einkodiert. Die OTA-Download-URL ist leer; Updates müssen bewusst auf eine
passende eigene Firmware zeigen.

Erhalten: WLAN/Konfigurations-AP, MQTT, Webserver, OTA, Timer, Rules, GPIO/Tasten,
Berry, I²C, DS18B20, BMP-/BME280-Familie, SHT3x und universeller Displaytreiber. Entfernt über Build-Schalter:
unter anderem A4988, IR, WS2812/Licht, Sonoff-RF, diverse Dimmer/Tuya-Geräte,
Energiemessung und Alexa-Emulation. Keine Motor-GPIOs oder Bewegungsregeln.

Das OLED benötigt später einen geprüften 64x32-Displaydeskriptor und eine am
Board bestätigte I²C-Adresse. Kompilierter Displaycode beweist keinen Displaytest.

## Flash und OTA

Vorläufiges Kompilierziel: klassischer ESP32, 4 MiB Flash, DIO, 40 MHz Flash,
160 MHz CPU, ohne PSRAM-Prüfung. Flashgröße/Chip am Kit noch verifizieren.
Upstreams Layout `partitions/esp32_partition_app2880k_fs320k.csv` bleibt erhalten:

| Bereich | Offset | Größe |
| --- | --- | --- |
| NVS | 0x9000 | 20 KiB |
| OTA-Metadaten | 0xE000 | 8 KiB |
| Safeboot | 0x10000 | 832 KiB |
| Anwendung | 0xE0000 | 2880 KiB |
| Dateisystem | 0x3B0000 | 320 KiB |

OTA verwendet Tasmotas Safeboot-Verfahren, nicht zwei gleich große App-Slots.
Safeboot, App-Größe und Laufzeit-OTA müssen vor Freigabe gemeinsam geprüft werden.
Debug-Firmware ist ein Diagnoseartefakt, keine automatisch freigegebene OTA-Version.

## Prüfergebnisse

Geprüft am 17.12.2026 mit Python 3.14.10, PlatformIO 6.2.0,
Tasmota-Plattform 2026.12.50, Arduino-ESP32 3.3.12+sha.e9beae0f und
Xtensa-Compiler 15.3.0+20261030. Beide finalen Environments liefen über den Wrapper.

| Environment | Ergebnis | Flash laut PIO | Statisches RAM |
| --- | --- | --- | --- |
| `tmotor-base` | SUCCESS | 1.395.962 / 2.949.120 Bytes (47,3 %) | 60.316 Bytes |
| `tmotor-base-debug` | SUCCESS | 1.562.442 / 2.949.120 Bytes (53,0 %) | 60.924 Bytes |

Die gepaddeten BIN-Dateien und SHA-256-Werte stehen in
[build-results.json](build-results.json). Artefakte liegen lokal unter
`build_output/firmware/`, vollständige Logs unter `build_output/logs/` (nicht
versioniert). Auch Factory-Binaries wurden erzeugt, aber nicht geflasht.

Verlauf und Grenzen:

- Core 6.1.19 wurde von der Plattform vor der Kompilierung abgelehnt.
- Der erste Debug-Lauf scheiterte an `QuickDebug.h` in der ungenutzten
  QuickEspNow-Bibliothek. Ausschluss per `lib_ignore` und deaktivierte
  WiZ-Remote-/TasMesh-Features beheben dies ohne Upstream-Änderung.
- In den Erstläufen gab es sechs `__STDC_WANT_LIB_EXT1__`-Redefinitionswarnungen
  je betroffenem Lauf. Der abschließende inkrementelle Lauf meldete keine neuen
  Warnungen/Fehler; dies ist keine Behauptung eines warnungsfreien Clean-Builds.
- Die erzeugten Präprozessor-Definitionen bestätigen Webserver, Timer/Rules,
  Berry, I²C, DS18B20, BMP/SHT3x und universelles Display; Licht/IR/WS2812,
  A4988 und PSRAM-Annahme sind deaktiviert. Debug bestätigt CORE_DEBUG_LEVEL=3.
- Tasmota aktiviert SPI/SD-Grundunterstützung selbst für sein Dateisystem;
  keine entsprechenden GPIOs werden voreingestellt. Linker entfernt unbenutzten
  Bibliothekscode; eine im Buildlog kompilierte Bibliothek ist kein aktivierter Treiber.
- Upstreams Factory-Image-Skript lädt Safeboot separat von einem beweglichen
  OTA-Endpunkt. Die verwendete Datei ist im Manifest gehasht, aber nicht selbst
  aus unserem Release-Commit gebaut. Für einen reproduzierbaren veröffentlichten
  Release diesen Bestandteil separat festlegen/prüfen oder aus Quelle bauen.
- Keine Flash-/Hardwaretests und keine Zusicherung der OTA-Laufzeitfunktion.
  Freier statischer RAM ersetzt keinen Heap-/Lasttest auf dem Gerät.

## Firmware-Bezeichnung und Entwicklungsstatus

Projekt: **Tasmota TMC2209**, Status **In Entwicklung / Experimental**.
Das bisherige ESP32-Ziel wurde von `tasmota32-tmotor-hwtest` in
`tasmota32-tmc2209` umbenannt. Historische Buildberichte behalten ihre damaligen
Namen und Prüfsummen. Der Funktionsumfang des Zieles ist unverändert.
Die Anzeige verwendet `CODE_IMAGE_STR="TMC2209"` und die tatsächliche
Tasmota-Version; die Versionsnummer wird nicht separat festgelegt.

OTA-Datei: `build_output/firmware/tasmota32-tmc2209.bin`.
Das zusätzlich erzeugte `tasmota32-tmc2209.factory.bin` ist kein OTA-Image.
Die geerbte OTA_URL bleibt leer; es wird kein öffentlicher Updatekanal eingerichtet.
Uploadwerkzeuge verwenden weiterhin Tasmotas aus dem Umgebungsnamen abgeleitete
Artefaktpfade. Dieser Auftrag löst keinen Upload auf ein Gerät aus.

Es gilt der zentrale [Entwicklungs- und Haftungshinweis](../README.md#entwicklungsstatus-und-haftung).
Er ergänzt die unveränderten Lizenzbedingungen und ist keine Produktfreigabe.
