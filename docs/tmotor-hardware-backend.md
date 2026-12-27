# T-Motor: echtes Diagnose-Backend mit fester Bewegungssperre

> Historischer Diagnoseaufbau. Der aktuelle universelle Treiber verwendet
> `USE_TMC2209`, konfigurierbare GPIOs und Rsense sowie explizite Motorfreigabe.
> Siehe [aktuelle Anleitung](tmc2209.md).

**Aktuelle Strom-/Modusprüfung:** [Strombereich und explizite SpreadCycle-Diagnose](tmotor-current-policy.md).
UART an Adresse 3 ist inzwischen benutzerseitig bestätigt. Die nachfolgenden
StealthChop-Standardwerte/Fehlerantworten dokumentieren den vorherigen Stand.

**Nachtrag nach erstem Boardtest:** Boot/WLAN/Web sind benutzerseitig bestätigt,
TMC-UART noch nicht. Die [Untersuchung des IOIN-Abbruchs](tmotor-uart-investigation.md)
dokumentiert die neue Trennung zwischen UART-Lesefehlern und DriverUnavailable
sowie das aktuelle OTA-Artefakt. Ältere Hashes unten sind historische Nachweise.

**Aktualisierung 25.12.2026:** Die [erste Hardwarediagnose](commissioning.md)
ist jetzt als motorloser Bedienablauf dokumentiert. Ein nachgewiesener Fehler
der EN-Pegelrücklesung wurde korrigiert (Eingangspuffer aktivieren); die
Bewegungssperre bleibt unverändert. Neue Tests, Build und Image-Prüfungen:
[tmotor-preflight-results.json](tmotor-preflight-results.json). Die folgenden
Buildzahlen und Nachweise vom 24.12. bleiben historisch; dessen Image sollte
nicht für den ersten Diagnosetest verwendet werden.

Stand: 24.12.2026. Phase 3. Quellcode: `include/tmotor_backend.h`,
`tasmota/tmotor_backend.cpp`, `include/tmotor_policy.h` und der bestehende lokale
Treiber `xdrv_125_generic_stepper.ino`. Keine Futterautomatenlogik.

## Build und Aufruf

```sh
./tools/test-stepper.sh
./tools/build-tmotor.sh -e tasmota32-tmotor-hwtest
```

Das neue Environment erweitert `tasmota32-tmotor-stepper` um TMCStepper v0.7.3,
festgelegt auf Commit `c425c40f0adfa24c1c21ce7d6428bcffc2c921ae`. Die bestehende
4-MB-Partitionierung und die vorhandene Safeboot-Datei bleiben unverändert.
Der Standardbuild bleibt `tmotor-base`; vorhandene Release-/Debug-/Link-Proben
bleiben getrennt. Es wurde keine Firmware geflasht.

Beim Start werden keine Motorpins konfiguriert, keine UART-/RMT-Ressourcen
angefordert und keine Motoraufträge erzeugt. Der generische Controller hat jetzt
im Hardwaretest-Build einen realen Backend-Zeiger, bleibt aber `HardwareLocked`.
`StepperMove` bleibt ohne Weiterleitung gesperrt. `StepperStop` behauptet keine
physische Wirkung, wenn der Controller gesperrt ist. `StepperStatus` meldet
`HardwareBackend=true`; dies bedeutet nicht, dass der Motor freigegeben ist.

## Separater ausdrücklich ausgelöster Diagnosetest

Der folgende Befehl ist vorbereitet, wurde hier aber ausschließlich mit IO-Fakes
ausgeführt. Auf dem realen Gerät erst nach bestätigter Versorgung, korrekter
Motorverdrahtung und einem nachweislich sicheren EN-Signal verwenden:

```text
StepperHardwareTest 0 CONFIRM_POWER_WIRING_EN
```

Die erste Ziffer ist die ausdrücklich ausgewählte UART-Adresse **0 bis 3**.
Es gibt keinen vorausgesetzten DIP-Zustand, keine gespeicherte Freigabe und
keinen automatischen Scan mit Schreibzugriffen. Beim TMC2209 müssen die
zurückgelesenen MS1/MS2-Pegel mit der ausgewählten Adresse übereinstimmen.

Voraussetzungen und Ablauf am Board:

1. Boardrevision, Versorgung, Motoranschlüsse, Shunts sowie UART RX26/TX27 prüfen.
   Motorstecker niemals unter Spannung umstecken. Die Motor-Ausgänge dürfen
   auch während Boot/Reset nicht unbeabsichtigt aktiv werden.
2. **GPIO2 ist ein Strapping-Pin.** Die Software kann einen sicheren EN-Pegel vor
   ihrem Start nicht garantieren. Ein nachgewiesen sicherer Hardwarezustand bei
   Reset/Boot ist Voraussetzung; eine beliebige Pull-up-Nachrüstung ist hier
   nicht pauschal freigegeben. Ohne diesen Nachweis keinen bestromten Test starten.
3. GPIO2/18/23/26/27 dürfen keinem anderen Tasmota-Gerät zugeordnet sein. Der
   Befehl prüft `GetPin()` und lehnt Konflikte ab. Konkurrierende Berry-/GPIO-
   Direktzugriffe sind im Testaufbau auszuschließen.
4. Erst dann den Befehl mit tatsächlicher DIP-Adresse ausdrücklich auslösen.
   Die UART-Identitäts- und ENN-Prüfung ist eine weitere interne Sperre vor
   Registeränderungen. Falsche Adresse/CRC/Version/EN-Pegel verhindern Schreiben.
5. Ergebnis auswerten, insbesondere `Communication`, `RegistersVerified`,
   `CurrentWriteAck`, `StealthChopRange`, `RmtAllocated` und `Cleanup`.
   Ein Diagnoseerfolg gibt weder Motorstrom noch Bewegung frei.

Fehlender Bestätigungstext oder ungültige Adresse erzeugen keine Hardwarezugriffe.
Der Text ist eine bewusste Bedienbestätigung, kein Beweis der physischen Prüfung.
Er unterliegt Tasmotas bestehendem Konsolen-/MQTT-/Web-Zugriffsschutz; dieser
Schritt fügt keine eigene Authentifizierung hinzu.

## UART und tatsächliche Registerprüfung

- RX GPIO26, TX GPIO27, 115200 Baud, 8N1. UART2 wird bevorzugt, UART1 ist Ersatz;
  UART0 ist ausgeschlossen. Die Ausgabe enthält den verwendeten `UartPort`.
- Die [gemeinsame UART-Reservierung](uart-leases.md) koordiniert das Backend mit
  TasmotaSerial. Ein eigenes ESP-IDF-UART-Stream-Objekt vermeidet dessen bisherige
  unkontrollierte HardwareSerial-Initialisierung. Jede Installation und jede
  Konfiguration wird auf Erfolg geprüft; nur eigene Treiber werden gelöscht.
- TMCStepper erzeugt die Schreibtelegramme. Rücklesungen erfolgen direkt über
  ESP-IDF-UART: Eingangsreste entfernen, Anfrage senden, Echo ausfiltern und
  Antwort-Sync, Masteradresse, Registeradresse und CRC prüfen. Ein einzelner
  Empfang ist auf 20 ms begrenzt; es gibt keine unendliche Wiederholung.
- Der Diagnosebefehl ist eine synchrone, begrenzte Registerfolge, nicht für den
  bewegungsbegleitenden Hauptloop gedacht. Netzwerk-Latenzen sind am Board zu
  messen. Bei aktueller Sperre gibt es keinen laufenden Bewegungspfad.

Initialisierung bei bestätigtem EN=HIGH:

1. `IOIN.VERSION=0x21`, MS1/MS2-Adresse und ENN=1 prüfen.
2. `GCONF` und `CHOPCONF` tatsächlich lesen; zuerst `CHOPCONF.TOFF=0` schreiben
   und nachprüfen. Der Chopper bleibt auch im weiteren Ablauf ausgeschaltet.
3. GCONF mit `pdn_disable=1`, `mstep_reg_select=1`, `i_scale_analog=0`,
   `internal_rsense=0` und `en_spreadCycle=0` schreiben und zurücklesen.
4. Microsteps/MRES und VSENSE in CHOPCONF setzen, TOFF=0 und DEDGE=0 behalten;
   vollständigen geschriebenen Wert mit der UART-Antwort vergleichen.
5. IRUN/IHOLD als vorbereitete Werte bei deaktiviertem Ausgang schreiben.
   Vor und nach jedem einzelnen Registerschreiben wird IFCNT tatsächlich
   gelesen; exakt ein Inkrement modulo 256 ist erforderlich.
6. GCONF, CHOPCONF und IOIN nochmals prüfen. DRV_STATUS und PWM_SCALE werden
   ebenfalls tatsächlich gelesen. Temperatur-/Kurzschlussflags führen zum
   Fehler. Offene-Last-Bits sind bei deaktiviertem Treiber kein Lastnachweis.

**Physikalische Grenze von Anforderung 5:** IHOLD_IRUN (0x10) ist beim TMC2209
nur schreibbar. Ein Sollwertvergleich durch Hardware-Rücklesen dieses Registers
ist unmöglich. Das Backend verwendet dafür keine Cache-Getter. `CurrentWriteAck`
bezeichnet nur den IFCNT-Schreibnachweis; `CurrentRegisterReadback` lautet
`NotSupported_WriteOnly`. Das aus DRV_STATUS gelesene CS_ACTUAL ist ein echter
Hardwarewert, bei EN=HIGH aber kein Beweis für programmierte Fahr-/Halteströme.
Der tatsächliche Wicklungsstrom muss später gemessen werden.

## 200/100 mA für die getrennte, gesperrte Hardwarediagnose

Zentrale Werte in `include/tmotor_hardware.h`:

| Konstante | Wert |
| --- | --- |
| `TMOTOR_R_SENSE_OHM` | 0.12f |
| `TMOTOR_TEST_RUN_RMS_MA` | 200 |
| `TMOTOR_TEST_HOLD_RMS_MA` | 100 |
| `TMOTOR_TEST_MICROSTEPS` | 16 |

Die digitale Nominalrechnung bei VSENSE=1 lautet:

`I_RMS = (CS + 1) / 32 × 0,180 V / (R_SENSE + 0,020 Ω) / √2`.

Für 0,12 Ohm ergibt sich eine Stufe von etwa 28,411 mA. Beide Ströme werden
unabhängig nach unten quantisiert; ungültige/überlaufende Werte werden abgewiesen.
Die TMCStepper-Standardfunktion `rms_current(200)` liefert ebenfalls IRUN=6,
verwendet aber standardmäßig den Halte-Skalenfaktor 0,5: IHOLD=3 entspräche etwa
113,642 mA. Daher schreibt unser Backend explizit die berechneten Registerwerte:

| Anforderung | Skalenregister | Nominaler RMS-Strom |
| --- | --- | --- |
| 200 mA Fahrt | IRUN=6 | ca. 198,874 mA |
| 100 mA Halten | IHOLD=2 | ca. 85,232 mA |

Bauteiltoleranzen sind darin nicht enthalten. Die verlangten Ströme werden nicht
still auf höhere Werte angehoben; auch der Betriebsmodus wird nicht automatisch
gewechselt. Der Test verwendet weiterhin StealthChop.

Das Datenblatt nennt IRUN=8…31 für StealthChop und 16…31 für beste
Mikroschrittauflösung. **IRUN=6 unterschreitet den StealthChop-Bereich.** IRUN=8
entspräche hier bereits etwa 255,696 mA; das ist keine freigegebene Alternative.
Die Diagnose darf die niedrigeren Registerwerte mit EN=HIGH/TOFF=0 vorladen,
meldet aber `StealthChopRange=false` und `Error=InvalidConfig`. Die UART-/Register-
und Ressourcenprüfungen können dabei erfolgreich sein. Keine automatische
Stromerhöhung, keine StealthChop-Autotuning- oder Motorfreigabe.

Quelle für Formel, Regelbereich und Schreibschutz:
[TMC2209-Datenblatt Rev. 1.09, Seiten 28, 42 und 53–54](https://www.analog.com/media/en/technical-documentation/data-sheets/TMC2209_datasheet_rev1.09.pdf).
Bibliotheksvergleich: `TMCStepper/src/source/TMCStepper.cpp`, `rms_current()`;
`IHOLD_IRUN.cpp` liefert bei seinen Gettern nur Softwarecache.

## RMT-Vorbereitung und Freigabegrenzen

Das Backend verwendet direkt ESP-IDF-RMT statt FastAccelStepper: einen geprüften
TX-Kanal (GPIO23, 1 MHz, 64 Symbole, Queue-Tiefe 1) und einen Copy-Encoder.
Es startet keine zusätzliche Task und registriert keine eigenen ISR-Callbacks.
Das umgeht die zuvor festgestellten fehlenden Allokationsrückmeldungen der
FastAccelStepper-Version, ohne diese Bibliothek zu patchen. Die ursprüngliche
Kompatibilitätsprobe bleibt als historische Prüfung erhalten.

Ein begrenzter Pulspuffer und eine symmetrische Beschleunigungs-/Bremsvorbereitung
sind vorhanden: maximal 256 Impulse pro vorbereiteter Transaktion, 4 µs HIGH,
Perioden zwischen 8 und 32767 µs, ohne automatische Geschwindigkeitserhöhung.
Der vorbereitete Versand nutzt `rmt_transmit()` mit nicht wartender Queue;
die Fertigprüfung verwendet Timeout 0. Das ist noch kein auf Hardware geprüfter
Bewegungspfad und keine Freigabe für allgemeine/unbegrenzte Fahrprofile.

`MotionReleased=false` ist eine feste interne Sperre. `start()` bleibt falsch,
`sample()` meldet HardwareLocked. Der Diagnosebefehl allokiert nur Kanal und
Encoder; er aktiviert RMT nicht und sendet keine Pulse. EN wird nie auf LOW
gesetzt. Vor einem späteren Bewegungsbetrieb sind zusätzlich CHOPPER-Freigabe,
DIR-/EN-Zeitabstände, UART-Überwachung während der Fahrt, Abbruchzeitpunkte und
Lasttests zu implementieren bzw. zu prüfen. Nur die Konstante umzuschalten wäre
keine ausreichende Inbetriebnahme.

Freigabe erfolgt mit geprüften Rückgabewerten in umgekehrter Ressourcenfolge.
Bei Fehlern bleiben möglicherweise noch referenzierte Ressourcen reserviert;
`CleanupFailed` verhindert erneute Diagnose-Allokation. EN bleibt absichtlich
HIGH statt auf Eingang zurückgesetzt zu werden. `Cleanup=true` bedeutet daher
UART/RMT freigegeben, **nicht** EN freigegeben. Nach Reset gilt wieder die externe
Boot-/EN-Voraussetzung.

## Tests und noch offene Abnahme

`tools/test-stepper.sh` führt fünf Host-Testprogramme mit C++11, strengen
Compilerwarnungen und UBSan aus: Controller, bestehende Befehle, Strom-/CRC-
Policy, UART-Registry und reales Backend mit ersetzten SDK-IO-Funktionen.
Letzteres kompiliert den tatsächlichen Backend- und Command-Code. TMCStepper
wird im Hosttest durch einen reinen Telegrammschreiber ersetzt; die echte
Bibliothek wird im ESP32-Build kompiliert und gelinkt.

Geprüft werden Adressen 0…3, falsche Adresse/Version/ENN/CRC, IFCNT-Überlauf,
fehlende Schreibbestätigung, Readback-Abweichung, UART1-Fallback, belegte UARTs,
Allokations-/Freigabefehler, Wiederholungsverbot nach unvollständiger Bereinigung,
Bestätigungstext/Pin-Konflikte und null EN-LOW-/RMT-Start-/Sendeaufrufe. Das ist
kein Nachweis elektrischer UART-Kommunikation oder realer Motorbewegung.

Die Boardabnahme muss Versorgung, GPIO2 bei Boot/Reset, Motor/Shunts, echte
UART-Telegramme und Registerwerte, Fehlerunterbrechung sowie später Strom,
Pulstiming und Verhalten unter WLAN/MQTT/OTA-Last prüfen. Die Strombereichsfrage
ist vor Freigabe eines Motorversuchs ausdrücklich zu entscheiden. OLED und
MT6816 bleiben außerhalb dieses Schritts. Kein Flashen und kein Push durchgeführt.

## Ergebnis des Entwicklungsschritts

Alle fünf Host-Testprogramme bestanden mit UBSan. Beide abschließenden
Release-Builds waren erfolgreich:

| Environment | Flash laut PIO | Statisches RAM | Tatsächliche App-BIN |
| --- | --- | --- | --- |
| `tmotor-base` | 1.396.082 B | 60.316 B | 1.396.656 B |
| `tasmota32-tmotor-hwtest` | 1.409.458 B (47,8 %) | 61.580 B | 1.410.032 B |

Im Hardwaretest-Build bleiben 1.539.088 Bytes der 2.949.120-Byte-App-Partition
unbelegt. Die ELF-Prüfung bestätigt reale TMC-Schreib-/UART-Lese- und
RMT-Allokationsimplementierungen; die Disassemblierung von `start()` enthält
nur die Rückgabe false, ohne Funktionsaufruf. Der Basisbuild enthält das neue
Hardware-Backend nicht. Er ist durch die gemeinsamen Änderungen gegenüber dem
vorigen Stand um 120 Bytes Flash größer; sein statischer RAM-Wert blieb gleich.

Der erste vollständige Hardwaretest-Build meldete sechs bekannte
`__STDC_WANT_LIB_EXT1__`-Redefinitionswarnungen. Der abschließende inkrementelle
Lauf enthielt keine Compilerwarnungen; der bestehende Basis-Environment-Name
löst weiterhin die dokumentierte Upstream-Namenswarnung aus. Kein Anspruch auf
einen warnungsfreien Clean-Build.

Boardprofil, Partitions-CSV und Safeboot-Datei sind gegenüber Arbeitsbeginn
SHA-256-identisch. Auch die erzeugten binären Partitionstabellen entsprechen
unverändert dem 4-MB-Layout; die Factory-Dateien enthalten dieselbe Safeboot-Datei.
Prüfsummen, Werkzeugversionen, Quellstand und lokale Logpfade:
[tmotor-hardware-backend-results.json](tmotor-hardware-backend-results.json).

Den Diagnosebefehl ausschließlich bewusst und einzeln verwenden, nicht als
retained MQTT-Nachricht, Rule oder Startautomation konfigurieren. Die feste
Motor-/Stromausgabesperre bleibt unabhängig davon bestehen.
