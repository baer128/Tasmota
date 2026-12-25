# Erste T-Motor-Hardwarediagnose — ohne angeschlossenen Motor

**Aktueller Modus:** Nach erfolgreicher UART-Prüfung an Adresse 3 gilt für den
neuen Build die [SpreadCycle-Diagnoseanleitung](tmotor-current-policy.md).
Der unten erwartete StealthChopRange-Fehler beschreibt den älteren Modus.

**Nachtrag:** Boot/WLAN/Web wurden inzwischen vom Benutzer bestätigt. Die erste
IOIN-Diagnose an Adresse 0 scheiterte. Der [UART-Untersuchungsbericht](tmotor-uart-investigation.md)
beschreibt die neue Fehleraufteilung und das neu gebaute OTA-Artefakt.
Die folgenden Image-Hashes gehören zur ursprünglichen Vorbereitung und sind
keine Prüfsummen des neueren Diagnose-Builds.

Stand: 25.12.2026. Vorbereitung, **keine Durchführung oder Hardwarefreigabe**.
Der Benutzer meldet einen erkannten ESP32-PICO-D4 mit 4 MB Flash; das Backup
der Originalfirmware läuft noch. Backup-Abschluss und Boardrevision sind hier
nicht unabhängig geprüft. MT6816, OLED und Futterautomatenlogik bleiben außen vor.

## Prüfergebnis und Grenze

Der Build `tasmota32-tmotor-hwtest` enthält eine explizite UART-/Registerdiagnose.
`HardwareLocked` und `MotionReleased=false` bleiben unverändert. Beim Start
fordert das Backend keine GPIO-/UART-/RMT-Ressourcen an. Der Diagnosebefehl
setzt EN HIGH, prüft EN lokal und über IOIN und schaltet den Chopper mit TOFF=0
aus, bevor er die Stromkonfiguration vorbereitet. RMT wird nur allokiert und
freigegeben; keine Aktivierung und keine STEP-Übertragung. DIR bleibt ungeschaltet.

**Das verhindert keine Bestromung vor dem Diagnosebefehl:** Bei Boot/Reset ist
GPIO2 zunächst nicht durch das Backend auf HIGH gehalten. Auch Safeboot enthält
keine Zusicherung für die Motor-EN-Leitung. Ein fehlender STEP-Puls verhindert
kein Haltemoment und keinen Einschalt-Ruck eines bestromten Motors.

Für diesen ersten Test deshalb **Motor bei vollständig abgeschalteter Versorgung
abtrennen und abgetrennt lassen**. Falls er nicht sicher abtrennbar ist: Test
anhalten, bis die elektrische EN-/Versorgungsabsicherung nachgewiesen ist.
Keine improvisierte Brücke oder Pull-up-Nachrüstung: GPIO2 muss für den
ESP32-ROM-Downloadmodus LOW oder unbeschaltet sein. Im normalen Boot mit GPIO0
HIGH ist sein Strapwert unerheblich. **ESP32 EN/CHIP_PU (Reset) ist nicht GPIO2 /
TMC2209 ENN (Motorfreigabe)**; FTDI-Resetleitungen nicht verwechseln.

TMC2209-UART benötigt korrekt versorgte VIO- und VM-Schienen. Nur den ESP32
über FTDI zu versorgen ist kein belastbarer TMC-Kommunikationstest. Ein
versorgtes Board benötigt selbst Strom, auch ohne Motor. Keine Null-Stromaufnahme
des Boards erwarten. Mit abgetrennten Wicklungen gibt es keinen Motorstrom;
der Test ist entsprechend kein Last-/Stromregelungstest.

## Nachgewiesene Softwarekorrektur

`HardwareBackend::halt()` nutzte `GPIO_MODE_OUTPUT` vor `gpio_get_level()`.
ESP-IDF liefert ohne aktivierten Eingang stets 0. Der frühere Host-Fake bildete
diesen Unterschied nicht ab und hatte den Fehler verdeckt. Der verbesserte Fake
reproduziert den Diagnoseabbruch mit dem alten Code. Die Korrektur nutzt
`GPIO_MODE_INPUT_OUTPUT`: zuerst Ausgangslatch HIGH, dann Ausgang **und**
Eingang aktivieren, danach tatsächlichen Padpegel prüfen. Die bestehende Sperre,
EN-Polarität und Reihenfolge bleiben erhalten. Ein erzwungenes LOW führt im
Hosttest weiterhin zum Fehler ohne Registerschreiben oder Pulsstart.

Quelle: installierter ESP-IDF-Header `esp_driver_gpio/include/driver/gpio.h`
und [Espressifs GPIO-Dokumentation](https://docs.espressif.com/projects/esp-idf/en/v5.5.1/esp32/api-reference/peripherals/gpio.html#_CPPv414gpio_get_level10gpio_num_t).
Der Build vom 24.12.2026 ist deshalb für diese Diagnose durch den korrigierten
Build zu ersetzen. Der alte Erfolgsnachweis bleibt historisch erhalten.

## GPIO-Konfliktprüfung

| GPIO | Boardfunktion | Vorgabe für diesen Test |
| --- | --- | --- |
| 2 | TMC ENN, aktiv LOW; Strapping | In Tasmota `None`; kein LED-/Relay-/Output-High-Profil zuweisen |
| 18 | DIR | `None`; keine SPI-/Relaisfunktion |
| 23 | STEP / RMT-Testallokation | `None`; keine SPI-/PWM-Funktion |
| 26 / 27 | ESP RX / TX, 115200 8N1 | `None`; keine weitere serielle/Analogfunktion |
| 4 / 19 | SPREAD / CLK | Unbelegt lassen; Pegel dokumentieren, keine PWM-/Clockausgabe |
| 25 / 32 / 33 | Externe STEP-/DIR-/EN-Eingangsschaltung | Nicht zuweisen; externe Steuerung abtrennen |
| 21 / 22 | OLED, Zuordnung widersprüchlich | Nicht konfigurieren; kein I²C-Scan in diesem Auftrag |
| 12 / 13 / 14 / 15 | MT6816, teils Strapping | Nicht konfigurieren; keine SPI-Ausgabe |
| 34 / 35 / 36 | Tasten | Für diesen Test nicht konfigurieren |
| 1 / 3 | ESP32-Konsole / FTDI | Nicht mit TMC-UART verwechseln |

`user_config_override.h` setzt Modul und Fallback auf WEMOS/ESP32-DevKit,
ohne Motor-GPIO-Template, und deaktiviert den alten A4988-Treiber. Die
ESP32-Modultabelle bietet benutzerdefinierbare Pins, keine feste Motorbelegung.
Mit frischen Einstellungen besteht somit kein belegter statischer Konflikt.
**Gespeicherte Einstellungen überschreibt dieser Build nicht automatisch.**
`GetPin()` kontrolliert vor der Diagnose 2/18/23/26/27 und meldet `PinConflict`.
Das ist keine Erkennung aller Berry-/Direktzugriffe und kein Schutz gegen
spätere Umkonfiguration. Während des Tests keine Rules, Skripte, GPIO-Änderungen,
MQTT-Automation, Display-/SPI-Treiber oder OTA starten. Noch vorhandene
`autoexec.be`-/Dateisysteminhalte müssen vor einem späteren Start ausgeschlossen
werden. Ein Factory-Image ist kein vollständiges Löschen der 4 MB.

## DIP-Adresse feststellen

Nicht allein nach `ON`-Aufdruck oder Diagramm entscheiden. Im geprüften
Herstellerschaltplan ziehen Pull-ups MS1/MS2 HIGH; geschlossene Kontakte nach
GND ergeben LOW. Schalternummern und tatsächlich bestückte Revision prüfen.

1. Im spannungslosen Zustand die Kontakte MS1/MS2 identifizieren und ihre
   Verbindung zu GND anhand Schaltplan/Leiterbahn nachvollziehen. Keine
   Widerstands-/Durchgangsmessung am versorgten Board.
2. Später, ausschließlich im sicheren motorlosen Testaufbau, Pegel gegen
   gemeinsame Masse messen: LOW nahe GND, HIGH nahe VIO. Unsichere/instabile
   Pegel zuerst klären; nicht durch Software-Raten ersetzen.
3. Adresse = MS1 + 2 × MS2, mit LOW=0 und HIGH=1:

| MS1 | MS2 | Adresse | Pin-Microsteps vor UART-Übernahme |
| --- | --- | --- | --- |
| LOW | LOW | 0 | 8 |
| HIGH | LOW | 1 | 32 |
| LOW | HIGH | 2 | 64 |
| HIGH | HIGH | 3 | 16 |

Die Diagnose verlangt diese Adresse ausdrücklich und bestätigt sie zusätzlich
über IOIN: `VERSION=0x21`, `ENN=1`, `((IOIN >> 2) & 3) == Adresse`.
Es gibt keinen reinen Scanbefehl: **nicht blind vier Diagnosebefehle senden**;
an der passenden Adresse würde bereits geschrieben. DIP nur spannungslos ändern.
`mstep_reg_select=1` wählt später MRES=4 (16 Mikroschritte), ändert aber nicht
die UART-Adresse. Quelle: [TMC2209-Datenblatt, Abschnitt 3.4](https://www.analog.com/media/en/technical-documentation/data-sheets/TMC2209_datasheet_rev1.09.pdf).

## Ablauf für den Bediener nach separater Flash-Freigabe

Diese Anleitung führt selbst keinen Hardwarezugriff aus. Der Flash-Schritt
bleibt separat freizugeben; hier steht absichtlich kein ausführbarer Flashbefehl.

1. **Backup abschließen.** Vollständige 4-MB-Sicherung (4.194.304 Bytes),
   Dateiname, SHA-256 und Erfolgsmeldung festhalten; Kopie separat sichern.
   Ein Hash allein beweist keinen korrekten Auslesevorgang. Keine parallelen
   seriellen Programme öffnen, solange die Sicherung läuft.
2. **Alles ausschalten**, auch FTDI-/USB-Versorgung berücksichtigen. Motor und
   externe Steuerung abtrennen, Kontakte gegen Kurzschluss sichern. Keine
   Motorstecker unter Spannung stecken oder ziehen. Versorgungspolarität und
   zulässige Boardspannung anhand tatsächlichem Anschluss prüfen; 3,3-V-Logik
   für FTDI, gemeinsame Masse, keine unkontrollierte Parallelspeisung.
3. **Board und DIP dokumentieren.** Revision/Fotos, VM/VIO-Anschluss, UART
   RX26/TX27 mit R9=1 kΩ, Shunts 0,12 Ω, MS1/MS2 und errechnete Adresse
   festhalten. RW1/RW2 sind im fixierten Schaltplan die DIP-Pull-ups, R7/R8
   die Shunts; abweichende Bezeichner nicht ungeprüft übertragen.
4. **Flashvorbereitung separat prüfen lassen.** Korrigiertes
   `build_output/firmware/tasmota32-tmotor-hwtest.factory.bin` anhand des
   neuen Ergebnismanifests identifizieren. Das kombinierte Image ist für
   Dateioffset/Flashbasis **0x0** bestimmt, enthält den Bootloader bei 0x1000
   und darf nicht als App allein bei 0xE0000 geschrieben werden. Erst nach
   Backupabschluss und Freigabe über das abgestimmte Verfahren flashen.
   Vorher einen frischen Tasmota-Einstellungs-/Dateisystemzustand sicherstellen;
   Restdaten der Herstellerfirmware nicht als automatisch beseitigt ansehen.
5. **Erster Boot weiterhin ohne Motor.** Versorgung überwachen; bei Erwärmung,
   ungewöhnlichem Strom oder Reset-Schleife abschalten. BOOT-/Resetbedienung
   und FTDI-DTR/RTS können den Startzustand ändern. Beim normalen Start
   `SPI_FAST_FLASH_BOOT` erwarten, nicht dauerhaft `DOWNLOAD_BOOT`.
   GPIO2/ENN über Einschalten und Reset mit geeignetem Messgerät aufzeichnen;
   ein Multimeter beweist keine Glitchfreiheit. Dieser Test darf einen LOW-
   Zustand zeigen: das dokumentiert die noch ungelöste Bootabsicherung.
6. **Tasmota-Konfiguration prüfen.** Lokale Webkonsole bevorzugen, MQTT für den
   Versuch nicht verbinden. Firmware muss `tmotor-hwtest` enthalten. In
   Modulkonfiguration alle obigen Pins unbelegt lassen; keine Berry-Startdateien,
   Rules oder Timer verwenden. `StepperStatus` abfragen. Erwartet:

   ```json
   {"Stepper":{"State":"Locked","Error":"HardwareLocked","Busy":false,"PositionReferenced":false,"Unit":"STEP_pulses","HardwareBackend":true}}
   ```

   Anderer Backend-/Sperrstatus: anhalten. Nicht durch Bewegungsbefehle testen.
7. **Bestätigungssperre prüfen.** `StepperHardwareTest` ohne Argument senden.
   Erwartet `ExplicitConfirmationRequired` und `HardwareLocked:true`, ohne
   Backend-Hardwarezugriff. Erst im dokumentierten sicheren motorlosen Aufbau
   VM/VIO und tatsächliche DIP-Pegel prüfen. Sind Versorgung, Abtrennung und
   EN-Prüfung ungeklärt, hier stoppen.
8. **Einmalig Diagnose auslösen.** Mit der gemessenen Adresse, beispielsweise
   **nur bei MS1=HIGH und MS2=HIGH**:

   ```text
   StepperHardwareTest 3 CONFIRM_POWER_WIRING_EN
   ```

   Der Bestätigungstext besagt, dass die physischen Voraussetzungen geprüft
   wurden; er ist keine elektrische Messung und kein Entsperrcode. Nicht
   retained, nicht per Rule/Startskript und nicht als Befehlsserie senden.
9. **Gesamte Antwort sichern.** Erwartete Teilmenge bei erfolgreicher
   Kommunikation mit den aktuellen 200/100-mA-Parametern:

   ```json
   {"Error":"InvalidConfig","HardwareLocked":true,"Communication":true,"RegistersVerified":true,"IRUN":6,"IHOLD":2,"StealthChopRange":false,"CurrentWriteAck":true,"CurrentRegisterReadback":"NotSupported_WriteOnly","RmtAllocated":true,"Cleanup":true}
   ```

   Das ist eine Teilmenge innerhalb `StepperHardwareTest`, kein vollständiges
   Messprotokoll. `InvalidConfig` ist hier **nur zusammen mit den anderen
   Erfolgsfeldern** der erwartete Strombereichsbefund: IRUN=6 liegt unter dem
   StealthChop-Bereich 8–31. Keine Erhöhung auf IRUN=8 (ca. 255,7 mA) vornehmen.
   Nominalwerte bleiben ca. 198,874 / 85,232 mA; kein Wicklungsstrom wurde gemessen.
10. **Register auswerten.** UART-Port normalerweise 2, bei belegtem Port 1.
    GCONF-Bits 6/7 gesetzt, 0/1/2 gelöscht: `(GCONF & 0xC7) == 0xC0`.
    CHOPCONF: TOFF=0, MRES=4, VSENSE=1, DEDGE=0. IOIN wie oben.
    Vier Schreibzugriffe müssen intern jeweils IFCNT um eins modulo 256
    erhöhen; der absolute ausgegebene Endwert ist nicht fest vorgegeben.
    DRV_STATUS/PWM_SCALE und übrige Bits sind Messwerte, keine festen
    Beispielzahlen. Open-load-Bits sind beim abgetrennten/deaktivierten Motor
    kein Lastnachweis. SPREAD-Pegel ebenfalls protokollieren: GCONF-Bit 2 allein
    beweist wegen der Pin-Verknüpfung keinen effektiv aktiven StealthChop-Modus.
11. **Abschluss.** EN muss nach Diagnose weiterhin HIGH sein. `Cleanup:true`
    bedeutet UART/RMT freigegeben, nicht EN auf Eingang zurückgesetzt.
    `StepperStatus` bleibt Locked. Abschalten, Protokoll auswerten und Motor
    abgetrennt lassen. Kein automatischer nächster Test oder Motoranschluss.

## Fehlerfälle und Abbruch

| Ausgabe / Beobachtung | Bedeutung und nächster Schritt |
| --- | --- |
| Unbekannter Befehl / `HardwareBackend:false` | Falsches Image oder Safeboot; keine Motorbefehle, Image/Bootpfad prüfen |
| `ExplicitConfirmationRequired` | Bestätigung fehlt, Adresse ungültig oder Payload abweichend; kein Zugriff |
| `PinConflict` | Mindestens einer der fünf geprüften Pins belegt; Konfiguration prüfen, Sperre nicht umgehen |
| `UartUnavailable` | UART1/2 belegt oder Initialisierung fehlgeschlagen; andere Treiber prüfen |
| `DriverUnavailable`, `Communication:false` | Keine gültige IOIN-Antwort mit passender Version/Adresse/ENN; Versorgung, UART, DIP und EN prüfen |
| `DriverUnavailable` nach Kommunikation | Unter anderem Temperatur-/Kurzschlussstatus; Rohwerte prüfen, Versorgung abschalten |
| `CommunicationLost` | Antwort-/CRC-/IFCNT-/Registervergleich fehlgeschlagen; kein erfolgreicher Test, Verdrahtung/Versorgung prüfen |
| `StopFailed` / `CleanupFailed` | EN oder Ressourcenbereinigung nicht bestätigt; Test stoppen, keine Wiederholung auf verschmutztem Zustand |
| `EngineUnavailable` | RMT/Encoder-Allokation oder EN-Prüfung fehlgeschlagen; Ressourcen untersuchen, keine Pulse ausgegeben |
| `InvalidConfig` ohne vollständige Erfolgsfelder | Nicht pauschal als erwarteten Strombefund abhaken; Rohantwort untersuchen |
| `Cleanup:false`, EN LOW nach Diagnose, Reset, Erwärmung | Sofort Versuch beenden; nicht durch Reset bei angeschlossenem Motor beheben |

Fehlerdetails sind teilweise zusammengefasst: Beispielsweise wird ein bleibender
EN-Lesefehler beim abschließenden Bereinigen zu `CleanupFailed`, nicht zwingend
zu `StopFailed`. `CurrentWriteAck` bestätigt nur IFCNT, kein Rücklesen des
Stromregisters: IHOLD_IRUN selbst ist **nur schreibbar**.

## Factory-Image und unveränderte Partitionen

Das generische Tasmota-Profil `boards/esp32.json` passt auf Architekturebene zum
gemeldeten klassischen ESP32-PICO-D4 mit 4 MB: DIO, 40 MHz Flash, 160 MHz CPU.
Die Projektumgebung entfernt `BOARD_HAS_PSRAM` und setzt `DISABLE_PSRAMCHECK`.
Der Name des generischen Profils enthält trotzdem „PSRAM“; er ist kein Nachweis
eines PSRAM-Bedarfs. Kein Wechsel zum Herstellerprofil `pico32` erforderlich.

| Partition | Offset | Größe |
| --- | --- | --- |
| nvs | 0x9000 | 20 KiB |
| otadata | 0xE000 | 8 KiB |
| safeboot | 0x10000 | 832 KiB |
| app0 | 0xE0000 | 2.880 KiB |
| spiffs / Dateisystem | 0x3B0000 | 320 KiB |

Partitionstabelle bei 0x8000, Ende bei 0x400000 = 4 MiB. Offline geprüft werden
Binärtabelle gegen CSV, eingebetteter Bootloader, unverändertes Safeboot,
aktuelle App, Grenzen und Image-Header. Ergebnisse, Größen und SHA-256 stehen
in [tmotor-preflight-results.json](tmotor-preflight-results.json).
Das bestätigt die Datei-Kompatibilität, nicht den erfolgreichen Start am Board.
Factory-Flashen ersetzt später die Herstellerpartitionierung durch dieses
bereits bestehende Projektlayout; in diesem Auftrag wurde keine Partition geändert.

Der korrigierte Release-Build und alle fünf UBSan-Hostprogramme bestanden am
25.12.2026. Flash laut PIO: 1.409.458 Bytes; statisches RAM: 61.580 Bytes.
App-BIN: 1.410.032 Bytes; freier Platz in app0: 1.539.088 Bytes.
Factory-BIN: 2.327.536 Bytes, SHA-256:
`9e2c9106a91227c52d4b5b3fd12afd6793ef21ad01d5627146cc9d18615b1890`.
Die Disassemblierung bestätigt weiterhin eine unmittelbare false-Rückgabe
von `start()`. Keine Compilerwarnung im inkrementellen Lauf; kein neuer
Clean-Build-Nachweis. Die Offline-Imageprüfung erfolgte mit einem Python-Parser;
der direkte esptool-Aufruf war wegen fehlendem `rich_click` in der Build-venv
nicht verfügbar. Es wurden dafür keine Pakete oder Editorinstallationen verändert.

## Messprotokoll für die spätere Durchführung

- Datum, Bediener, Boardrevision, Backup-Datei/Größe/Hash, Firmware-Hash:
- Motor physisch abgetrennt / externe Steuerung entfernt:
- VM, VIO, GND-/FTDI-Konfiguration, Ruhestrom, Auffälligkeiten:
- GPIO2/ENN bei Einschalten, Reset, vor/nach Diagnose (Messkurve):
- MS1, MS2, SPREAD, errechnete Adresse:
- Modul-/GPIO-/Automationsprüfung, Bootmeldung und StepperStatus:
- Vollständige Diagnoseantwort und Fehlerfälle:
- Ergebnis: UART/Register bestanden / nicht bestanden; Motorbetrieb weiter gesperrt.

**Noch nicht abgenommen:** realer UART, GPIO-/Bootverhalten, WLAN-Stabilität,
Stromregelung, Bewegung, OTA und Safeboot-Recovery am Board. Der nächste
Bewegungstest benötigt einen separaten Auftrag, Motordaten, eine Entscheidung
zum Strombereich und die noch fehlende Bewegungs-/Fehlerüberwachung.

Weitere Primärquellen:
[ESP32-Bootmodus/GPIO2](https://docs.espressif.com/projects/esptool/en/latest/esp32/advanced-topics/boot-mode-selection.html),
[LILYGO UART/Versorgung](https://github.com/Xinyuan-LilyGO/T-Motor),
[fixierter Schaltplan und Pinabgleich](hardware-and-upstream-audit.md).
