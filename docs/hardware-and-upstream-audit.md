# Hardware- und Upstream-Audit — Phase 1, vorläufig

Stand: 17.12.2026. **Nicht abgeschlossen; keine Hardwarefreigabe.**
Repository-Aufbau und Prüfstand: [project-status.md](project-status.md).

## Softwarebasis und belegte Stepper-API

Basis ist Tasmota `v16.1.0`, Commit
`49905cfbc4cc3a364041187801b81fe2a50e0ab0`.

Fundstellen im unveränderten Release:

- [Tasmota-Treiber](../tasmota/tasmota_xdrv_driver/xdrv_25_A4988_Stepper.ino)
- [STEP-Implementierung](../lib/lib_div/A4988_Stepper/src/A4988_Stepper.cpp)
- [ESP32-Buildkonfiguration](../platformio_tasmota32.ini)
- [Offizielle A4988-Dokumentation](https://tasmota.github.io/docs/A4988-Stepper-Motor-Controller/)

`USE_A4988_STEPPER` aktiviert die Befehle `MotorMove`, `MotorRotate`,
`MotorTurn`, `MotorMIS`, `MotorSPR` und `MotorRPM`. GPIO-Funktionen sind
`GPIO_A4988_DIR`, `GPIO_A4988_STP`, `GPIO_A4988_ENA` und die drei Indizes von
`GPIO_A4988_MS1`. Initialwerte sind 200 Schritte/Umdrehung, 30 RPM und MIS=1.

`CmndDoMove()` ruft `doMove()` synchron auf. Die Bewegung läuft in einer
`while`-Schleife mit `micros()`, `digitalWrite()` und `delay(0)`; letzteres
macht den Befehlsablauf nicht asynchron. Hier gibt es keine Hardware-Timer-/
Interrupt-basierte Pulsausgabe und keine Beschleunigungsrampe. `MotorMove`
zählt ausgegebene STEP-Impulse, keine gemessenen Motorbewegungen.
ENABLE ist aktiv-low und wird unmittelbar vor und nach der Bewegung geschaltet,
sofern ein Enable-Pin vorhanden ist.

Die Bibliothek verwendet bei `doRotate()` den Mikroschrittfaktor, bei `doTurn()`
jedoch nicht. Ohne die drei A4988-Mikroschrittpins setzt sie ihren internen
Faktor auf 1. Diese Logik ist keine passende TMC2209-UART-Konfiguration.
Asynchroner Stop, UART-Diagnose, Rampen, persistente Motoreinstellungen und
der benötigte Busy-/Fehlerzustand fehlen in diesem Treiber.

**Vorläufige Entscheidung:** Ein separates natives C++-Modul vorsehen.
TMCStepper für UART evaluieren; FastAccelStepper für asynchrone Bewegung und
Rampen isoliert auf Kompatibilität prüfen. Originaltreiber bleiben unverändert.
Eine erfolgreiche Integration ist noch nicht nachgewiesen.

## Herstellerquellen und Hardwarestatus

Geprüfter Hersteller-Quellstand:
`a867ce9fb0b56c491e3272ae722d607ec00b9259`.

- [README / Pinbelegung](https://github.com/Xinyuan-LilyGO/T-Motor/blob/a867ce9fb0b56c491e3272ae722d607ec00b9259/README.md)
- [Factory-Beispiel](https://github.com/Xinyuan-LilyGO/T-Motor/blob/a867ce9fb0b56c491e3272ae722d607ec00b9259/examples/factory/factory.ino)
- [UART-Test](https://github.com/Xinyuan-LilyGO/T-Motor/blob/a867ce9fb0b56c491e3272ae722d607ec00b9259/examples/tmc2209/tmc2209.ino)
- [Schaltplan](https://github.com/Xinyuan-LilyGO/T-Motor/blob/a867ce9fb0b56c491e3272ae722d607ec00b9259/Schematic/T-Motor.pdf)

**Boardrevision des bestellten Kits: unverifiziert.** Die Tabelle ist durch
Herstellerdokumentation/-beispiele belegt, noch nicht durch Schaltplanabgleich
und Prüfung der gelieferten Platine bestätigt.

| Funktion | GPIO | Status |
| --- | --- | --- |
| TMC2209 EN, aktiv-low | 2 | Quelle belegt; Hardware unverifiziert |
| DIR / STEP | 18 / 23 | Quelle belegt; Hardware unverifiziert |
| CLK / SPREAD | 19 / 4 | Quelle belegt; Hardware unverifiziert |
| ESP32 UART RX / TX | 26 / 27 | Quelle belegt; Hardware unverifiziert |
| I²C SCL / SDA | 21 / 22 | Quelle belegt; Hardware unverifiziert |
| NEXT / ENTER / MENU | 36 / 34 / 35 | Quelle belegt; Hardware unverifiziert |
| MT6816 CS / SCLK / MISO / MOSI | 15 / 14 / 12 / 13 | Quelle belegt; Bestückung/Funktion unverifiziert |
| Externe STEP / DIR / EN-Eingänge | 25 / 32 / 33 | Quelle belegt; nicht pauschal frei verfügbar |
| BOOT-/FLASH-Taste | offen | Beschaltung/Bootverhalten unverifiziert |

Der Hersteller beschreibt einen klassischen ESP32, keinen ESP32-S3.
Das Factory-Beispiel verwendet `U8G2_SSD1306_64X32_1F_F_HW_I2C`.
Displaycontroller/-geometrie des tatsächlichen Kits und I²C-Adresse bleiben
zu prüfen. Der MT6816 darf vor Prüfung von Bestückung, Magnet und mechanischer
Zuordnung nicht als nutzbare absolute Positionsrückmeldung vorausgesetzt werden.

Die README beschreibt RX direkt an `PDN_UART`, TX über 1 kOhm sowie notwendige
Logik- und Motorversorgung. Das Factory-Beispiel setzt die UART-Adresse auf
`0b00`; der neuere Test scannt alle vier Adressen. Adresse nicht fest annehmen:
MS1/MS2 prüfen und Kommunikation über `IOIN.VERSION=0x21` und `IFCNT` validieren.
Der Factory-Wert `rms_current(2000)` wird nicht als sicherer Standard übernommen.
`R_SENSE=0.11` ist bislang nur aus dem Beispiel belegt.

Der PDF-Schaltplan konnte in der ersten Recherche nicht inhaltlich ausgewertet
werden: Der Webzugriff schlug fehl, ein lokaler PDF-Auswerter war nicht verfügbar.
Versorgungspfad, zulässige Spannungen des Gesamtboards, Pull-Widerstände,
Steckerbelegung, BOOT-Beschaltung und Revisionsangabe sind deshalb ausdrücklich
offen. 12 V sind die Projektvorgabe für die Motorversorgung, keine pauschale
Freigabe sämtlicher Boardanschlüsse. Keine Pinbelegung wurde in Firmware aktiviert.

## Abhängigkeiten und Integrationsrisiken

- [TMCStepper](https://github.com/teemuatlut/TMCStepper): `rms_current(uint16_t mA)`
  arbeitet mit RMS-Milliampere; die Überladung mit Multiplikator beeinflusst
  den Haltestrom. Sense-Widerstand und tatsächlicher Motor begrenzen die Auswahl.
  UART-Lesezugriffe enthalten Warte-/Retry-Schleifen; Diagnose darf deshalb
  nicht ungeprüft in zeitkritischen Bewegungspfaden laufen. Microsteps,
  StealthChop/SpreadCycle und Ausfallbehandlung benötigen Integrationstests.
- [FastAccelStepper](https://github.com/gin66/FastAccelStepper): ESP32-Unterstützung
  mit RMT bzw. MCPWM/PCNT ist dokumentiert, aber versionsabhängig. Konflikte mit
  Tasmota und der konkreten ESP32-Toolchain sind noch nicht ausgeschlossen.
- Der Release verweist in `platformio_tasmota32.ini` auf Tasmotas
  `platform-espressif32`-Paket `2026.12.50`. Das Hersteller-Beispielprojekt ist
  keine austauschbare Tasmota-Buildkonfiguration.
- Exakte TMCStepper-/FastAccelStepper-Versionen sind noch nicht ausgewählt oder
  integriert. Vor dem Prototyp kompatible Versionen/Commits festschreiben.

## Minimaler Build-Plan und Abnahme

1. PlatformIO verfügbar machen und die ESP32-/Flash-Auswahl anhand der Hardware
   verifizieren; Tasmotas Toolchain aus dem Release übernehmen.
2. Eigenes Environment und Overrides anlegen. WLAN/AP, MQTT, Web, OTA, Timer,
   GPIO/Tasten, I²C/OLED und DS18B20 erhalten; weitere Features gezielt reduzieren.
3. Zuerst ohne eigenen Stepper-Code kompilieren. Firmwaregröße, Partitionen,
   OTA-Möglichkeit sowie Debug-/Release-Build dokumentieren. Hersteller-
   `no_ota.csv` nicht für den geforderten OTA-Betrieb übernehmen.
4. Anschließend isolierter UART-/Bewegungsprototyp mit gesperrtem Motor bis
   zur bestätigten Pinbelegung und konservativ geprüften Stromkonfiguration.

Phase 1 ist erst abgeschlossen, wenn Quellen-/Schaltplanabgleich, Unsicherheiten,
Versionsauswahl und Integrationsentscheidung ausreichend dokumentiert sind.
Ein Build-Plan liegt vor; es gibt noch keinen erfolgreichen Projektbuild.
Hardwaretests und mechanische Freigabe bleiben nachgelagerte Schritte.

## Mechanische Vorgabe

Ausschließlich 20 Kammern, 10 Vollschritte je Fütterung bei einem 200-Schritt-Motor,
also 200 Vollschritte nach 20 Fahrten. Vorgaben: Scheibe Ø160 mm, Lochkreis
Ø144 mm, Kammern Ø8 mm, Ausfallöffnung Ø10,5 mm als Prüfmaß.
Das frühere 16-Kammer-/12/13-Schritt-Schema ist verworfen. CAD, Toleranzanalyse,
Parkphasen-Einrichtung und Nachfüllmechanik sind noch nicht umgesetzt oder geprüft.
Ohne verifizierte Positionsrückmeldung bleibt die Position nach einer
unterbrochenen Fahrt unsicher; ausgegebene STEP-Impulse beweisen keine Bewegung.
