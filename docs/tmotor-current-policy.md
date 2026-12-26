# Strombereich und Chopperauswahl nach erfolgreicher UART-Diagnose

> Historischer Entwicklungsstand. Aktuelle GPIO-Zuordnung, Persistenz, Rsense,
> Befehle und Abnahme: [Universeller TMC2209-Treiber](tmc2209.md).
> Die funktionierende OLED-Integration ist inzwischen benutzerseitig bestätigt.

Stand: 25.12.2026. Benutzerbestätigung: Adresse 3, Communication,
RegistersVerified, CurrentWriteAck, RmtAllocated jeweils true, IFCNT=4 und
ReadResult=ValidReply. Damit ist der zuvor offene IOIN-Abbruch für diesen
Versuch behoben. Kein eigener Hardwarezugriff. Der bisherige Restfehler
InvalidConfig / CurrentPolicy / StealthChopRange ist eine Softwareentscheidung,
kein vom TMC2209 gemeldeter UART-Fehler.

## Datenblattbefund

[TMC2209 Rev. 1.09](https://www.analog.com/media/en/technical-documentation/data-sheets/TMC2209_datasheet_rev1.09.pdf):
Abschnitt 6.3.1, S. 42 verlangt für StealthChop IRUN 8–31. Das Register erlaubt
0–31 (S. 28); 16–31 verbessert die Mikroschrittauflösung (S. 54).
Die zusätzliche StealthChop-Autotuning-Untergrenze hängt von Blankingzeit,
PWM-Frequenz, Versorgung und Wicklungswiderstand ab. Niedrigerer Strom nach
erfolgreichem Tuning ist keine pauschale Startfreigabe. GCONF Bit 2 wird durch
SPREAD invertiert (S. 23). Stromformel: S. 53, externe Sense-Widerstände.

**Entscheidung:** Die StealthChop-Prüfung bleibt bestehen. Sie ist jedoch keine
allgemeine Mindest-IRUN-Vorgabe für SpreadCycle. Für einen späteren kontrollierten
200-mA-Versuch ist SpreadCycle unser erster Prüf-Kandidat. Diese Auswahl
umgeht die StealthChop-spezifische Tuningvoraussetzung, garantiert aber weder
präzise Stromregelung noch ruhigen Lauf bei IRUN=6. Die Empfehlung ist eine
Engineering-Entscheidung, keine Behauptung, dass SpreadCycle generell bei
niedrigen Strömen besser sei.

## Nachrechnung und vorgeschlagene Diagnosekonfiguration

Nominalrechnung bei digitaler Referenz:

`I_RMS = (CS + 1) / 32 × V_FS / (R_SENSE + 0,020 Ω) / √2`

Für VSENSE=1, V_FS=0,180 V und angenommene 0,12 Ω:

Die beiden Shunts gehören zu den beiden Phasen. In die Rechnung geht je Phase
0,12 Ω ein, nicht die Summe 0,24 Ω und nicht eine Parallelschaltung mit 0,06 Ω.

| Einstellung | Nominalwert |
| --- | --- |
| IRUN=6 | 198,874 mA RMS; ca. 281,25 mA Sinusspitze |
| IHOLD=2 | 85,232 mA RMS |
| IHOLD=3, nicht gewählt | 113,642 mA RMS, über der bisherigen 100-mA-Vorgabe |
| IRUN=8, nicht gewählt | 255,695 mA RMS, ca. 28,6 % mehr als IRUN=6 |

Kein automatisches Aufrunden. Beide Skalen werden separat berechnet. Das
Quadrat des Stromverhältnisses IRUN8/IRUN6 beträgt ca. 1,65: Bei gleichem
Wicklungswiderstand würde die Kupferverlustleistung deutlich steigen.
Der nominale Spannungsspitzenwert am 0,12-Ω-Shunt beträgt bei IRUN6 nur
33,75 mV; Regelgüte und Störeinfluss sind durch diese Rechnung nicht nachgewiesen.

| Tatsächlicher Shunt bei unverändertem IRUN6 / IHOLD2 | Fahrt / Halten nominal |
| --- | --- |
| 0,11 Ω | 214,172 / 91,788 mA |
| 0,12 Ω | 198,874 / 85,232 mA |
| 0,13 Ω | 185,616 / 79,550 mA |

Die Stromvorgaben sind daher keine garantierten elektrischen Obergrenzen:
Bestückung, Referenz-/Widerstandstoleranzen und reale Regelung bleiben zu prüfen.
Eine einfache Zweileiter-Widerstandsmessung in der Schaltung ist für 0,12 Ω
kein zuverlässiger Nachweis. Bestückungsangabe/Markierung/Revision und bei Bedarf
geeignete Niederohm-Messung klären. Der zentrale Wert bleibt vorläufig 0,12 Ω.

Empfohlene **deaktivierte Diagnosekonfiguration**:

- `TMOTOR_TEST_SPREADCYCLE=1`, ausdrücklich zentral gewählt; kein automatischer
  Moduswechsel abhängig von IRUN oder einem UART-Fehler.
- `i_scale_analog=0`, `internal_rsense=0`, `pdn_disable=1`, `mstep_reg_select=1`.
- VSENSE=1, IRUN=6, IHOLD=2, IHOLDDELAY=1, MRES=4 (16 Mikroschritte).
- **ENN HIGH, TOFF=0, HardwareLocked=true**, kein RMT-Start und keine Bewegung.
- Kein Verstellen von VREF und kein Austausch der Shunts in diesem Auftrag.

Motorwiderstand/-induktivität, tatsächliches VM und zulässiger Motorstrom fehlen
weiterhin für eine belastbare Aussage zum bestromten Betrieb. Für eine spätere
Freigabe müssen unter anderem Chopper-Timing, Haltestromübergang/TPOWERDOWN und
Stromwellenform geprüft werden. Der vorbereitete Bewegungspfad bleibt unverändert
gesperrt; er wird durch diese Diagnoseauswahl nicht betriebsfertig.

## Codekorrekturen

1. `currentRangeAccepted()` trennt darstellbare Stromwerte von der
   StealthChop-spezifischen Grenze. Die Grenze `irun >= 8` bleibt unverändert.
2. `TMOTOR_TEST_SPREADCYCLE` erlaubt ausschließlich 0 oder 1. Standard 1 ist
   die neue bewusste Auswahl für die Diagnose, Standardströme bleiben 200/100 mA.
3. Der vorherige Code setzte GCONF Bit 2 immer auf 0 und behandelte dies als
   StealthChop. Jetzt wird IOIN.SPREAD_EN berücksichtigt: Für SpreadCycle
   Bit 2 = NOT SPREAD, für StealthChop Bit 2 = SPREAD. GPIO4 wird nicht angesteuert.
4. Nach dem Schreiben werden GCONF und IOIN erneut geprüft. Bei abweichender
   Modusauswahl: `ChopperSelectionChanged`, keine RMT-Allokation.
5. Neue Ausgabefelder: `ChopperRequested`, `ChopperSelectionVerified` und
   `BestCurrentResolution`. Eine bestätigte Auswahl bei TOFF=0 ist keine
   Messung eines laufenden Choppers. `StealthChopRange:false` bleibt sichtbar,
   verhindert aber eine explizite SpreadCycle-Diagnose nicht.

Keine Änderung von `MotionReleased=false`, Controller-Freigabe, `start()` oder
Motorstromparametern. Kein Boot-Hook, keine automatische Bewegung oder Autokalibrierung.

## Tests und nächster sicherer Hardwaretest

Host-Suite: Controller, Befehle, Policy, UART-Verwaltung plus Backend separat
mit StealthChop und SpreadCycle (sechs Programmläufe, UBSan). Tests decken
Stromberechnung/Quantisierung, verschiedene Shunts, beide SPREAD-Pegel,
alle vier UART-Adressen, SPREAD-Wechsel, Fehlerbereinigung und Bewegungssperren ab.
Der erste vollständige Build fand eine C-Inkompatibilität der neuen
Konfigurationsprüfung im gemeinsam genutzten Header. Diese wurde durch eine
Präprozessorprüfung ersetzt; die Host-Suite prüft den Header jetzt zusätzlich
als C11. Der fehlgeschlagene erste Build bleibt separat protokolliert.
Vollständiger Release-Neubau nach Clean mit leerem temporärem Objektcache;
Ergebnisse: [tmotor-current-policy-results.json](tmotor-current-policy-results.json).

Abschließend bestanden: sechs UBSan-Programmläufe, C11-Headerprüfung und
vollständiger Build ohne Objektcache (1.664 neu kompilierte Objekte).
Sechs bekannte `__STDC_WANT_LIB_EXT1__`-Warnungen, keine Compilerfehler.
Flash laut PIO: 1.410.978 Bytes; statisches RAM: 61.604 Bytes.
App-BIN: 1.411.552 Bytes; innerhalb app0 frei: 1.537.568 Bytes.
Die Image-Prüfsummen, eingebettete App und unveränderte Safeboot-/Partitionsdateien
wurden offline geprüft. `start()` gibt im Maschinencode weiterhin ohne Aufruf false zurück.

Neue App-Datei: `build_output/firmware/tasmota32-tmotor-hwtest.bin`.
SHA-256: `fdccc171210c30c203426d89be5f6551d4fda9c81b0305bbcdc4b858c41f2cf9`.
Kein Upload/OTA/Flash oder Push durchgeführt; der neue Modus ist auf Hardware
noch ungeprüft. Historische Hashes anderer Berichte gelten nicht für diese Datei.

Der nächste Boardtest bleibt **ohne angeschlossenen Motor** und benötigt eine
separate Update-Durchführung durch den Bediener. Danach erneut einmalig:

```text
StepperHardwareTest 3 CONFIRM_POWER_WIRING_EN
```

Erwartete Teilmenge bei erfolgreichen Prüfungen:

```json
{"Error":"None","Stage":"CurrentPolicy","Reason":"None","HardwareLocked":true,"ChopperRequested":"SpreadCycle","ChopperSelectionVerified":true,"IRUN":6,"IHOLD":2,"StealthChopRange":false,"BestCurrentResolution":false,"RegistersVerified":true,"Cleanup":true}
```

IFCNT muss relativ zu den Schreibzugriffen passen; der absolute Endwert muss
nicht wieder 4 sein. Vollständige IOIN/GCONF/CHOPCONF-Werte protokollieren,
EN HIGH und TOFF=0 prüfen. `Error:None` ist **keine Strom-/Bewegungsfreigabe**.
Ein bestromter Motorversuch bleibt ein separater Auftrag mit gesicherter
Boot-/EN-Schaltung, Motordaten und geeigneter Wicklungsstrommessung; Netzteil-
Eingangsstrom allein ist kein Wicklungs-RMS-Nachweis.
