# Isolierter Stepper-Kompatibilitätstest

Historischer Prüfstand: 21.12.2026. Teilschritt von Phase 3, kein bedienbarer Motortreiber.
Die hier beschriebenen Bibliotheksbefunde beziehen sich auf diesen Stand.
Seit 24.12.2026 verwendet das [Hardware-Diagnosebackend](tmotor-hardware-backend.md)
eine korrigierte gemeinsame UART-Registry und direkte IDF-RMT-Allokation.
Der bisherige A4988-Treiber bleibt unverändert. Seine im
[Hardware-/Upstream-Audit](hardware-and-upstream-audit.md) dokumentierte synchrone
Pulsausgabe ohne Beschleunigungsrampe begründet die Prüfung von FastAccelStepper.

## Umfang und Wiederholung

```sh
./tools/build-tmotor.sh -e tmotor-compat
./tools/build-tmotor.sh -e tmotor-base
```

`tmotor-compat` erweitert ausschließlich das eigene Basis-Environment. Beide
Bibliotheken sind auf vollständige Commits festgelegt:

| Bibliothek | Version | Commit |
| --- | --- | --- |
| TMCStepper | v0.7.3 | `c425c40f0adfa24c1c21ce7d6428bcffc2c921ae` |
| FastAccelStepper | v0.34.0 | `8f0b9232f4ae6b2a97fdf019f24b273667db8400` |

Die Datei `tasmota/tmotor_compat_probe.cpp` prüft Konstruktoren und Implementierungen
für TasmotaSerial, TMC2209-UART-Konfiguration, Registerlesen, Stromberechnung,
Microstep-Override sowie asynchrone Bewegung, Busy/Position und Stop.
`--undefined=tmotor_compat_probe` hält den unaufgerufenen Test im ELF; dadurch kann
der Linker fehlende Implementierungen nicht durch Entfernen des Tests verdecken.
Der Basisbuild aktiviert weder diese Probe noch ihre beiden Bibliotheksabhängigkeiten.

Die Probe hat keinen Tasmota-Hook, Befehl oder automatischen Aufruf. Sie ist
ausschließlich ein Compile-/Link-Test und darf nicht aufgerufen werden: Ihre
lokalen Objekte sind insbesondere kein Lebensdauerentwurf für die Stepper-Task.
Die Werte für Geschwindigkeit, Beschleunigung und Bewegung dienen nur der
API-Prüfung. Pins, UART-Adresse und Motorstrom sind Parameter; es wird kein
Motorstrom festgelegt. `TMOTOR_R_SENSE_OHM` bleibt als Diagnose-Default bei 0,12 Ohm; der universelle Treiber verwendet StepperRsense.
Die erzeugte Kompatibilitätsfirmware ist kein Flash-/Inbetriebnahmeartefakt.

## Ressourcenprüfung aus den eingebundenen Quellen

Die Aussagen gelten für den klassischen ESP32 mit Arduino-ESP32
`3.3.12+sha.e9beae0f`, ESP-IDF **5.5.5**, Plattform `2026.12.50` und den oben
festgelegten Bibliotheksständen. Kein Rückschluss auf andere ESP32-Varianten.

| Bereich | Befund und Integrationsfolge |
| --- | --- |
| UART | TMC2209Stepper akzeptiert `Stream*`, damit auch TasmotaSerial. Dessen bestehenden UART-Allokator verwenden; keinen UART unabhängig fest reservieren. |
| UART-Ausfall | TasmotaSerial kann auf UART0 zurückfallen. Der Produktionsadapter muss Konsolenbesitz koordinieren oder die Nutzung ablehnen. Die abwärtszählende `uint32_t`-Schleife in `freeUart()` hat zudem bei vollständig belegten UARTs keinen wirksamen `i >= 0`-Abbruch. Diesen Fall vor produktiver Integration absichern; der Build testet ihn nicht. |
| UART-Latenz | TMCStepper definiert `replyDelay=2`, `abort_window=5` und `max_retries=2`. Registerzugriffe können warten/wiederholen; nur außerhalb des STEP-Pfades und mit geprüftem Gesamtzeitbudget ausführen. |
| STEP | `common_esp32_idf5.h` wählt RMT-V2, acht Softwarequeues und null MCPWM-Queues. Die API hat hier nur `stepperConnectToPin(pin)`, keinen zusätzlichen Backend-Parameter. |
| RMT | Pro verbundenem Motor ein dynamisch zugeteilter TX-Kanal und Simple-Encoder, 16 MHz Auflösung, 64 Symbole, Queue-Tiefe 1, ohne DMA. Die acht Softwarequeues sind keine Zusage acht freier Kanäle. |
| PCNT/MCPWM | STEP nutzt kein MCPWM. Der optionale Pulse-Counter-Support wird im Bibliotheksheader bei IDF 5.5 ausdrücklich deaktiviert; keine PCNT-Rückmeldung in diesem Test. |
| Task | Engine startet eine FreeRTOS-Task mit 3000 Byte Stack, Priorität `configMAX_PRIORITIES - 1`, standardmäßig ohne CPU-Bindung. Verwaltung nominell alle 4 ms, auf RTOS-Ticks gerundet. Heap, Stackreserve und WLAN-/OTA-Verhalten müssen gemessen werden. |
| Allokationsfehler | RMT-Initialisierung protokolliert manche Fehler mit `ESP_ERROR_CHECK_WITHOUT_ABORT` und läuft weiter; der Task-Erstellungsrückgabewert wird nicht ausgewertet. Ein nichtleerer Stepper-Zeiger reicht daher nicht als Betriebsbereitschaftsnachweis. Vor Motorbetrieb Fehlerbehandlung klären und Ressourcenmangel testen. |
| Tasmota | RMT wird auch von LED-/Displaypfaden verwendet. Licht/WS2812/IR sind im Basisprofil deaktiviert; der normale Counter nutzt GPIO-Interrupts. Das reduziert mögliche Konflikte, beweist aber keine Laufzeit-Konfliktfreiheit bei später geänderten Features oder GPIOs. |

Nachprüfbare lokale Quellen nach dem Build:

- `lib/default/TasmotaSerial-3.7.0/src/TasmotaSerial.{h,cpp}`
- `.pio/libdeps/tmotor-compat/TMCStepper/src/TMCStepper.h`
- `.pio/libdeps/tmotor-compat/FastAccelStepper/src/fas_arch/common_esp32{,_idf5}.h`
- `.pio/libdeps/tmotor-compat/FastAccelStepper/src/pd_esp32/esp32_queue.cpp`
- `.pio/libdeps/tmotor-compat/FastAccelStepper/src/pd_esp32/StepperISR_idf5_esp32_rmt.cpp`
- `lib/lib_basic/TasmotaLED/src/TasmotaLEDPusherRMT.cpp`
- `tasmota/tasmota_xsns_sensor/xsns_01_counter.ino`

## Buildnachweis

Der Kompatibilitätsbuild ist erfolgreich: 1.411.102 Bytes Flash (47,8 % des
App-Bereichs) und 63.100 Bytes statisches RAM. Das ELF enthält die festgehaltene
Probe, TMC2208Stepper-UART-Lese-/Schreibimplementierungen (Basisklasse des
TMC2209), `StepperTask` und `rmt_new_tx_channel`. Die Disassemblierung bestätigt
die eingebundenen Aufrufe innerhalb der Probe und keinen direkten Aufruf der
Probe selbst. Manche APIs werden durch LTO eingebettet und erscheinen deshalb
nicht als separate Funktionssymbole. Die ausgecheckten Bibliotheks-Commits
stimmen mit den festgelegten Werten überein.

Der anschließend erneut gebaute `tmotor-base` ist ebenfalls erfolgreich:
1.395.962 Bytes Flash und 60.316 Bytes statisches RAM, unverändert gegenüber
dem Basisstand. Seine Abhängigkeitsliste enthält keine der beiden Motorbibliotheken;
das ELF enthält weder die Probe als Funktion noch TMC2208Stepper- oder
StepperTask-Symbole. Der Kompatibilitätstest beansprucht zusätzlich 15.140 Bytes
Flash und 2.784 Bytes statisches RAM; dynamischer Speicher ist darin nicht erfasst.

Im Erstbuild erscheinen sechs bekannte `__STDC_WANT_LIB_EXT1__`-
Redefinitionswarnungen. Das unveränderte Tasmota-Post-Skript warnt außerdem vor
den eigenen Environment-Namen ohne `tasmota32-`-Präfix. Für diesen klassischen
ESP32 korrigiert `esp32_create_chip_string()` den Safeboot-Namen auf `tasmota32`;
der Build erzeugt die erwartete Partitionierung. Vor einem veröffentlichten
Firmwarepaket die Environment-Namen vereinheitlichen und Safeboot wie in
[build.md](build.md) beschrieben reproduzierbar festlegen. Diese Probe ist kein
freigegebenes Firmwarepaket.

Vollständige Logs liegen lokal unter `build_output/logs/`; Artefaktgrößen und
Prüfsummen stehen in [stepper-compatibility-results.json](stepper-compatibility-results.json).

## Grenze und nächster Schritt

Dieser Test ersetzt weder Kommunikations-/Registertests am TMC2209 noch
Pulsmessungen, Stop-/Resettests oder Tests unter WLAN-, MQTT- und OTA-Last.
Motorstrom, reales Board, EN bei Boot, DIP-Adresse und OLED-Pinwiderspruch bleiben
offen. MT6816 bleibt dokumentiert, aber unimplementiert.

Der anschließend entwickelte [Adapterkern](stepper-adapter.md) enthält
Lebensdauer-, Ressourcen- und Fehlerverträge mit Hosttests. Das reale
Hardware-Backend steht weiterhin aus; die obigen Bibliotheksprobleme bleiben
offen. Eine Bewegung bleibt bis zur Hardwareprüfung gesperrt.
Die Futterzustandsmaschine bleibt ein separates Modul; weder Kammerzählung
noch Zeitplanung gehören in den Motortreiber.
