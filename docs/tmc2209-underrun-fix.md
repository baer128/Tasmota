# RMT StreamUnderrun: Planeroptimierung und belastbare Diagnose

Ausgangsstand: `0680f13`. Nutzerbericht: reale Fahrt 1600 Pulse, Speed 10000,
Accel 50000, Microsteps 16, Interpolation und HoldAfterMove aktiv, Adresse 3.
Akzeptierter Auftrag endet mit StreamUnderrun; Sicherheitsabschaltung funktioniert.
Keine Hardwarezugriffe oder Flashvorgänge durch den Agenten.

## Befund und Grenzen der Ursachenbestimmung

Die bisherige Fehlermeldung unterschied drei Bedingungen nicht: leerer
Produzentenring vor Planende, unvollständiger Plan trotz ProducerDone sowie
Copy-Encoder ohne Fortschritt. `LastPulseCount:-1` ist hier erwartbar: Bei einem
Encoderfehler wird die erfolgreiche Abschlussauslesung des PCNT nicht erreicht.
Es ist kein Beweis für null physisch ausgegebene Impulse.

**Aus dem vorliegenden Hardwarelog lässt sich die konkrete Unterlaufstelle noch
nicht eindeutig bestimmen.** Ein echter RMT-RAM-Unterlauf ist ebenfalls nicht
bewiesen. Nachgewiesen und korrigiert ist eine erhebliche vermeidbare Last des
Nachschubplaners, die einen echten Produzenten-Unterlauf begünstigt.

Für die gemeldete Fahrt erzeugt der Planer 1470 Intervall-Lauflängen. Die alte
Suche berechnete dafür 14352 Schrittintervalle: auch bei Einzelpulsläufen wurde
die restliche Rampenhälfte binär durchsucht; Rampenkonstanten und Wurzeln wurden
wiederholt berechnet. Der optimierte Planer benötigt 1600 Auswertungen. Die
Parameterabhängigen Wurzeln werden einmal pro Auftrag berechnet. Dies ist ein
Nachweis verringerter Rechenarbeit, keine gemessene ESP32-Laufzeitbeschleunigung.

Bei 1600 Pulsen und Accel=50000 ist das Profil dreieckig: die erreichte Spitze
liegt bei etwa 8944 Pulsen/s, nicht bei 10000. Die Dauer liegt ungefähr bei
0,359 s inklusive Setup/Rundung. Der Fehler ist daher bereits unterhalb des
10-kHz-Plateauziels relevant.

## Prüfung der Architektur

- 256 RMT-Symbole, 128 je Nachfüllhälfte; zusätzlich 512 Intervall-Lauflängen im
  Produzentenring. Das sind zwei verschiedene Puffer mit unterschiedlichen
  Zuständen. Keine Vergrößerung als bloßer Ersatz für Ursachenbehandlung.
- `RMT_ENCODING_MEM_FULL` ist normales Flusskontrollverhalten. Sowohl ein kopiertes
  Symbol mit COMPLETE|MEM_FULL als auch null kopierte Symbole mit MEM_FULL werden
  akzeptiert. Ein noch nicht kopiertes Symbol bleibt pending. Die Regression
  prüft beide Übergänge; dafür wird kein Unterlauf ausgelöst.
- Der offizielle IDF-5.5.5-Copy-Encoder bestätigt genau diese Semantik:
  [rmt_encoder_copy.c](https://raw.githubusercontent.com/espressif/esp-idf/v5.5.5/components/esp_driver_rmt/src/rmt_encoder_copy.c).
- Geschwindigkeits-/Beschleunigungsrechnung bleibt außerhalb des Interrupts.
  Der Encoder erzeugt Symbole aus vorbereiteten Lauflängen; keine Wurzelrechnung
  oder Allokation im ISR-Pfad. IRAM muss anhand der gelinkten Firmware geprüft
  werden, nicht allein anhand der Quelltextattribute.
- Der Planer läuft auf demselben Kern wie sein Besitzer. Priorität jetzt 2 statt
  1 (Arduino-loopTask verwendet 1), höchstens 64 Läufe pro Arbeitsrunde, danach
  ein Tick Pause (CONFIG_FREERTOS_HZ=1000, also 1 ms). Damit erhält der Nachschub Vorrang vor normaler Haupttaskarbeit,
  ohne eine unbeschränkte hochpriorisierte Schleife einzuführen.
- Der SPSC-Ring verwendet weiterhin release/acquire-Publikation. Der Produzent
  wird nach deaktiviertem RMT auf demselben Kern gelöscht. Diagnosezähler werden
  erst danach kopiert: keine ungeschützten Live-Lesezugriffe auf ISR-/Taskdaten.
- PCNT wird vor der Ausgabe eingerichtet; seine GPIO-Eingangsroute ergänzt den
  vorhandenen RMT-Ausgang. Es findet keine PCNT-Initialisierung pro Impuls oder
  RMT-Pufferwechsel statt. Beim gemeldeten 1600-Pulse-Auftrag wird der registrierte
  30000er-Grenzwert nicht erreicht: kein periodischer PCNT-Überlaufinterrupt in
  dieser Fahrt. Kein Beleg für PCNT als Ursache dieses StreamUnderrun.
- 8-MHz-Auflösung, 1-us-HIGH-Zeit, DIR-Setup und alle Pulseintervalle bleiben
  unverändert. Normaler SettingsSave bleibt verschoben; beliebige andere
  Flashzugriffe sind weiterhin nicht garantiert cache-sicher.

## Änderungen

1. Rampenkonstanten einmal berechnen; letztes ausgewertetes Intervall cachen.
2. Einzelpulsläufe direkt erkennen, Plateau direkt zusammenfassen. Für längere
   Läufe erst exponentiell eingrenzen und nur im gefundenen Bereich binär suchen.
3. Produzentenpriorität 2 mit weiterhin begrenzten Paketen und Pausen.
4. Erste Fehlerursache erhalten: Ein späterer Fristfehler überschreibt einen
   bereits erkannten Produzentenfehler nicht mehr. Beide bleiben fatal.
5. Nach Abschluss/Abbruch eine RAM-Diagnose festhalten, unabhängig von der
   anschließenden Freigabe von UART/RMT/PCNT. Keine zusätzlichen Flashschreibungen.
6. Statuspuffer an die zusätzlichen Felder anpassen.

## StreamDiagnostic in StepperStatus

| Feld | Bedeutung |
| --- | --- |
| Valid | Abgeschlossener Snapshot vorhanden; bei neuem Move zunächst false |
| Cause=None | Kein erkannter Streamfehler; äußeren Error ebenfalls beachten |
| Cause=ProducerEmpty | Ring vor vollständigem Plan leer; kein normaler RMT-Pufferwechsel |
| Cause=CopyNoProgress | Copy-Encoder liefert 0 ohne MEM_FULL |
| Cause=PlanCountMismatch | Produzent fertig, aber vorbereitete Pulssumme passt nicht |
| Cause=RefillDeadline | Vor oder nach Nachfüllen ist die Frist der schon gepufferten Symbole überschritten |
| ProducerDone, PlannedSteps, QueuedRuns | Produzent-/Ringzustand **beim Anhalten**, nicht zwingend beim ersten Fehler |
| PreparedSteps | Vom Encoder vorbereitete Pulse; kein physisch gemessener Zähler |
| EncodeCalls, BufferYields | Aufrufe und normale MEM_FULL-Rückgaben |
| MaxEncode_us | Längster Encoderaufruf, einschließlich erster Vorfüllung im Taskkontext |
| MaxPlanBatch_us | Längste fertig gemessene Produzentenrunde nach dem Start |
| Prefill_us | Dauer der initialen begrenzten Vorfüllung, getrennt von laufenden Batches |
| PlanEvaluations | Zahl tatsächlich berechneter Intervallwerte |
| MinQueuedRuns | Kleinster vom Verbraucher beobachteter Ringfüllstand; 0 am normalen Ende ist zulässig |
| CopyState, CopyCount | Flags und Symbolzahl des letzten Copy-Encoder-Aufrufs |

Die Zusatzdaten sind RAM-Zähler, keine extern gemessenen Echtzeitgarantien.
`PreparedSteps` darf nicht als `Executed` interpretiert werden. Fehler behalten
ExecutedKnown=false, PositionValid=false und abgeschaltetes EN, auch bei
HoldAfterMove=1. Ein Produzent kann bis zum Abschalten noch Daten publizieren;
QueuedRuns beim Anhalten kann deshalb trotz ProducerEmpty wieder größer null sein.

## Regressionen und nächster Hardwaretest

Host zuerst: exakt gemeldete Konfiguration, Vorwärts- und Rückwärtsfahrt mit
Halten. Pro 128-Symbol-Nachfüllung nur zwei simulierte 64-Lauf-Produzentenrunden
statt der bisherigen acht; kein ständig künstlich vollgehaltener Ring. Jeden
Pulsabstand gegen die bisherige Referenzrechnung prüfen. Normale MEM_FULL-Wechsel
und den 0-Symbole/MEM_FULL-Wiederholungsfall separat prüfen. Echten fehlenden
Nachschub, CopyNoProgress und verspätete Verarbeitung weiterhin als Fehler
injizieren. Danach die bestehenden Millionenfälle bei 10/50/100/200 kHz,
Abbruchphasen, PCNT-Zählabweichungen, Ressourcenfehler und Einstellungen prüfen.

Das ist keine FreeRTOS- oder ESP32-Laufzeitsimulation. Sie beweist weder, dass die
alte Hardwareursache allein CPU-Last war, noch dass die neue Firmware auf dem
Board bereits fehlerfrei läuft.

Nach eigenständig durchgeführtem OTA-Update, freie Mechanik und geprüfte bisherige
Stromwerte beibehalten, Befehle einzeln:

```text
StepperEnable 0
StepperMicrosteps 16
StepperSpeed 10000
StepperAccel 50000
StepperInterpolation 1
StepperHoldAfterMove 1
StepperReset
StepperEnable 1
StepperMove 1600
```

Nach dem Ergebnis `StepperStatus` ausführen und die **vollständige** Ausgabe
sichern. Erwartet: Completed, LastPulseCount=1600, Enabled=true, PositionValid=true,
StreamDiagnostic.Valid=true und Cause=None. Danach ohne erneutes Enable
`StepperMove -1600`, Ergebnis abwarten, Status sichern. Zum Abschluss
`StepperEnable 0`.

Bei erneutem Fehler nicht automatisch wieder starten. Vollständigen Error und
StreamDiagnostic sichern, insbesondere Cause, ProducerDone, PlannedSteps,
PreparedSteps, QueuedRuns, PlanEvaluations und Laufzeiten. Erst danach deaktiviert
prüfen/ausrichten und bei Bedarf StepperReset ausführen.

Erst nach erfolgreicher Wiederholung dieses Falls die längeren 10-kHz-Tests und
danach 50/100/200 kHz nach [Streaming-Hardwaretestplan](tmc2209-streaming.md)
angehen. Kurze 1600-Pulse-Fahrten mit unverändertem Accel=50000 erreichen diese
höheren Frequenzen nicht. Keine automatische Stromerhöhung bei Problemen.

## Lokale Validierung

- `./tools/test-stepper.sh`: neun Testläufe bestanden, mit UBSan und strikten
  Compilerwarnungen. Einschließlich exaktem 1600-Pulse-Fall vor den höheren
  Frequenzen, gleicher Pulsfolge, normalen Pufferwechseln und Fehlerabschaltung.
- `./tools/build-tmotor.sh -e tasmota32-tmotor-hwtest`: SUCCESS, 153 s;
  vollständiger Firmware-Link und OTA-/Factory-Erzeugung mit Buildcache.
- Gelinkter Flashverbrauch: 1435954 Bytes; statisches RAM: 60852 Bytes.
  Laufzeit-Heap, Task-Auslastung und reale ISR-Latenzen wurden nicht gemessen.
- ELF-Prüfung: StreamEncoder::encode/reset, HardwareBackend::txDone,
  rmt_encode_copy und esp_timer_get_time liegen in `.iram0.text`.
  Encode-Disassembly enthält direkte Timeraufrufe und den indirekten
  Copy-Encoder-Aufruf, keine Float-/Wurzel- oder Allokationshelfer.
- Firmwaregrößen, SHA256, Partitions-/Safebootvergleich und getestete
  Quelldateien: siehe `tmc2209-underrun-results.json`.
- Kein Flashen, kein Push und keine automatisch ausgelösten Hardwaretests.
