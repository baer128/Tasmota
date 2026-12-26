# StepperEnable: erfolgreicher Befehl, anschließend Disabled

Ausgangsstand: `8d86feb`, Branch `feature/tmc2209-fish-feeder`.

## Nachgewiesene Softwareursache

`CmndStepperEnable` ruft `Runtime::enable()` synchron auf. Konfigurations- und
Sicherheitsprüfung, GPIO-Zuordnung, UART-Reservierung, echte Registerprüfung,
RMT-Reservierung und `powerOn()` müssen erfolgreich sein, bevor `enabled_=true`
und `Error:None` zurückgegeben werden. Es gibt keine ausstehende asynchrone
Initialisierung, deren bloße Annahme als Erfolg ausgegeben wird. Die asynchrone
Ausführung betrifft erst Bewegungsaufträge.

Der Fehler lag im anschließenden Lebenszyklus: Xdrv125 behandelte
`FUNC_SAVE_SETTINGS` und `FUNC_SAVE_BEFORE_RESTART` gemeinsam mit Neustart und
Interrupt-Stopp. Auch im aktivierten Stillstand rief er `Runtime::stop()` auf.
Ohne laufenden Auftrag meldet dieser Stop keinen Fehler, deaktiviert aber EN,
gibt UART/RMT frei und setzt `enabled_=false`.

`SettingsSave()` in `tasmota/tasmota_support/settings.ino` ruft
`FUNC_SAVE_SETTINGS` **vor** der CRC-Prüfung auf, also auch ohne tatsächliche
Flashänderung. Der periodische SaveData-Zähler in `support_tasmota.ino` stößt
SettingsSave an. Zudem verwendet `SettingsSaveAll()` den vermeintlichen
Restart-Hook auch beim normalen Konsolenbefehl `SaveData`.

Der Status koppelt Initialized, Communication und RegistersApplied an Enabled.
Deshalb bedeutet deren späterer Wert false nicht, dass die erste UART-Prüfung
fehlgeschlagen war. Das genaue Fehlerbild wurde mit dem alten Quellstand und
simuliertem UART reproduziert:

```text
Enable response: {"StepperEnable":{"Error":"None"}}
Enabled immediately: 1
Nach FUNC_SAVE_SETTINGS: State Disabled, Error None, Enabled false,
Initialized false, Communication false, RegistersApplied false.
```

Das beweist den Softwarepfad. Ohne zeitlichen Konsolenmitschnitt des Boards ist
nicht bewiesen, welcher konkrete Hook auf dem Benutzergerät ausgelöst hat.
Auch ein ausdrückliches Stop, ein Neustart-/Interrupt-Hook oder eine Rule kann
nach einer erfolgreichen Initialisierung abschalten. Ein UART-Fehler selbst
wird dagegen als Fehler/Fault gemeldet, nicht als erfolgreicher Enable-Abschluss.

## Korrektur und Sicherheitsverhalten

- Normales Speichern lässt einen aktivierten, stillstehenden Treiber aktiviert.
  Es gibt dann keine laufende RMT-Pulsausgabe, die Flashzugriffe gefährden könnten.
- Während einer tatsächlichen Bewegung bleibt der bisherige Speicher-Schutzstopp
  erhalten: EN HIGH, Aborted-Ereignis, unbekannte Teilposition. Kein automatischer
  Wiederanlauf. Die generelle Flash-/RMT-Politik wird nicht gelockert.
- Interrupt-Stopp und echter Neustart deaktivieren weiterhin auch den Stillstand.
  Reentrante Enable-Aufrufe während dieser Hooks bleiben gesperrt.
- Enable antwortet jetzt zusätzlich mit dem tatsächlichen `State` und `Enabled`
  **zum Antwortzeitpunkt**. Erfolgreich beispielsweise:
  `{"StepperEnable":{"Error":"None","State":"Enabled","Enabled":true}}`.
- `StepperStatus`/Telemetrie enthalten `DisableReason`: Boot, Command, Completed,
  SettingsSave, InterruptStop, Restart, InitializationFailed oder einen konkreten
  Laufzeitfehler wie CommunicationLost. Das Feld beschreibt den letzten
  Abschaltgrund; `Error` bleibt für das eigentliche Fehlerergebnis maßgeblich.
- Fehlgeschlagene Initialisierungen liefern weiterhin einen Fehler und
  Enabled=false. Die aktuellen Prüfungen werden nicht umgangen. Nachträgliche
  Kommunikationsfehler werden beim zyklischen Monitoring erkannt und abgeschaltet.

Geändert: `include/tmotor_runtime.h`, `include/tmc2209_tasmota.h`,
`tasmota/tasmota_xdrv_driver/xdrv_125_generic_stepper.ino` und
`tests/stepper/test_universal.cpp`. Keine Änderung des UART-Backends, der
Strompolitik, GPIO-Belegung, Partitionierung oder des OLED-Treibers.

## Tests und Boardprüfung

Hosttests mit UBSan: acht Läufe bestanden. Neu geprüft: Enable bleibt über
wiederholte Speicher-Hooks aktiv; Status und Antwort stimmen überein; kein
STEP-Auftrag entsteht; UART-Ausfall und UART-/RMT-Allokationsfehler melden keine
falsche Erfolgsantwort; nachträglicher Kommunikationsverlust schaltet ab;
Neustart-/Interrupt-Stopp und Speicher-Abbruch einer Bewegung bleiben erhalten.

Die Baseline-Reproduktion liegt in `build_output/logs/tmc2209-enable-baseline.log`,
die Hosttests in `build_output/logs/tmc2209-enable-host.log`. Build und
Firmware-Prüfsummen stehen in `tmc2209-enable-results.json`.
Die frühere Datei `tmc2209-results.json` dokumentiert den Vorgängerbuild;
deren Firmware-Prüfsummen gehören nicht zum korrigierten OTA-Image.

Nach einer separat vom Benutzer durchgeführten Firmwareaktualisierung, weiterhin
**ohne angeschlossenen Motor und ohne StepperMove**:

1. Tatsächlich vorhandene Versorgung, GPIO-Zuordnung, Adresse 3 und Rsense-Eingabe
   prüfen. Eine nur vorgesehene 12-V-Versorgung ist kein Nachweis funktionierender
   TMC-Versorgung. Enable kann die Endstufe bestromen, erzeugt aber keine STEP-Pulse.
2. `StepperHardwareTest 3 CONFIRM_POWER_WIRING_EN`: Kommunikation, Registerprüfung
   und Cleanup müssen erfolgreich sein; EN bleibt dabei deaktiviert.
3. `StepperEnable 1`: Error None, State Enabled, Enabled true erwarten.
4. Direkt `StepperStatus`: Initialized, Communication, Enabled und RegistersApplied
   true, Busy false erwarten. Auch nach mehreren Sekunden erneut prüfen.
5. `SaveData` **ohne Zahlenparameter** ausführen. Das löst denselben Speicherpfad aus,
   ohne das konfigurierte Speicherintervall zu ändern. Danach `StepperStatus`:
   weiterhin Enabled, DisableReason None. Diese Prüfung reproduziert gezielt den Fix.
6. `StepperEnable 0`: Disabled und DisableReason Command erwarten.
7. Bei unerwartetem Abschalten vollständigen Status samt Error, StorageError und
   DisableReason sowie den zeitlichen Konsolenmitschnitt aufbewahren. Nicht mit
   automatischem Wieder-Enable überdecken.

Keine Hardwarezugriffe, Flashvorgänge oder GitHub-Veröffentlichungen durch den Agenten.
