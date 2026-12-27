# Hardware- und Upstream-Audit — Phase 1, vorläufig

**Hardware-Nachtrag 25.12.2026:** Der Benutzer bestätigt am gelieferten Board
I²C SCL=GPIO21, SDA=GPIO22, Bus 1 und Adresse 0x3C. Der frühere Pin-Widerspruch
ist damit für dieses Board geklärt. Controller/Geometrie bleiben durch das
Herstellerbeispiel SSD1306 64×32_1F belegt; sichtbare Darstellung mit dem neuen
[nativen uDisplay-Profil](tmotor-oled.md) ist noch zu prüfen.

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
Herstellerdokumentation/-beispiele und Schaltplan belegt; die OLED-Leitungen
widersprechen dem offiziellen Pin-Diagramm. Die reale Platine ist noch ungeprüft.

| Funktion | GPIO | Status |
| --- | --- | --- |
| TMC2209 EN, aktiv-low | 2 | Quelle belegt; Hardware unverifiziert |
| DIR / STEP | 18 / 23 | Quelle belegt; Hardware unverifiziert |
| CLK / SPREAD | 19 / 4 | Quelle belegt; Hardware unverifiziert |
| ESP32 UART RX / TX | 26 / 27 | Quelle belegt; Hardware unverifiziert |
| I²C SCL / SDA | Schaltplan: 21 / 22; Pin-Diagramm: 22 / 21 | Quellenwiderspruch; noch nicht als GPIO-Profil freigegeben |
| B1/NEXT / B2/ENTER / B3/MENU | 36 / 34 / 35 | Diagramm, Schaltplan und Beispiel stimmen überein; Hardware unverifiziert |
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
Das Datum ist keine verifizierte Boardrevision. Die GPIO-Zuordnungen sind
im Schaltplan nachvollziehbar; für OLED besteht der unten dokumentierte
Widerspruch zum Pin-Diagramm. Am gelieferten Kit bleiben sie ungeprüft.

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
  Das offizielle Pin-Diagramm vertauscht SDA/SCL gegenüber diesem Schaltplan;
  keine der beiden Varianten wird vor Hardwareprüfung als Firmwareprofil aktiviert.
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

Am 17.12.2026 wurde 0,12 Ohm als Ausgangswert festgelegt. Im universellen Treiber wird der Wert über StepperRsense konfiguriert.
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

## Abgleich mit dem offiziellen Pin-Diagramm

Erneut geprüft am 17.12.2026 gegen das vom Benutzer beschriebene Diagramm und
[image/image1.jpg](https://github.com/Xinyuan-LilyGO/T-Motor/blob/a867ce9fb0b56c491e3272ae722d607ec00b9259/image/image1.jpg)
sowie [image/image2.jpg](https://github.com/Xinyuan-LilyGO/T-Motor/blob/a867ce9fb0b56c491e3272ae722d607ec00b9259/image/image2.jpg)
im Hersteller-Repository. Beide Bilder wurden visuell geprüft, der MCU-Ausschnitt
im Schaltplan nochmals vergrößert kontrolliert.

| Benutzerangabe | Abgleich mit dem Schaltplan |
| --- | --- |
| UART RX26 / TX27 | Bestätigt aus ESP32-Sicht: RX an PDN_UART, TX über R9 |
| Interner Motor STEP23 / DIR18 / ENABLE2 | Bestätigt; EN ist aktiv-low |
| Externer STEP25 / DIR32 / ENABLE33 | Bestätigt als ESP32-Netze IN_STEP/IN_DIR/IN_ENA hinter der Eingangsschaltung; keine direkten internen Motorleitungen |
| OLED SDA21 / SCL22 | So in beiden Herstellerbildern; **Schaltplan, README und Factory-Code nennen SDA22 / SCL21** |
| B1 GPIO36 / B2 GPIO34 / B3 GPIO35 | Bestätigt als KEY1 / KEY2 / KEY3 |
| MT6816 CS15 / SCK14 / MISO12 / MOSI13 | Bestätigt; für Version 1 nur dokumentiert |

Der OLED-Widerspruch ist kein Schreibfehler der Benutzerangabe. Ohne Nachweis
der tatsächlich gelieferten Boardrevision lässt sich nicht entscheiden, ob
Bildbeschriftung, Schaltplan oder Platinenrevision abweichen. Vor Anschluss bei
spannungsloser Platine die P2-Signale gegen die ESP32-Netze prüfen; anschließend
mit bestätigter Versorgung/Pinbelegung einen I²C-Scan durchführen. Keine automatische
Vertauschung der Pins und keine Freigabe allein aufgrund einer üblichen ESP32-Belegung.

## DIP-Schalter, UART-Adresse und Microsteps

Quelle: [TMC2209-Datenblatt Rev. 1.09](https://www.analog.com/media/en/technical-documentation/data-sheets/TMC2209_datasheet_rev1.09.pdf),
Abschnitt 3.4 (S. 14), GCONF (S. 23), CHOPCONF/MRES (S. 33).

| MS2 | MS1 | Microsteps pro Vollschritt bei Pin-Auswahl | UART-Adresse |
| --- | --- | --- | --- |
| LOW | LOW | 8 | 0 |
| LOW | HIGH | 32 | 1 |
| HIGH | LOW | 64 | 2 |
| HIGH | HIGH | 16 | 3 |

Im Schaltplan ziehen RW1/RW2 die Signale nach VDD33; geschlossene SW1-Kontakte
ziehen sie nach GND. Daher entsprechen offene Kontakte HIGH und geschlossene
Kontakte LOW. Die gezeichneten Schieberpositionen im Pin-Diagramm dürfen nicht
ungeprüft in eine ON/OFF-Tabelle übernommen werden: Die Grafik stellt 1/16 mit
beiden Schiebern zur ON-Seite dar, während zwei elektrisch geschlossene
GND-Kontakte laut Schaltplan und Datenblatt 1/8 ergeben. Schalternummern,
ON-Beschriftung und elektrische Pegel am gelieferten Board abgleichen.

**UART kann die Microstep-Voreinstellung überschreiben:**
`GCONF.mstep_reg_select=1` wählt `CHOPCONF.MRES` statt MS1/MS2.
`GCONF.pdn_disable=1` deaktiviert die PDN-Eingangsfunktion für UART-Betrieb.
Die UART-Adresse bleibt von den MS1/MS2-Pegeln abhängig; das Umschalten auf MRES
ändert diese Adresse nicht. Interpolation auf 256 interne Mikroschritte ändert
nicht die für einen Vollschritt notwendige Zahl externer STEP-Impulse.

Für die spätere Implementierung:

1. Motor deaktiviert halten, UART-Adresse über 0..3 ermitteln und eindeutige
   Antwort mit IOIN.VERSION/IFCNT prüfen. Keine Adresse 0 fest voraussetzen.
2. Mit TMCStepper v0.7.3 sind `pdn_disable(true)`, `mstep_reg_select(true)` und
   beispielsweise `microsteps(16)` vorhanden. Dies ist eine geplante Sequenz,
   keine bereits implementierte oder hardwaregetestete Initialisierung.
3. GCONF und CHOPCONF über UART zurücklesen und erwartete Bits/MRES sowie
   erfolgreiche Schreibzugriffe prüfen; bei Fehler keine Motorfreigabe.
   Für 1/16 gilt MRES=4 und 160 STEP-Impulse pro 10 Vollschritte.
4. Nach Treiberreset die Konfiguration erneut herstellen und prüfen. Ein Reset
   während einer Fahrt bleibt ein Positionsfehler, keine automatische Fortsetzung.
   Keine OTP-Programmierung. DIP-Schalter während des Betriebs nicht umstellen.
5. Änderungen der Auflösung nur im Stillstand mit konsistenter Umrechnung
   der Treiberposition; die Futterlogik verwendet die generische Bewegungsschnittstelle.

API-Fundstellen: [TMCStepper.h](https://github.com/teemuatlut/TMCStepper/blob/v0.7.3/src/TMCStepper.h),
[GCONF.cpp](https://github.com/teemuatlut/TMCStepper/blob/v0.7.3/src/source/GCONF.cpp),
[CHOPCONF.cpp](https://github.com/teemuatlut/TMCStepper/blob/v0.7.3/src/source/CHOPCONF.cpp).

## MT6816: ausdrücklich außerhalb der ersten Firmwareversion

CS15/SCK14/MISO12/MOSI13 bleiben dokumentiert und sind am Board belegt;
sie werden nicht als freie Erweiterungsanschlüsse verplant. Version 1 enthält
keinen Encoder-Treiber, keine automatische Referenzierung und keine behauptete
Rotorpositionsbestätigung. Eine spätere Integration soll als optionaler
Positionsrückmeldungs-Adapter im generischen Motorbereich erfolgen. Die
Futterzustandsmaschine bleibt unabhängig von SPI und dem konkreten Encodertyp.
