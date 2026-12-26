# SettingsSave und HoldAfterMove

Stand: 2026-12-26. Ausgangspunkt `cf6be11`, Branch
`feature/tmc2209-fish-feeder`. Universeller Treiber, keine Futterlogik.

## Befund und Speicherverhalten

Der Benutzer hat UART, Freigabe, STEP/DIR/RMT, Rampen und asynchrone Abschlüsse
am LILYGO T-Motor mit 17HE19-2004S erfolgreich getestet. Die vorher vermutete
STEP-Störung war nicht bestätigt; sehr niedrige Geschwindigkeit und Beschleunigung
erschwerten die Beobachtung. Impulszeiten und Rampenform bleiben unverändert.

`SettingsSave(0)` ruft normalerweise `FUNC_SAVE_SETTINGS` vor der CRC-Prüfung auf.
Der Treiber stoppte dabei bisher jeden aktiven Auftrag, auch ohne tatsächliche
Flashänderung. `FUNC_SAVE_BEFORE_RESTART` ist ebenfalls kein zuverlässiger
Neustartindikator: `SettingsSaveAll()` verwendet ihn auch beim SaveData-Befehl.

Jetzt verschiebt eine kleine, mit `ESP32 && USE_TMC2209` geschützte Integration
am Eingang von `SettingsSave` normale Speichervorgänge während einer Fahrt.
Ein Pending-Bit fasst wiederholte Anforderungen zusammen. Der Treiber-Loop holt
den Save nach Ende/Abbruch nach, vor der Zustellung des Abschlussereignisses.
Das funktioniert auch bei `SaveData 0` nach einem expliziten Speicheraufruf.
Die bestehende CRC-Prüfung entscheidet weiterhin, ob wirklich Flash geschrieben
werden muss. Es gibt keine zusätzlichen periodischen Schreibvorgänge.

Die beiden Speicher-Hooks schalten selbst nicht mehr ab. Tatsächlicher Neustart
(`FUNC_ABOUT_TO_RESTART`), Interrupt-Stopp/OTA und Fehler schalten weiterhin ab.
Erzwungene `SettingsSave(1/2)`-Aufrufe werden nicht verschoben; eine laufende Fahrt
wird vorher mit `DisableReason: ForcedSettingsSave` abgebrochen. Wie bei Stop
bleibt ihre Endposition unbekannt. Das ist keine globale Flash-Sperre: andere
Dateisystem-/Berry-/Upstream-Schreibpfade werden nicht abgefangen. Änderungen der
Motoreinstellungen bleiben während einer Fahrt und bei aktiviertem Motor gesperrt.

Die neuen Funktionen wurden vom Agenten nicht auf Hardware getestet, geflasht
oder veröffentlicht. Hosttests verwenden simulierte UART-/RMT-/GPIO-/Dateisystem-
und HTTP-Schnittstellen. Die Simulation periodischer Saves ist kein vollständiger
Tasmota-Scheduler- oder elektrischer Echtzeittest.

## HoldAfterMove: Bedienung und Sicherheit

- `StepperHoldAfterMove` liefert `{"StepperHoldAfterMove":0}` oder `1`.
- `StepperHoldAfterMove 0` (Standard): erfolgreicher Abschluss deaktiviert EN
  und gibt UART/RMT frei. Vor der nächsten Fahrt erneut Enable erforderlich.
- `StepperHoldAfterMove 1`: erfolgreicher Abschluss beendet nur die RMT-Ausgabe,
  behält EN LOW, UART, Kanal und Encoder. Folgefahrt direkt mit StepperMove,
  keine Register-Neuinitialisierung und kein zwischenzeitliches EN HIGH.
- Setzen nur bei deaktiviertem Motor; sonst `DisableBeforeConfig` oder `Busy`.
  Ungültige Werte werden abgewiesen. Abfragen sind jederzeit möglich.
- Web: **Configure TMC2209 → Hold after completed move → Off/On**, anschließend
  bestätigtes Speichern. Dieselben Validierungs- und Abschaltbedingungen gelten.
- `/tmc2209.json` verwendet Schema Version 2. Version 1 wird weiterhin gelesen
  und setzt HoldAfterMove auf false, ohne Flashänderung beim Boot. Erst eine
  spätere Einstellungsänderung schreibt Version 2. Alte Firmware kennt Version 2
  nicht: vor einem Downgrade die bisherige Konfigurationsdatei sichern.
- Nach einem Neustart bleibt EN HIGH; weder Enabled noch Position werden
  persistent restauriert. HoldAfterMove ist eine Richtlinie, keine Freigabe.
- Stop/Enable 0 während der Fahrt: Aborted/Stopped, EN HIGH, Position ungültig.
  Fehler: Failed, EN HIGH, Position ungültig. Neustart/Interrupt-Stopp ebenfalls
  deaktivieren. Bei Abbruch keine Haltefunktion und keine Bremsrampe.
- Stop/Enable 0 im gehaltenen Stillstand: deaktiviert ohne neuen Bewegungsauftrag;
  der relative Zähler bleibt erhalten. Er ist niemals mechanisch rückgemessen.
- Status im gehaltenen Stillstand: Enabled=true, Busy=false, State=Enabled,
  Initialized=true, RegistersApplied=true, HoldAfterMove=true, DisableReason=None.
  UART-Überwachung läuft weiter; Kommunikationsverlust deaktiviert den Motor.

Die vorhandenen Register `IHOLD_IRUN` (IRUN=6, IHOLD=2, IHOLDDELAY=1 bei
200/85 mA und 0,12 Ohm), `TPOWERDOWN=20` und digitaler Stromregelung bleiben
unverändert. Der TMC2209 übernimmt die Absenkung nach Stillstandserkennung und
der programmierten Verzögerung, nicht synchron zum Completed-Ereignis. Die
nominalen Ströme sind etwa 198,874/85,232 mA RMS, nicht gemessene Wicklungsströme.
Grundlage: [TMC2209-Datenblatt Rev. 1.09, Register IHOLD_IRUN/TPOWERDOWN und
Kapitel 9](https://www.analog.com/media/en/technical-documentation/data-sheets/TMC2209_datasheet_rev1.09.pdf).
Die physische Haltestromabsenkung ist noch am Board zu prüfen.

## Hardwaretest nach eigenständig durchgeführtem OTA-Update

OTA: `build_output/firmware/tasmota32-tmotor-hwtest.bin` (nicht factory.bin).
Bestehende Strom-, Pin- und Rsense-Konfiguration beibehalten, freie Motorbewegung
und passende Versorgung sicherstellen. Befehle einzeln ausführen und Antworten
prüfen; Abschluss abwarten, keine Move-Befehle in eine unbedingte Backlog-Kette.

```text
StepperEnable 0
StepperReset
StepperSpeed 400
StepperAccel 800
StepperHoldAfterMove 0
SaveData 1
StepperEnable 1
StepperMove 1600
```

Die Fahrt dauert ungefähr 4,5 Sekunden, also über mehrere Speicherintervalle.
Bei 1/16 entspricht sie einer halben Motorumdrehung. Erwartet: genau ein Completed,
Executed=1600, PositionValid=true, anschließend Disabled/EN HIGH und
DisableReason=Completed. Kein SettingsSave-Abbruch. Speed/Accel sind Mikroschritte/s
bzw. Mikroschritte/s²; diese Werte sind ein Testvorschlag, keine Lastfreigabe.

```text
StepperHoldAfterMove 1
StepperHoldAfterMove
StepperEnable 1
StepperMove 1600
```

Nach Completed `StepperStatus`: Enabled=true, Busy=false, HoldAfterMove=true.
Nach der Stillstandsabsenkung Haltemoment und thermisches Verhalten prüfen.
Dann ohne Enable direkt `StepperMove -1600`: ein weiteres Completed, keine
zwischenzeitliche Deaktivierung. Danach `StepperEnable 0` muss sicher abschalten.

Abbruch separat prüfen: Enable 1, Move 1600, während der Fahrt StepperStop.
Erwartet Aborted/Stopped, EN HIGH, PositionValid=false. Vor weiteren Fahrten
manuell prüfen/ausrichten und deaktiviert `StepperReset` ausführen.

Persistenz prüfen: deaktivieren, gespeichertes HoldAfterMove=1 belassen und
explizit `Restart 1`. Nach Boot müssen HoldAfterMove=true und Enabled=false
erscheinen; keine Bewegung. Auch die Auswahl in der Webkonfiguration prüfen.
Zum sicheren Abschluss immer `StepperEnable 0`.

## Lokale Validierung und Artefakte

Implementierung: `34c1579` (Speichern verschieben), `3507d4c` (HoldAfterMove).
Firmware-Quellstand: `3507d4c`; nachfolgende Dokumentationscommits ändern keine
Firmwarequellen. Alle acht Host-Testläufe mit UBSan bestanden. Auch der
Zwischenbuild für die Speicher-Korrektur war erfolgreich.

Finaler PlatformIO-Release-Build `tasmota32-tmotor-hwtest`: SUCCESS, keine
Compilerwarnungen im Protokoll. Das Environment wurde vorher bereinigt; der
inhaltlich validierte Build-Cache wurde weiter benutzt (3 Compiling-Einträge,
1791 Cache-Abrufe). Vollständiger Link und Erzeugung der Firmwareartefakte.

| Messwert | Ergebnis |
| --- | ---: |
| Verlinkter Flash-Code | 1.427.382 Byte |
| Statischer RAM | 60.724 Byte |
| OTA-Dateigröße | 1.427.952 Byte |
| App-Partition | 2.949.120 Byte |
| Rest in App-Partition | 1.521.168 Byte |
| Factory-Dateigröße | 2.345.456 Byte |

OTA-SHA256:
`fb003ff08149dbd5f2121ba3bf783f8668faae5c64ea0748e7e1f7c55a85ab2e`.
Factory-SHA256:
`a63eee95d55dd398e953b92c1619ae66768db5db5403a4c274e4ff40e86b550f`.

Offline geprüft: ESP32/DIO/4-MB-Imageheader, Segment-Prüfsumme, eingebetteter
SHA256, Factory-App an Offset 0xE0000, Bootloader/Boot-App/Safeboot/Partitionen.
Partitionierung, Safeboot und OLED-Konfiguration sind unverändert. STEP-Generator
und Rampenfunktionen wurden zusätzlich exakt gegen `cf6be11` verglichen:
unverändert. RAM ist der Linkerwert, kein gemessener Laufzeit-/Heapverbrauch.

Protokolle: `build_output/logs/tmc2209-save-hold-host.log`,
`tmc2209-save-hold-clean.log`, `tmc2209-save-hold-build.log` im selben Verzeichnis.
Prüfsummen, Dateiliste, Testumfang und Grenzen:
[maschinenlesbare Ergebnisse](tmc2209-save-hold-results.json).
