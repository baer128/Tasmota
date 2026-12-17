# Hardware- und Upstream-Audit — Phase 1, vorläufig

Stand: 17.12.2026. **Dokumentenabgleich durchgeführt; keine Hardwarefreigabe.**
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
| BOOT-/FLASH-Taste S2 | 0 | Schaltplan belegt; Hardware unverifiziert |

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
`R_SENSE=0.11` widerspricht den im Schaltplan bezeichneten Wicklungs-Shunts (siehe unten).

### Schaltplanabgleich vom 17.12.2026

Der PDF-Schaltplan wurde nun mit PyMuPDF textuell und als gerenderte Zeichnung
geprüft. SHA-256: `f418634b855e4834c71773e641ecfbd3dc7ba30087fb19b59675c02c39fa3262`.
Blatt 1 trägt das Datum 26.11.2024, das Revisionsfeld ist leer; Blatt 2 ist leer.
Das Datum ist keine verifizierte Boardrevision. Die obigen GPIO-Zuordnungen
sind auch im Schaltplan nachvollziehbar; am gelieferten Kit bleiben sie ungeprüft.

- **Strommessung:** R7/R8 an BRB/BRA sind mit `120MR/1W/2012` (0,12 Ohm)
  beschriftet. Das Beispiel verwendet `R_SENSE=0.11`. R1 mit 110 mOhm liegt
  im Versorgungsteil und ist nicht einer dieser beiden Wicklungs-Shunts.
  Tatsächliche Bestückung vor Freigabe des Motorstroms prüfen; kein stilles
  Übernehmen des Beispielwertes und kein voreingestellter 2-A-Betrieb.
- **UART:** GPIO26 an PDN_UART, GPIO27 über R9=1 kOhm. R12=20 kOhm zieht
  PDN_UART gegen Masse. MS1/MS2 besitzen je 100-kOhm-Pull-ups und SW1 nach GND.
  Die reale Schalterstellung bestimmt die Adresse; Diagnose muss sie feststellen.
- **Versorgung:** P1 Pin 1 führt über D2 (SS24) zu +VM; Pin 2 ist GND.
  U1 (RY8310) erzeugt VDD33, das auch TMC2209 VCC_IO versorgt.
  P1 Pin 3=COM, 4=OUT_ENA, 5=OUT_STEP, 6=OUT_DIR.
  Die externen Signale sind über Optokoppler/MOSFET-Schaltungen angebunden.
  Zulässigen Eingangsspannungsbereich und Steckerausrichtung vor Anschluss
  an der realen Platine verifizieren; Bauteilspannungen allein sind keine Freigabe.
- **Tasten:** S2 schaltet GPIO0 nach GND (BOOT); S1 ESP32_EN nach GND (Reset).
  KEY1/2/3 auf GPIO36/34/35 besitzen externe 100-kOhm-Pull-ups und 100-nF-
  Kondensatoren. Für die spätere Tasmota-Zuordnung keine internen Pull-ups annehmen.
- **Display:** P2 Pin 1=GND, 2=VDD33, 3=SCL/GPIO21, 4=SDA/GPIO22.
  Der OLED-Controller selbst ist nicht im Schaltplan enthalten. SSD1306 64x32
  bleibt durch Factory-Code belegt, Adresse und tatsächliches Modul bleiben offen.
- **Encoder:** MT6816 ist als U4 mit SPI eingezeichnet. Bestückung, Magnet,
  mechanischer Bezug und Eignung als Referenz bleiben Hardwareprüfpunkte.
- **Startverhalten:** GPIO2/EN ist ein Boot-Strapping-Pin. Im Plan ist kein
  eindeutiger externer EN-Pull-up eingezeichnet. Ein deaktivierter Motor während
  Reset/Boot darf daher nicht allein softwareseitig zugesichert werden.

**Ergebnis:** Dokumentenbasierter Pin-/Schaltplanabgleich erledigt. Hardwarefreigabe
bleibt gesperrt. Der Basisbuild erhält keine Motor-GPIO-Zuordnung und wird nicht
geflasht. Die offenen Hardwarepunkte verhindern nicht das reine Kompilieren.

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
- Reproduzierbare TMCStepper-/FastAccelStepper-Testversionen sind in
  [architecture.md](architecture.md) festgelegt; noch nicht integriert oder
  als kompatibel bestätigt.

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

Der dokumentenbasierte Teil von Phase 1 liegt nun vor: Schaltplanabgleich,
Unsicherheiten, Testversionsauswahl und Integrationsentscheidung sind dokumentiert.
Phase 2 darf als reiner Build ohne Motorzuordnung beginnen. Bibliothekskompatibilität
und reale Hardware bleiben gesonderte Freigabepunkte.
Hardwaretests und mechanische Freigabe bleiben nachgelagerte Schritte.

## Mechanische Vorgabe

Ausschließlich 20 Kammern, 10 Vollschritte je Fütterung bei einem 200-Schritt-Motor,
also 200 Vollschritte nach 20 Fahrten. Vorgaben: Scheibe Ø160 mm, Lochkreis
Ø144 mm, Kammern Ø8 mm, Ausfallöffnung Ø10,5 mm als Prüfmaß.
Das frühere 16-Kammer-/12/13-Schritt-Schema ist verworfen. CAD, Toleranzanalyse,
Parkphasen-Einrichtung und Nachfüllmechanik sind noch nicht umgesetzt oder geprüft.
Ohne verifizierte Positionsrückmeldung bleibt die Position nach einer
unterbrochenen Fahrt unsicher; ausgegebene STEP-Impulse beweisen keine Bewegung.

## Vom Benutzer bestätigte Arbeitsannahme

Am 17.12.2026 wurde 0,12 Ohm ausdrücklich als vorläufiger Wert freigegeben.
`include/tmotor_hardware.h` hält ihn zentral als `TMOTOR_R_SENSE_OHM`;
für andere Boardrevisionen kann er dort oder per Build-Define geändert werden.
Noch kein Treiber verwendet ihn und es ist kein Motorstrom voreingestellt.
Die Stromberechnung muss später genau diese zentrale Konstante verwenden.

Die unabhängige Rückmeldung nennt RW1/RW2 als Shunts. Im oben fixierten PDF
heißen die 120-mOhm-Wicklungs-Shunts **R7/R8**; **RW1/RW2** sind dort die
100-kOhm-Pull-ups an MS1/MS2. Der Zahlenwert wird übernommen, die abweichenden
Referenzbezeichner werden zur Vermeidung einer falschen Bauteilzuordnung ausdrücklich
festgehalten. R9=1 kOhm und MT6816/SPI stimmen mit dem eigenen Schaltplanabgleich
überein. Bestückung und Motordaten bleiben vor der Inbetriebnahme zu verifizieren.
