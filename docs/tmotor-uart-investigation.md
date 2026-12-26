# Untersuchung der ersten realen UART-Diagnose

> Historischer Entwicklungsstand. Aktuelle GPIO-Zuordnung, Persistenz, Rsense,
> Befehle und Abnahme: [Universeller TMC2209-Treiber](tmc2209.md).
> Die funktionierende OLED-Integration ist inzwischen benutzerseitig bestätigt.

## Beobachtung und belastbare Ursache

Der Benutzer bestätigt erfolgreichen Flash/Boot auf ESP32-PICO-D4 (4 MB),
funktionierendes WLAN/Web und GPIOs auf None. Motor abgetrennt, Board extern
versorgt. Der alte Diagnosebefehl an Adresse 0 liefert `DriverUnavailable`,
`UartPort:2`, `Communication:false`, `IOIN:0`, `Cleanup:true`.

**Exakt lokalisierter Abbruch:** In `HardwareBackend::verifyDriver()` schlägt
die erste IOIN-Lesung oder deren Identitäts-/ENN-Prüfung fehl. Davor sind
`halt()`, UART-Reservierung, IDF-Treiberinstallation, 115200/8N1-Konfiguration
und Pinrouting RX26/TX27 erfolgreich zurückgekehrt. Danach wurden noch keine
TMC-Konfigurationsregister geschrieben und keine RMT-Ressourcen angefordert.
`IFCNT:0` ist hier ein unbefülltes Diagnosefeld, kein gelesener Zählerstand.

Der alte Ausdruck verknüpfte zwei unterschiedliche Fehler:

```cpp
!readRegister(0x06, d.ioin) || !addressMatches(d.ioin, config.uart_address)
```

`DriverUnavailable` bedeutete dabei entweder keine valide UART-Antwort oder
VERSION ungleich 0x21, MS1/MS2 nicht passend zur Adresse oder ENN=0. Eine zweite
Stelle liefert denselben Fehler für Temperatur-/Kurzschlussflags aus DRV_STATUS;
diese liegt **hinter** `Communication=true` und erklärt die gemeldete Antwort nicht.

`IOIN:0` unterscheidet im alten Code nicht zwischen einem unbefüllten Feld und
einem gültig empfangenen Nullwert. **Die elektrische Ursache ist daher mit dieser
Antwort nicht bewiesen.** Keine pauschale Behauptung eines fehlenden Treibers,
falscher Verkabelung oder defekten TMC2209.

Eine konkrete Hypothese ist die Adresse: OFF/OFF bedeutet nicht sicher LOW/LOW.
Im fixierten Schaltplan sind die Kontakte nach GND geschaltet und Pull-ups nach
VIO vorhanden. Sind beide Kontakte offen, wären MS1/MS2 HIGH/HIGH und Adresse 3
zu erwarten. Die tatsächlichen Pegel und die Boardrevision bleiben zu prüfen.
Keine automatische Adresswahl und kein schreibender Adressscan wurden ergänzt.

Adress-/UART-Grundlage: [TMC2209-Datenblatt, Abschnitte 3.4 und 4](https://www.analog.com/media/en/technical-documentation/data-sheets/TMC2209_datasheet_rev1.09.pdf).

## Vollständiger Initialisierungspfad

1. `platformio_tasmota_cenv.ini`: `tasmota32-tmotor-hwtest` erbt
   `USE_GENERIC_STEPPER` und definiert `USE_TMOTOR_BACKEND`; TMCStepper 0.7.3
   bleibt auf den bekannten Commit festgelegt. Kein fehlendes Build-Flag.
2. `xdrv_125_generic_stepper.ino` definiert XDRV_125. Die bestehende
   `tasmota_xx2c_global/xdrv_interface.ino` enthält sowohl `&Xdrv125` als auch
   dessen Treiberkennung. Der tatsächliche Aufruf ist außerdem durch die
   gelieferte Diagnoseantwort belegt.
3. Global werden `TmotorHardware` und `GenericStepper(&TmotorHardware, false)`
   konstruiert. Konstruktion bleibt ohne IO, der Controller nicht freigegeben.
4. `FUNC_COMMAND` ruft `DecodeCommand()` auf. Der bestätigte Hardwaretest prüft
   Payload und `GetPin()` für GPIO2/18/23/26/27 und ruft `diagnose()` direkt auf.
5. **Ja, der Befehl ist vor UART-Initialisierung erreichbar — beabsichtigt:**
   Erst er initialisiert die Diagnose-Ressourcen. Weder FUNC_INIT noch ein
   ungesperrtes `Controller::initialize()` ist dafür nötig. Ein Boot-Hook würde
   unnötig Hardwarezugriffe beim Start hinzufügen und wurde nicht ergänzt.
6. Diagnose setzt zuerst EN-Latch HIGH, dann INPUT_OUTPUT und liest den Padpegel.
   UART2, ersatzweise UART1, wird über TasmotaSerial reserviert. UART0 bleibt
   ausgeschlossen. Installation und Routing erfolgen über ESP-IDF und nicht
   über eine Tasmota-Konsolenübernahme.
7. Direkter IOIN-Read ist vor `pdn_disable`/MRES-Schreiben möglich. TMCStepper
   wird erst für geprüfte Schreibtelegramme verwendet. Sein `begin()` setzt
   GCONF-Bits; es ist keine fehlende Voraussetzung für unsere eigenen IDF-UART-
   Lesezugriffe. Der Stream-Port ist bereits vollständig konfiguriert.
8. Erst nach gültiger Identität/Adresse/ENN werden TOFF=0 und weitere Register
   mit IFCNT-/Rückleseprüfung gesetzt. Bewegungsfreigabe bleibt ausgeschlossen.
9. Auch nach Fehler wird `release()` aufgerufen: EN bleibt HIGH, eigene
   UART-Treiber werden gelöscht, RX/TX zurückgesetzt und die UART-Reservierung
   freigegeben. Fremde Treiber werden nicht gelöscht. Bei Fehler bleibt
   `CleanupFailed` als Sperre für erneute Allokation erhalten. GPIO18 wird hier
   nicht angesteuert, GPIO23 erst bei erfolgreicher RMT-Allokationsprüfung.

`Cleanup:true` belegt erfolgreiche Software-Rückgaben, keine unabhängige
elektrische Messung. Boot-/Reset-ENN bleibt weiterhin ungesichert durch Software.

## Änderung der Diagnosedaten

Eine fehlgeschlagene initiale UART-Lesung meldet jetzt `CommunicationLost` mit
`Reason:IoinReadFailed`. `DriverUnavailable` bleibt für tatsächlich gelesene,
aber unpassende Identitäts-/ENN-Werte oder DRV_STATUS-Fehler reserviert.
`Communication` behält seine bisherige Bedeutung: Identität, Adresse und ENN
akzeptiert. Neu unterscheidet `IOINRead` eine gültige Antwort davon.

| Feld | Bedeutung |
| --- | --- |
| Stage | Diagnosephase vor Bereinigung: Enable, UartSetup, Identity, Registers, CurrentPolicy oder RmtAllocation |
| Reason | Konkreter Prüfgrund, z. B. IoinReadFailed, VersionMismatch, AddressMismatch, EnnLow, DriverFaultFlags |
| UartReady | Installation, Konfiguration und Pinrouting erfolgreich; nach Cleanup kein weiterhin offener Port behauptet |
| IOINRead | Erste IOIN-Anfrage lieferte eine protokollgültige Antwort, auch bei Wert 0 |
| ReadRegister | Register der letzten Leseanfrage, dezimal; 6 ist IOIN, 255 bedeutet noch keine Anfrage |
| ReadResult | Ergebnis dieser Leseanfrage, siehe unten |
| RxBytes | Empfangene Bytes dieser Anfrage einschließlich Echo, kein Gesamtzähler |

| ReadResult | Interpretation |
| --- | --- |
| NotAttempted | Noch keine Anfrage |
| NoBytes | Nach erfolgreicher Übertragung keine Bytes innerhalb des Empfangsfensters |
| EchoOnly | Genau die vier Requestbytes zurückempfangen, keine Treiberantwort |
| NoValidFrame | Bytes empfangen, aber keine identifizierbare vollständige gültige Antwort |
| CrcMismatch | Antwortkandidat mit passender Master-/Registerkennung, ungültige CRC |
| MasterMismatch / RegisterMismatch | CRC-gültiger Kandidat mit falscher Master-/Registerkennung |
| ValidReply | Gültige Antwort, Wert übernommen; keine Aussage über akzeptierte Chipidentität |
| FlushFailed / TxFailed / TxTimeout / RxFailed | Lokaler IDF-UART-Zugriff fehlgeschlagen |
| ReadNotAllowed | Interne Zugriffsbedingungen nicht erfüllt |

Die Framefehler beschreiben beobachtete Kandidaten, nicht deren physische Ursache.
Eine spätere gültige Antwort im selben begrenzten Empfangsfenster wird weiterhin
akzeptiert. Keine Wiederholschleife, Timeoutverlängerung oder Cache-Ausweichlösung.
Bei Bereinigungsfehlern überschreibt `Error=CleanupFailed` den vorherigen Fehler;
Stage/Reason/Lesedaten bleiben als ursprüngliche Diagnose erhalten.

Beispiel für eine falsche Adresse mit funktionierender lokaler Echoverbindung
(erwartete Teilmenge, **kein Hardwaremessergebnis**):

```json
{"Error":"CommunicationLost","Stage":"Identity","Reason":"IoinReadFailed","UartReady":true,"IOINRead":false,"ReadRegister":6,"ReadResult":"EchoOnly","RxBytes":4,"HardwareLocked":true,"Cleanup":true}
```

Auch EchoOnly beweist keine falsche Adresse: fehlende TMC-Versorgung oder ein
nicht antwortender Chip können gleich aussehen. Zuerst MS1/MS2 und VIO/VM/GND
prüfen, dann vollständige neue Antwort auswerten. Motor bleibt abgetrennt.

## Versionsanzeige und OTA

Die gemeldete Anzeige `16.0.0.8 (tmotor-hwtest)` entspricht exakt dem lokalen
`tasmota/include/tasmota_version.h`: `TASMOTA_VERSION=0x10000008`. Auch der lokal
vorhandene Tag v16.1.0 enthält diesen Wert. Es wurde keine Version umetikettiert;
die Anzeige allein ist kein Beweis für ein falsches geflashtes Image. Maßgeblich
für unseren neuen Build sind Quellstand und die dokumentierte SHA-256-Prüfsumme.

Für ein späteres manuelles Tasmota-Web-OTA ist die **App-Datei** vorgesehen:
`build_output/firmware/tasmota32-tmotor-hwtest.bin`.
Nicht die `.factory.bin` über die Weboberfläche hochladen. Das unveränderte
4-MB-Layout nutzt Safeboot, keine zwei gleich großen App-Slots; OTA/Recovery
wurden auf diesem Board noch nicht getestet. Beim späteren Update bleibt der
Motor wegen des Neustarts und der Boot-/EN-Grenze abgetrennt.

## Prüfstand

Fünf Hostprogramme mit UBSan bestanden, einschließlich neuer Fälle ohne Bytes,
Echo ohne Antwort, CRC-/Masterfehler, gültigem IOIN=0, abweichender DIP-Adresse
und ENN=LOW. In diesen Fällen keine Konfigurationsschreibzugriffe und keine
Bewegung. Bestehende UART-/RMT-Fehler-, Bereinigungs- und Sperrtests bleiben aktiv.
Der Firmwarebuild erfolgt nach explizitem PlatformIO-Clean vollständig neu.
Ergebnisse und Artefaktprüfsummen: [tmotor-uart-diagnosis-results.json](tmotor-uart-diagnosis-results.json).

Abschluss am 25.12.2026: Clean-Build mit leerem temporärem Objektcache erfolgreich,
1.664 neu kompilierte Objekte und keine Cache-Wiederherstellung. Sechs bekannte
`__STDC_WANT_LIB_EXT1__`-Redefinitionswarnungen, keine Compilerfehler.

| Kennzahl | Wert |
| --- | --- |
| Flash laut PIO | 1.410.646 Bytes |
| Statisches RAM | 61.604 Bytes |
| OTA-App-Datei | 1.411.216 Bytes |
| Freier Platz in app0 | 1.537.904 Bytes |
| Factory-Datei | 2.328.720 Bytes |

SHA-256 der OTA-App:
`7630f4f2ed4855493e8c45854870d57ac6d63d5a12d51780c972a6f09fec249c`.
Offline geprüft: ESP32/DIO/40-MHz/4-MB-Header, Image-Prüfsummen, App im
Factory-Image, unveränderte Partitionstabelle und Safeboot. Disassemblierung:
`start()` gibt weiterhin ohne Funktionsaufruf false zurück. Keine Bewegungssperre
wurde geändert. Die neue App ersetzt die Datei gleichen Namens des älteren Builds.

Hardware durch Benutzer bestätigt: Boot, WLAN, Web und Ausführung der alten
Diagnose. Nicht bestätigt: erfolgreiche TMC-UART-Kommunikation, tatsächliche
DIP-Pegel, Motorstrom, Bewegung, OTA oder neue Diagnosedaten. Der Agent hat weder
Hardwarezugriffe noch Flashen, OTA oder Push durchgeführt.
