# Streaming-Entwurf: lange TMC2209-Bewegungen

Ausgangsstand: 10fae52. Auftrag vom 26.12.2026. Keine Hardwarezugriffe.

## Architekturentscheidung

Bisher: komplettes RMT-Symbolarray pro Fahrt, O(Schritte) RAM und Vorbereitung
im Hauptthread; Completed folgt dem RMT-Abschluss ohne unabhängige Flankenzählung.

Neuer Ansatz: ein begrenzter SPSC-Ring von Intervall-Lauflängen, berechnet in
einem dedizierten, auf denselben Kern wie der Besitzer gepinnten Planungstask.
Ein eigener IDF-RMT-Encoder konsumiert den Ring ohne Allokation oder Fließkomma
im Interrupt. Konstante Geschwindigkeitsphasen werden als eine Lauflänge
beschrieben. Monotone Rampen werden nach identischen Tickintervallen gruppiert.
Die bestehende symmetrische Trapez-/Dreiecksfunktion bleibt die Grundlage;
Differenzen großer nahezu gleicher Zeiten werden numerisch stabil berechnet.

RMT: 8 MHz, 1 us HIGH, mindestens 1 us LOW, 256 Hardware-Symbole auf ESP32.
Ein Auftrag ist eine zusammenhängende RMT-Transaktion, keine Folge von
separaten Paketen mit Startlücken. Ring-Unterlauf oder eine überschrittene
Pufferfrist muss den Auftrag als Fehler beenden. Flash-Zugriffe können mit dem
vorcompilierten, nicht vollständig cache-sicheren SDK die Ausgabe stören;
normale SettingsSave-Aufrufe bleiben während der Fahrt verschoben.

PCNT zählt unabhängig die steigenden Flanken am STEP-GPIO. Erst ein fehlerfreier
Encoderabschluss UND die passende gezählte Flankenanzahl erlauben ExecutedKnown.
Das beweist weder das Signal am TMC2209-Anschluss noch eine Rotorbewegung.

Die Transaktionsgröße bleibt innerhalb des vorzeichenbehafteten PCNT-Akkumulators;
Planungs-/Zeit-/Positionsrechnung verwendet 64 Bit. 100 und 200 kHz sind zunächst
Software-Entwicklungsgrenzen, keine zugesagten, am Board gemessenen Leistungen.
Insbesondere CPU-Last, Ringreserve und Interruptlatenz müssen unter WLAN/MQTT und
Flashlast gemessen werden. Ein erkannter Unterlauf darf nie Completed ergeben.

Quellen: ESP-IDF 5.5.5 [RMT](https://docs.espressif.com/projects/esp-idf/en/v5.5.5/esp32/api-reference/peripherals/rmt.html),
[PCNT](https://docs.espressif.com/projects/esp-idf/en/v5.5.5/esp32/api-reference/peripherals/pcnt.html),
[TMC2209 Rev. 1.09](https://www.analog.com/media/en/technical-documentation/data-sheets/TMC2209_datasheet_rev1.09.pdf).

## Konkrete Umsetzung und Grenzen

- `StepperMove`: ±1…2.147.450.879 Pulse. Größere Werte werden vollständig geprüft
  und abgewiesen, nicht abgeschnitten. Diese Grenze lässt 32.768 Zählwerte Reserve
  vor dem Überlauf des vorzeichenbehafteten IDF-PCNT-Akkumulators. Die Annahme eines
  vollständigen 64-Bit-Auftragsraums wäre mit diesem Zähler nicht verlässlich.
- `StepperSpeed`: 1…200.000 externe Pulse/s, Standard 100. `StepperAccel` bleibt
  1…1.000.000 externe Pulse/s², Standard 200. Kein Jerk/S-Kurvenprofil.
- Planungszeit und Position verwenden 64 Bit. Die Zeitüberwachung summiert
  unsigned millis-Differenzen und übersteht damit auch millis-Überläufe.
  Deadline: konservative Rampendauer einschließlich Tickrundung + 1 % + 5 s.
  Kein fixer 120-s-Abbruch. Die Softwaregrenze bei 1 Hz liegt im Bereich von
  Jahrzehnten; das ist keine Zusage entsprechender Geräte-/Betriebszuverlässigkeit.
- `PositionExact` ergänzt den bisherigen numerischen Position-Wert um einen
  exakten Dezimalstring. Einzelne Aufträge liegen sicher im JSON-Integerbereich
  üblicher JavaScript-Clients; kumulierte 64-Bit-Positionen können ihn übersteigen.
- 512 Intervall-Lauflängen belegen 4.096 Byte plus Verwaltungsdaten. Dazu kommen
  4.096 Byte Planungstask-Stack, RTOS- und IDF-Ressourcen. Keine bewegungslängen-
  abhängige Allokation. Vor dem Start werden höchstens 512 Läufe berechnet;
  das ist begrenzte Vorbereitungsarbeit, kein Warten auf die Bewegung.
- Der Planungstask läuft auf dem Kern des Besitzertasks, Priorität 2 (seit Unterlauf-Fix), und gibt
  nach höchstens 64 erzeugten Läufen einen Tick frei. Nach RMT-Deaktivierung kann
  der Besitzer ihn auf demselben Kern sicher löschen; keine fremden Locks oder
  Ressourcen werden innerhalb des Planungstasks gehalten.
- Ein erfolgreicher HoldAfterMove-Abschluss beendet RMT/Planungstask/PCNT-Zählung,
  behält aber EN LOW, UART, RMT-Encoder/-Kanal und PCNT-Reservierung. Der nächste
  Auftrag benötigt keine Treiberinitialisierung. Stop/Fehler schalten weiterhin ab.
- RMT-RAM 256 Symbole, davon 128 pro Nachfüllhälfte: Plateau-Nachfüllintervalle
  12,8 ms bei 10 kHz, 2,56 ms bei 50 kHz, 1,28 ms bei 100 kHz und 0,64 ms bei
  200 kHz. Kein DMA auf diesem ESP32. Die CPU-/Interruptreserve ist zu messen.
- LOW-Fortsetzungen und das DIR-Setup enthalten höchstens 4.000 Ticks pro Hälfte
  (500 us). IDF 5.5.5 wartet beim Abbruch auf dem klassischen ESP32 intern auf EOF;
  dessen Restphase ist dadurch kurz. Es gibt keine eigene Warteschleife auf die
  Bewegungsfertigstellung. Die SDK-interne Abschaltung ist kein hart garantiertes
  latenzfreies Verfahren und gehört zum Hardwaretest.
- 125-ns-Tickrundung kann beliebige Sollfrequenzen leicht nach unten quantisieren.
  Die Test-Plateaus 10/50/100/200 kHz passen exakt auf 800/160/80/40 Ticks.
  HIGH bleibt 8 Ticks, also 1 us. Bei 200 kHz bleiben 4 us LOW. DIR-Setup 1 ms.
- Der Encoder prüft vor UND nach dem Nachfüllen die Frist der schon gepufferten
  Symbole. Verletzung: TimingViolation. Leerer Ring vor Auftragsende:
  StreamUnderrun. PCNT-Abweichung: PositionMismatch. Alle drei führen zu
  Failed/ExecutedKnown=false/PositionValid=false, ohne Halten nach Fehler.
- PCNT prüft die Flanken am ESP32-Pad, nicht den Treiberanschluss, Pulsjitter,
  Wicklungsstrom oder mechanische Rotorposition. Ein fehlerfreier Zähler ersetzt
  keine Oszilloskop-/Logikanalysatormessung zur Frequenzabnahme.
- Normale SettingsSave-Aufrufe bleiben während der gesamten Fahrt verschoben.
  Bei sehr langen Fahrten bleiben entsprechende Änderungen entsprechend lange
  nur im RAM. Andere Dateisystemschreibpfade werden nicht global gesperrt.
- Das vorcompilierte SDK aktiviert RMT-Encoder/Handler in IRAM, aber nicht
  `CONFIG_RMT_TX_ISR_CACHE_SAFE` oder `CONFIG_PCNT_ISR_IRAM_SAFE`. Die eigenen
  Encoderfunktionen werden anhand des ELF auf IRAM-Platzierung geprüft. Das
  allein macht das Gesamtsystem nicht cache-sicher. Start-/Interruptverzögerungen
  können auch konservative TimingViolation-Abbrüche verursachen.

100 kHz sind implementiertes Testziel, 200 kHz eine experimentelle Obergrenze.
**Eine auf dieser Hardware zuverlässig gemessene Maximalfrequenz ist noch nicht
bekannt.** `HardwareValidatedMaxSpeed:0` macht diese Grenze ausdrücklich sichtbar.
Bei Lastfehlern sind als nächste Optimierungen ein vollständig cache-sicher
gebautes SDK, optimierte Planer-/Encoder-Laufzeiten und ggf. mehr RMT-RAM zu
untersuchen. Die bestehende SDK-Installation wurde nicht umgebaut.

## MicroPlyer

`StepperInterpolation 0` schaltet INTPOL in CHOPCONF aus, `1` ein. Die Einstellung
wird mit den übrigen Parametern nur deaktiviert gespeichert, nach Initialisierung
über UART zurückgelesen und überwacht. Schema 3 liest Schema 1/2 weiterhin mit dem
bisherigen Standard INTPOL=1. Keine automatische Neuformatierung beim Boot.
Webkonfiguration und StepperStatus enthalten die Option.

MicroPlyer liegt im STEP-Sequencer vor der Stromregelung; INTPOL ist unabhängig
von der SpreadCycle-/StealthChop-Auswahl. Die Firmware prüft beide Kombinationen.
Extern 1/16 mit Interpolation bedeutet weiter 3.200 externe Pulse pro Umdrehung
bei diesem 200-Schritte-Motor. Intern werden 256 Mikroschritte verwendet; bei
extern 1/256 gibt es keine zusätzliche Verfeinerung. Das Datenblatt verlangt
jitterarme STEP-Signale und beschreibt die Interpolations-/Stillstandsgrenze bei
sehr kleinen Eingangsfrequenzen. Die bestehende StealthChop-Stromprüfung bleibt
unverändert; 200 mA werden nicht automatisch erhöht.

## Reproduzierbarer Hardwaretestplan (nicht ausgeführt)

Vorbereitung: bestehende Firmware und `/tmc2209.json` sichern. OTA ausschließlich
mit `build_output/firmware/tasmota32-tmotor-hwtest.bin`. Anschlussänderungen nur
spannungslos. Erste Frequenzmessungen ohne gekoppelte Mechanik, bei Bedarf ohne
Motor; danach separater Motor-/Lasttest. Versorgung, Rsense und Stromgrenzen
beibehalten. Kein automatisches Erhöhen des Stroms bei Schrittverlusten.

Konsole, Befehle einzeln und Antworten prüfen:

```text
StepperEnable 0
StepperMicrosteps 256
StepperInterpolation 0
StepperHoldAfterMove 0
StepperAccel 100000
StepperSpeed 10000
StepperReset
SaveData 1
StepperEnable 1
StepperMove 10000
```

Nach Completed zuerst Status prüfen. Dann für jede folgende Zeile jeweils
`StepperEnable 0`, `StepperSpeed <Frequenz>`, `StepperEnable 1`,
`StepperMove 3000000` ausführen und Abschluss abwarten. Bei Fehler nicht zur
nächsten Frequenz wechseln; Fehler und Messung sichern, deaktiviert prüfen und
bei unsicherer Position erst bewusst StepperReset ausführen.

| Plateau | Pulse | Erwartete Zeit ungefähr, Accel=100000 | Drehzahl bei extern 1/256 |
| --- | ---: | ---: | ---: |
| 10 kHz | 3.000.000 | 300,1 s | 11,72 U/min |
| 50 kHz | 3.000.000 | 60,5 s | 58,59 U/min |
| 100 kHz | 3.000.000 | 31,0 s | 117,19 U/min |
| 200 kHz, erst nach 100-kHz-Abnahme | 3.000.000 | 17,0 s | 234,38 U/min |

Die Angaben beschreiben Pulse/Rampen, keine garantierte mechanische Bewegung.
Ein Auftrag entspricht bei diesem Motor/1:256 etwa 58,59 Umdrehungen.
Die 10-kHz-Fahrt prüft ausdrücklich eine Dauer über 120 Sekunden.

Je Test protokollieren: Firmware-SHA, CPU=160 MHz, Einstellungen, MoveId,
Requested/Executed/ExecutedKnown, PositionExact/PositionValid, LastPulseCount,
Fehlermeldungen, freie Heap-/Stackreserve und Web-/MQTT-Reaktionsfähigkeit.
Erwartet: genau ein Completed, Executed=3000000, ExecutedKnown=true,
LastPulseCount=3000000, PositionValid=true. Das bleibt eine elektrische Zählung.

Mit Oszilloskop/Logikanalysator (z.B. mindestens 20 MS/s) GPIO23 und nach Möglichkeit
STEP direkt am TMC2209, DIR und EN erfassen. Prüfen: 1 us HIGH, Plateauperioden
100/20/10/5 us, keine wiederholten/fehlenden Pulse oder zusätzlichen Pausen an
128-Symbol-Nachfüllgrenzen, DIR vor erster Flanke, EN LOW während der Fahrt.
Ohne diese Messung keine gemessene Höchstfrequenz freigeben.

Lastvarianten: zunächst wenig Netzwerkverkehr, dann Web-Konsole/Statusabfragen
und MQTT-Statusabfragen während der Fahrt. SaveData 1 bleibt aktiv. Normale
Speichervorgänge müssen warten und nach dem Auftrag nachgeholt werden.

Ein zusätzlicher Flash-Stresstest ist getrennt, vorzugsweise ohne Motor,
durchzuführen: vorher eine neue, entbehrliche Datei `/tmc-stream-probe-a.txt`
im Flash-Dateisystem anlegen und sicherstellen, dass der Zielname frei ist.
Während einer Fahrt bewusst
`UfsRename /tmc-stream-probe-a.txt,/tmc-stream-probe-b.txt` ausführen. Dieser
existierende Dateisystembefehl schreibt außerhalb des SettingsSave-Schutzes.
Ergebnis kann ein sicherer TimingViolation-/StreamUnderrun-Abbruch sein; keine
Lastfestigkeit behaupten, wenn er auftritt. Unabhängig vom Ergebnis Pulszahl
und Wellenform kontrollieren. Keine Konfigurationsdateien dafür verwenden.

Abbruch in den Rampen separat mit z.B. Speed=10000, Accel=10000, Move=40000
prüfen: Stop ungefähr bei 0,3 s (Beschleunigung), 2,5 s (Plateau) und 4,7 s
(Verzögerung), bei Bedarf mit einem zeitgesteuerten externen MQTT-Testclient.
Erwartet: Aborted, ExecutedKnown=false, PositionValid=false, EN HIGH. Ebenso
Enable 0, Neustart während Fahrt und Kommunikationsausfall separat prüfen.

Halten/Rückwärtsfahrt: deaktiviert `StepperHoldAfterMove 1`, Enable 1, positiver
Auftrag; nach Completed direkt negativer Auftrag, ohne erneutes Enable. Keine
unnötige EN-Flanke; beide Aufträge müssen eigene IDs und genau ein Ergebnis
haben. Danach `StepperEnable 0`.

Interpolation separat bei extern 1/16 mit `StepperInterpolation 0` und `1`
vergleichen, jeweils deaktiviert ändern. Derselbe externe Auftrag muss dieselbe
externe Pulszahl und Winkel-Solländerung haben. Die UART-Auswahl von SpreadCycle
und StealthChop ist hostgetestet; StealthChop bleibt an die bestehende zulässige
Stromkonfiguration gebunden. Keine Stromerhöhung nur für diesen Vergleich.

## Ergebnis der lokalen Validierung

Firmware-Quellcommit: `8fefbe5`. Neun Host-Testläufe mit UBSan bestanden,
einschließlich der tatsächlichen Encoder-/Planer-Implementierung mit simulierten
SDK-Aufrufen. Die Simulation führt keine reale FreeRTOS-Parallelität aus und
misst keine ESP32-CPU-Last. Die Millionenfälle wurden für 10/50/100/200 kHz
geprüft, Richtung, Rampengrenzen und Fehlerszenarien zusätzlich separat.

Vollständiges PlatformIO-Release-Ziel `tasmota32-tmotor-hwtest` erfolgreich gebaut
und gelinkt; unveränderte Objekte wiederverwendet, letzte zwei geänderte
Übersetzungseinheiten neu kompiliert. Keine Compilerwarnungen im finalen Log.

| Messwert | Ergebnis |
| --- | ---: |
| Verlinkter Flash-Code | 1.434.666 Byte |
| Statischer RAM | 60.796 Byte |
| OTA-Dateigröße | 1.435.232 Byte |
| App-Partition | 2.949.120 Byte |
| Freier Platz innerhalb App-Partition | 1.513.888 Byte |
| Factory-Dateigröße | 2.352.736 Byte |

OTA-SHA256:
`51d08617d3f01c945bff58684a6860793908624f05f33c24ef2d577aeec7a49a`.
Factory-SHA256:
`863f471fa14981418fc842f99ef1035bca45a07980a58f74fe63435c1c399550`.

Im ELF geprüft: StreamEncoder::encode/reset, HardwareBackend::txDone,
rmt_encode_copy und esp_timer_get_time liegen in `.iram0.text`. Disassemblierung
des eigenen Encoders zeigt direkte Aufrufe nur zum IRAM-Timer sowie den indirekten
Copy-Encoder-Aufruf; keine Fließkomma-/Allokationshilfsfunktionen im Encoder.
Klassenintern definierte Encoderfunktionen waren trotz IRAM-Markierung zuerst
im Flash gelandet; explizite außerklassige Definitionen korrigieren dies.

Imageheader, Segment-Checksummen, eingebettete SHA256 und Factory-Payloads wurden
offline geprüft. 4-MB-Partitionierung, Safeboot und OLED-Konfiguration sind
unverändert. Kein Hardwaretest, Flashvorgang oder Push durch den Agenten.
Details, Quell- und Artefaktprüfsummen:
[maschinenlesbare Ergebnisse](tmc2209-streaming-results.json).

Aktuelle Planeroptimierung und gelatchte Fehlerdiagnose:
[StreamUnderrun-Nachbesserung](tmc2209-underrun-fix.md).
