# StepperSpeed: DoubleException und unnötiger Dispatcher-Stack

## Ausgangsdaten und ELF-Zuordnung

Nutzerbericht: ESP32-PICO-D4, Konsole `StepperSpeed`, Firmware
`2026-12-26T21:20:09`. Der genaue Parameter und ein vollständiger UART-Panicdump
mit A0/A1 liegen nicht vor; nur gespeicherte INFO3-Absturzdaten. Es wurden keine
neuen Hardwaretests angefordert oder ausgeführt.

Die vor dem Build vorhandene ELF enthält `Dec 26 2026` und `21:20:09`.
SHA256: `ec6b9defd86dc5bc242e329b20bd508439f1743597f261e3a224c0b0c51a96fb`.
Sie stimmt mit `tmc2209-underrun-results.json` überein. Vor jeder Änderung wurde
sie zusammen mit der OTA-Datei unter
`build_output/diagnostics/stepper-speed-20261226-212009/` gesichert.

Auflösung mit dem zugehörigen Xtensa-Toolchain-`addr2line -a -f -C -i -e`:

| Adresse | Funktion / Fundstelle in dieser ELF |
| --- | --- |
| 0x400942c8 | `_xt_context_save`, Assembler ohne Zeileninformation |
| 0x400942c5 | `_xt_context_save`, Assembler ohne Zeileninformation |
| 0x40081f4a | `spi1_start`, `/COMPONENT_SPI_FLASH_DIR/spi_flash_os_func_app.c:133` |
| 0x4008007d | `_xt_alloca_exc`, Assembler ohne Zeileninformation |
| 0x4008df03 | `xPortEnterCriticalTimeout`, ohne Zeileninformation |

Die Disassembly ist aussagekräftiger als die optimierte Zeilenzuordnung:
0x40081f4a ruft `cache_disable$constprop$0` auf. 0x400942c8 ist Teil des
Registerfenster-Spillpfades in der Kontextsicherung. 0x4008007d ist ein
`ill`-Padding nach einem Sprung im Registerfensterhandler, kein regulärer
Anwendungsaufruf. Eine wiederkehrende Adresse allein beweist weder Rekursion
noch den ursprünglichen Verursacher. EXCVADDR=0xffffffe0 passt zu einem Zugriff
mit ungültiger Basis nahe null, liefert aber nicht den fehlenden Registerzustand.
Die aufgelösten Adressen enthalten keine RMT-/PCNT-Funktion.

Der [offizielle SPI-Flash-Quelltext](https://raw.githubusercontent.com/espressif/esp-idf/v5.5.5/components/spi_flash/spi_flash_os_func_app.c)
bestätigt den Cache-/Interruptschutz im SPI1-Zugriff. Das ist bei Dateizugriffen
normal; es ist kein Nachweis eines Fehlers im SPI-Treiber.

## Befund: belegter Stackregressionsfehler, begrenzte Crashdiagnose

Die bisherige ELF reserviert **2448 Bytes** direkt am Eintritt in `Xdrv125()`
(`entry a1, 0x990`). Das passiert auch bei FUNC_COMMAND und FUNC_LOOP, obwohl
nur FUNC_JSON_APPEND den 2304-Byte-Statuspuffer benötigt. Die Blockklammern um
diesen switch-Zweig verhindern die Reservierung im optimierten Release nicht.
Der letzte Streaming-Diagnosepatch hatte den Puffer von 1536 auf 2304 erhöht.

Im Speicherpfad sind zusätzlich gleichzeitig aktiv:

| Funktion | Fester Entry-Frame der alten ELF |
| --- | ---: |
| Xdrv125 | 2448 Bytes |
| DecodeCommand | 48 Bytes |
| TmotorSetting | 96 Bytes |
| TmotorApplySettings | 32 Bytes |
| TmotorSaveSettings | 496 Bytes |
| TfsLoadString | 2080 Bytes |

Schon diese Teilkette belegt 5200 Bytes, bevor aufrufende Konsolen-/Webserver-
Frames, weitere Dateisystem-/Flashfunktionen und Exceptionframes hinzukommen.
`app_main` übergibt nachweisbar 8192 Bytes für loopTask (Disassembly: 1 << 13).
Der überflüssige Dispatcher-Frame ist deshalb ein relevanter Stackregressionsfehler.
Die Tabellenwerte sind **kein gemessener Gesamtspitzenverbrauch**.

**Die Stackregression ist belegt; dass genau sie die gemeldete DoubleException
verursacht hat, ist ohne vollständigen Panicdump oder manuellen Retest nicht
abschließend bewiesen.** Keine erfundene vollständige Backtrace und keine
Behauptung, dass ein Hosttest einen Xtensa-Stacküberlauf reproduziert.

## Vollständiger relevanter Befehlsweg

Native Webkonsole (ohne Berry-Motor-Webseite):

```text
HandleConsole / HandleConsoleRefresh
  -> ExecuteWebCommand -> ExecuteCommand -> CommandHandler
  -> XdrvCall(FUNC_COMMAND) -> Xdrv125(FUNC_COMMAND)
  -> DecodeCommand -> CmndStepperSpeed -> TmotorSetting("Speed")
  -> setSetting -> TmotorApplySettings -> Runtime::canConfigure
  -> TmotorSaveSettings
     -> TfsLoadString (Vergleich mit vorhandener Datei)
     -> TfsSaveFile /tmc2209.tmp
     -> TfsLoadString (Readback)
     -> TfsRenameFile -> TfsLoadString (finaler Readback)
  -> Runtime::configure -> TmotorResult / Response_P
```

Serielle oder MQTT-Kommandos verwenden ebenfalls den gemeinsamen CommandHandler
und Treiber-Dispatcher; der native Webkonsoleinstieg ist dafür nicht erforderlich.

- Alle vier Setter Speed, Accel, Microsteps, Interpolation verwenden denselben
  TmotorSetting-/Persistenzpfad. Werte werden vor dem Speichern validiert.
- `canConfigure` weist Busy, Enabled, CleanupFailed und ungültige Werte zurück.
- `configure` kopiert ausschließlich Einstellungen und invalidiert gegebenenfalls
  die relative Position bei Wechsel der Mikroschrittauflösung. Kein Aufruf von
  prepareMotion, initialize, powerOn, start oder RMT-/PCNT-Initialisierung.
- Die settingsbezogenen Dateizugriffe rufen keinen Stepper-Befehl, keinen
  SettingsSave-Hook und keine Stepper-Ereignisveröffentlichung auf. Im untersuchten
  Pfad wurde keine rekursive Setter-Kette gefunden. Die drei TfsLoadString-Aufrufe
  erfolgen nacheinander, ihre Stackframes sind nicht dreifach gleichzeitig aktiv.
- `SettingsSave(0)` und dessen verzögerte Behandlung während einer Bewegung sind
  ein anderer Pfad. TmotorSaveSettings speichert die separate JSON-Datei synchron.
- `TfsSaveFile` allein erkennt kurze Writes nicht; die vorhandenen Readback-Prüfungen
  bleiben erhalten. Bei Speicherfehlern werden neue Laufzeiteinstellungen nicht
  übernommen und Enable bleibt durch StorageError gesperrt.
- Abfrage ohne Parameter führt stattdessen zum Status; dessen großer Puffer ist
  für diese Ausgabe erforderlich. Es folgt dann kein Speichern der Einstellungen.
- Die verlorene GPIO-Zuordnung ist ein separater Befund. Ein Settings-Setter
  initialisiert auch bei fehlenden GPIOs keine Motorhardware.

## Minimale Korrektur

Nur die Produktionsdatei `tasmota/tasmota_xdrv_driver/xdrv_125_generic_stepper.ino`
wurde geändert: FUNC_JSON_APPEND delegiert an `TmotorAppendStatus()`. Dessen
`noinline`-Attribut verhindert auch mit Release-LTO, dass der Statuspuffer wieder
in den Dispatcher-Frame gelangt. Ausgabeformat und Pufferkapazität bleiben gleich.

Keine Veränderung der Streaming-Architektur, Impulszeiten, Motorfreigaben,
Speichertransaktion, 4-MB-Partitionierung oder Safeboot-Datei. Keine pauschale
Stackvergrößerung und keine Abschaltung von Sicherheitsprüfungen.

## Regressionen und Grenzen

Die Host-Kommandotests laufen jetzt über den echten `Xdrv125(FUNC_COMMAND)`;
DecodeCommand/Dateisystem/ESP-IDF bleiben Hostsubstitute. 1000 Durchläufe mit je
vier geänderten Einstellungen (4000 Setteraufrufe), Reload der gespeicherten
JSON-Datei, Prüfung aller Werte und keinerlei SDK-/UART-/RMT-/PCNT-Zugriff im
deaktivierten Zustand. Der abgetrennte Telemetriezweig wird weiterhin ausgeführt
und auf vollständige Statusausgabe geprüft. Bestehende Speicherfehler-, Bewegungs-,
Abbruch- und Streamingtests bleiben Bestandteil des Testlaufs.

`tools/check-tmotor-dispatch-stack.py` prüft zusätzlich die tatsächlich gelinkte
Xtensa-ELF: Dispatcher höchstens 256 Bytes, separater Telemetrieframe vorhanden.
Der Test schlägt auf der archivierten Absturz-ELF fehl (2448 Bytes). Die Prüfung
ist wichtig, weil die Hostsimulation weder Xtensa-Registerfenster noch den
8-KiB-FreeRTOS-Taskstack nachbildet.

Build-, Test-, Frame- und Artefaktnachweise: `tmc2209-speed-crash-results.json`.

## Spätere manuelle Verifikation (hier nicht ausgeführt)

Nach einem vom Nutzer durchgeführten Update, zunächst deaktiviert lassen:
`StepperEnable 0`. Speed zwischen 10000 und 20000, Accel zwischen 50000 und
100000, Microsteps zwischen 16 und 32 und Interpolation zwischen 0 und 1 ändern,
Befehle einzeln. Danach StepperStatus abfragen: Disabled, Enabled=false,
Initialized=false, Communication=false, RegistersApplied=false, Busy=false;
keine Bewegung und kein Haltestrom durch diese Änderungen. Wunschwerte zuletzt
wiederherstellen. Ein späterer manueller Neustart kann die Persistenz prüfen.

Bei erneutem Crash keine weitere Ursachenbehauptung aus INFO3 ableiten; dann
wären vollständige serielle Panicausgabe, genauer Befehl und die zu diesem neuen
Build archivierte ELF erforderlich. Der jetzige Auftrag löst solche Tests nicht aus.

## Ergebnis der lokalen Validierung

- `./tools/test-stepper.sh`: neun Testläufe erfolgreich, UBSan und strikte
  Compilerwarnungen; einschließlich 4000 neuer Setteraufrufe und vorhandener
  Fehler-/Sicherheitstests. Keine Hardware- oder FreeRTOS-Stacksimulation.
- `./tools/build-tmotor.sh -e tasmota32-tmotor-hwtest`: SUCCESS, 100,52 s,
  vollständiger Release-Link und OTA-/Factory-Erzeugung mit Buildcache.
- ELF-Stacktest neu PASS: Xdrv125 **192 Bytes**, TmotorAppendStatus **2336 Bytes**.
  Damit 2256 Bytes weniger gleichzeitig reservierter Dispatcher-Stack auf dem
  Einstellungs-/Dateisystempfad. Alte ELF FAIL: Xdrv125 2448 Bytes.
- Gelinkter Flashverbrauch 1435934 Bytes, statisches RAM 60852 Bytes.
  Keine Erhöhung des Taskstacks und keine Änderung der Heap-/RMT-Architektur.
- Die vom Nutzer gewünschte endgültige Bestätigung der konkreten Crashursache
  ist ohne weitere Crashdaten nicht erreichbar. Korrigiert wurde der objektiv
  nachgewiesene unnötige Stackverbrauch, nicht ein behaupteter SPI-/RMT-Defekt.
