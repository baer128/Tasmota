# Konfiguration im aktivierten Stillstand — 27.12.2026

Ausgangsstand: `c2db286`, Branch `feature/tmc2209-fish-feeder`; Arbeitsbaum beim
Start sauber. Keine Berry-Dateien, Futterautomatenlogik, Partitionierung oder
Safeboot-Artefakte geändert. Keine Hardwarezugriffe, kein Flashen und kein Push.

## Befund zur großen Antwort

`TmotorSetting()` rief ohne Parameter direkt `CmndStepperStatus()` auf. Deshalb
war ein `StepperSpeed` ohne Wert tatsächlich eine vollständige Statusantwort,
kein zweites Bewegungsereignis. Eine gültige Änderung mit Parameter antwortete
bisher mit `{ "StepperSpeed": { "Error": "None" } }`.
Unabhängig davon fügte FUNC_JSON_APPEND die gesamte Stepper-Diagnose zur normalen
Tasmota-Telemetrie hinzu. Beide Pfade sind jetzt getrennt: Konfigurationsabfragen
liefern einen einzelnen Wert; umfassende Diagnose gibt es nur explizit über
StepperStatus. TmotorPublishEvent und das terminale JSON sind unverändert.

## Speed/Accel und Transaktion

Speed und Accel dürfen bei Enabled=true und Busy=false geändert werden. Die
Änderung besteht aus Validierung, persistenter Readback/rename-Transaktion,
Übernahme der Runtime-Einstellungen und Aktualisierung der Timingwerte für den
nächsten Backend-Auftrag. Keine neue Initialisierung, kein GPIO-/UART-Zugriff,
keine Änderung von EN, Stromregistern, Ressourcen, Position oder Move-ID.
Controller-Timing ist auftragsbezogen; die Frist wird aus den neuen Einstellungen
für den nächsten Auftrag berechnet. Der Streamingplaner erhält ebenfalls diese
Werte statt einer veralteten Backend-Konfigurationskopie.

Ein atomarer Transaktionsschutz umfasst Prüfung bis Commit. Move und Enable
benutzen denselben Ausschluss und antworten währenddessen mit ConfigurationBusy.
Weitere Konfiguration und Positionsreset werden ebenfalls abgelehnt. Tasmota
führt die Befehle im Owner-Task aus; der Schutz deckt insbesondere reentrante
Aufrufe während Filesystem-Callbacks/Yields ab. Das ist keine neue allgemeine
Multithread-API für direkte Runtime-Zugriffe beliebiger Tasks.

Stop/Fehlerabschaltung bleiben möglich. Tritt während des Speicherns ein Stop
oder Fehler auf, wird der deaktivierte Zustand durch den Commit nicht zurückgesetzt.
Die Änderung einer Einstellung aktiviert niemals einen Motor und löscht keinen
vorhandenen Laufzeitfehler. Bei aktivem Auftrag werden alle Konfigurationsänderungen
vor dem Parsen mit Busy abgelehnt; Abfragen bleiben möglich.

Andere tatsächlich geänderte Hardwareparameter erfordern DisableBeforeConfig.
Bei einem Speicherfehler bleiben die bisherigen RAM-Timingwerte und der
Haltezustand erhalten; SettingsSaveFailed wird ausgegeben. Enable bleibt durch
StorageError gesperrt, bis eine erfolgreiche Speicherung den Fehler behebt.
Ein bereits aktivierter Motor wird wegen einer fehlgeschlagenen Timingänderung
nicht stromlos gemacht. Bei anschließendem Move gelten die bisherigen Werte.

## Antwortformate und Kompatibilität

| Befehl | Erfolg / Abfrage ohne Argument |
| --- | --- |
| StepperSpeed 1600 / StepperSpeed | `{"StepperSpeed":1600}` |
| StepperAccel 8000 / StepperAccel | `{"StepperAccel":8000}` |
| StepperMicrosteps 16 | `{"StepperMicrosteps":16}` |
| StepperRsense 0.12 | `{"StepperRsense":0.120000}` |
| StepperMode SpreadCycle | `{"StepperMode":"SpreadCycle"}` |
| StepperCurrent, StepperHoldCurrent, StepperCurrentLimit | Eigener Befehlsname mit ganzzahligem mA-Wert |
| StepperAddress | Eigener Befehlsname mit 0…3 |
| StepperReverse, StepperInterpolation, StepperHoldAfterMove | Eigener Befehlsname mit 0/1 |
| StepperEnable ohne Argument | `{"StepperEnable":0}` oder `1` |

Fehler bleiben befehlsspezifische Objekte, beispielsweise
`{"StepperSpeed":{"Error":"Busy"}}`. Grenzen bleiben Speed 1…200000 STEP-Pulse/s,
Accel 1…1000000 STEP-Pulse/s². Der Parameter ist eine ganze positive Zahl.
Erfolgreiche Setterantworten enthalten jetzt den Wert statt Error=None. Skripte,
die ausdrücklich das bisherige Setter-Erfolgsobjekt auswerten, müssen dies selbst
berücksichtigen; Berry-Dateien wurden in diesem Auftrag nicht bearbeitet.

StepperEnable mit 0/1 behält Error/State/Enabled. StepperMove behält
Accepted/MoveId/Error. StepperStatus behält das äußere Objekt Stepper und alle
bisherigen Felder außer der ausdrücklich entfernten Provisorisch-Kennzeichnung.
Insbesondere bleiben Enabled, Busy, Error, Speed, Accel, Microsteps, HoldAfterMove,
LastMoveId, LastResult und LastPulseCount unverändert verfügbar. Keine neuen
Detailstufen: der explizite Status liefert weiterhin auch StreamDiagnostic.

Reguläre Telemetrie enthält keine Stepper-Diagnose mehr. Berry kann sie weiterhin
mit tasmota.cmd("StepperStatus", true) explizit abrufen. Der zweite Parameter
reduziert Logging und ersetzt keine Abonnement-/Ereignissteuerung.

Terminale Ereignisse bleiben `Stepper#State` mit MoveId, State, Requested,
Executed, ExecutedKnown, Error und Unit. MQTT/Rules/Berry-Weiterleitung und
Bootkennung/Auftragszähler sind unverändert. Kein automatischer Bewegungsstart.

## Rsense

StepperRsense ist der Hardwareparameter für die Stromformel, Default 0.12 Ω;
zulässig sind 0.01…1.0 Ω mit bis zu sechs Dezimalstellen. Zusätzlich muss die
gewählte Stromkonfiguration in den TMC2209-Registern darstellbar sein. Der Wert
wird persistent gespeichert und beim nächsten Enable an das Backend übergeben.
Keine Festverdrahtung auf 0.12 Ω und keine Ersatzberechnung mit einem anderen Wert.

Die Konfigurierenden wählen den Hardwarewert. Weboberfläche und Status enthalten
keine provisorische Bewertung. RsenseConfigured bleibt als Kompatibilitätsfeld
true für die validierte Konfiguration. Das alte Dateifeld RsenseSet wird für
Schema-1/2/3-Kompatibilität weiter gelesen und geschrieben, ist aber keine
Freigabesperre mehr; auch Altdateien mit RsenseSet=0 verwenden ihren Rsense-Wert.

## Betroffene Implementierung

- `include/tmotor_runtime.h`: Transaktion, Prüfung erlaubter Idle-Änderungen,
  Ausschluss von Move/Enable und unveränderter Fehler-/Positionszustand.
- `include/tmotor_backend.h`: reine Übernahme der Timingwerte für den nächsten Move.
- `include/tmc2209_tasmota.h`: Persistenz in der Transaktion, bereinigter Status.
- `include/tmc2209_settings.h`, `tmotor_motion.h`, `tmotor_hardware.h`: normale
  Rsense-Konfiguration und kompatible Behandlung alter Dateifelder.
- `include/tmc2209_web.h`: sachliche Hardwareparameterdarstellung.
- `xdrv_125_generic_stepper.ino`: kurze Antworten und expliziter Status,
  kein großes Diagnoseobjekt in FUNC_JSON_APPEND.
- Hosttests und `tools/check-tmotor-dispatch-stack.py`: Verhalten, JSON-Felder und
  getrennte Status-Stackreservierung prüfen. Keine Vergrößerung des Taskstacks.

## Manuelle OTA-/Hardwareprüfung (nicht ausgeführt)

1. OTA-Datei `build_output/firmware/tasmota32-tmotor-hwtest.bin` über die bestehende
   Tasmota-Updatefunktion installieren, sofern der Nutzer den Test freigibt.
   Nicht die factory.bin für OTA verwenden. Vorhandene GPIOs und Konfiguration
   danach mit StepperStatus prüfen. Nach Neustart muss Enabled=false bleiben.
2. Für den Halteversuch deaktiviert `StepperHoldAfterMove 1` einstellen;
   vorhandene Strom-, Rsense- und Mikroschrittwerte beibehalten. StepperEnable 1
   ausführen; Error=None, Enabled=true, Initialized=true, Busy=false prüfen.
3. Einzeln `StepperSpeed 160` und `StepperAccel 800` senden. Erwartet exakt
   die jeweiligen skalaren Antworten. StepperStatus: neue Werte, gleiche
   Position/MoveId, weiterhin Enabled/Initialized=true, Busy=false.
4. Bei freier Mechanik `StepperMove 160` ausführen und den zugehörigen Completed-
   Abschluss abwarten. LastPulseCount=160, HoldAfterMove=true, Enabled=true prüfen.
5. **Ohne Disable** `StepperSpeed 1600`, `StepperAccel 8000` ausführen, Status
   prüfen, denselben Bewegungsauftrag erneut ausführen und Ergebnis zuordnen.
6. Busy separat prüfen: während eines ausreichend langen, kontrollierten Moves
   Speed/Accel ändern. Erwartet Error=Busy, keine Änderung der Werte oder Fahrt.
   Stop beendet den Auftrag wie bisher mit Aborted und ungültiger Position.
7. Im Idle `StepperSpeed 0`, `StepperAccel 1000001` prüfen: Bereichsfehler,
   keine Änderung. Rsense-/Microstep-Änderung bei Enabled=true muss weiterhin
   DisableBeforeConfig liefern. Zum Schluss StepperEnable 0.
8. Persistenz bei späterem manuellen Neustart prüfen: Timingwerte bleiben,
   Enabled bleibt false. Bei Fehlern keine automatische Wiederholung/Dosierung.

Lokale Build-/Host-/Stacknachweise und Artefaktprüfsummen stehen in
`tmc2209-idle-config-results.json`. Hosttests simulieren IO; sie ersetzen keine
Prüfung der Haltestromkontinuität oder des Laufverhaltens am realen Board.

## Lokale Ergebnisse

Zehn Host-Testläufe mit UBSan bestanden. Stackprüfung: Xdrv125=192 Bytes,
explizites CmndStepperStatus=2752 Bytes; keine Statusreservierung im Setterpfad.
RMT-Encoder, Reset, Callback, Copy-Encoder und Timer liegen laut ELF im IRAM.

| Buildziel | Ergebnis | Gelinkter Flash (Bytes) | Statisches RAM (Bytes) |
| --- | --- | ---: | ---: |
| tasmota32-tmotor-stepper | SUCCESS | 1397706 | 60428 |
| tasmota32-tmotor-hwtest | SUCCESS | 1437322 | 60852 |
| tasmota32c3-tmc2209 | SUCCESS | 2289140 | 65152 |

OTA-Datei: 1437888 Bytes; 1511232 Bytes Platz in der App-Partition.
SHA256: `0f3ccec001d2f500e2aac96b5e3e3e545badce7332e89e2fa6fd34e97bebb80f`.
C3 ist ein Kompatibilitätsbuild, kein Nachweis eines real funktionierenden
PCNT-Bewegungsbackends. Kein Hardwaretest für diese Änderung durchgeführt.
