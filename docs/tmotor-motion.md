# T-Motor: explizite Motorsteuerung per Konsole

> Historischer Entwicklungsstand. Aktuelle GPIO-Zuordnung, Persistenz, Rsense,
> Befehle und Abnahme: [Universeller TMC2209-Treiber](tmc2209.md).
> Die funktionierende OLED-Integration ist inzwischen benutzerseitig bestätigt.

Stand: 26.12.2026. **Dieser Build ist bewegungsfähig.** Er ersetzt die
permanente Bewegungssperre der älteren Diagnose-Builds auf ausdrücklichen Auftrag.
Der Dateiname `tasmota32-tmotor-hwtest` bleibt aus Kompatibilitätsgründen erhalten.
Keine eigenen Hardwaretests, Flashvorgänge oder Pushes wurden durchgeführt.
Benutzerseitig bestätigt sind bisher UART-Adresse 3, Registerkommunikation und
SpreadCycle-Konfiguration; reale STEP-Signale, Motorstrom und Bewegung dieser
Version sind noch nicht verifiziert.

**Einheitliche Einheiten seit 26.12.:** `StepperMove` und `Position` zählen
Mikroschritte (= STEP-Pulse), `StepperSpeed` gilt in Mikroschritten/s und
`StepperAccel` in Mikroschritten/s². Alle drei beziehen sich auf die mit
`StepperMicrosteps` gewählte Auflösung. Es erfolgt keine Multiplikation mit
der Auflösung. Bei 1/16 entsprechen 16 Pulse einem Vollschritt und 160 Pulse/s
zehn Vollschritten/s.

Die Zahlenwerte der Defaults bleiben 100 und 200: jetzt **100 Mikroschritte/s
und 200 Mikroschritte/s²**, bei 1/16 also physisch langsamer als im vorherigen
Build. Ein Wechsel der Auflösung verändert weder die eingestellten Zahlen noch
die Pulszeiten automatisch, sondern den Drehwinkel pro Puls. Ältere Builds
verwenden andere Einheiten; Befehlsfolgen vor Wiederverwendung prüfen.

## Bedienmodell

- Boot: keine STEP-Pulse, keine automatische Freigabe. Nach Tasmotas GPIO-Setup
  (`FUNC_PRE_INIT`) setzt der Treiber EN/GPIO2 auf HIGH, sofern alle fünf Motorpins
  in Tasmota `None` sind. **Vor diesem Hook, im ROM-Bootloader und während Reset
  kann Firmware den EN-Pegel nicht gewährleisten.** GPIO2 bleibt Strapping-Pin;
  keine pauschale Pull-up-Empfehlung ohne Prüfung des Boot-/Downloadverhaltens.
- `StepperEnable 1` prüft Pins, reserviert UART2 (ersatzweise UART1, niemals UART0),
  prüft den Treiber mit EN HIGH, konfiguriert die Register, reserviert RMT und
  aktiviert zuletzt TOFF=3/EN LOW. **Dabei kann bereits Haltestrom fließen und der
  Rotor sich ausrichten**, obwohl noch keine STEP-Pulse ausgegeben werden.
- Nur nach erfolgreicher Freigabe akzeptiert `StepperMove` einen Auftrag.
  Antwort `Accepted:true` bedeutet angenommen, nicht fertig. Es gibt keine Queue.
- Nach erfolgreichem Auftrag setzt der Treiber EN HIGH, gibt RMT/UART frei und
  meldet `Disabled`. Für jeden weiteren Auftrag erneut `StepperEnable 1` senden.
  Kein Haltemodus nach Bewegungsende. Zwischen expliziter Freigabe und Bewegung
  bleibt der Treiber bestromt; `StepperEnable 0` deaktiviert ihn.
- Einstellungen nur deaktiviert ändern, nicht während einer Bewegung oder bei
  bestromtem Stillstand. Alle Werte sind flüchtig, werden nicht im Flash
  gespeichert und kommen nach Neustart auf die unten genannten Defaults zurück.
- Keine Verknüpfung mit Tasten, OLED, MT6816, Fütterungszeiten oder Futterportionen.
  Bestehende native Tasmota-Displayfunktionen bleiben unabhängig nutzbar.

## Befehle und tatsächliche Grenzen

Ganzzahlige Werte; keine Dezimalzahlen, Einheitenzusätze oder unvollständigen
Zahlen. Parameterlose Einstellbefehle geben den Status zurück. Modusnamen sind
unabhängig von Groß-/Kleinschreibung. `Move 0` ist kein Stop-Befehl.

| Befehl / Beispiel | Bereich / Wirkung | Default |
| --- | --- | --- |
| `StepperMove 10` / `StepperMove -10` | Relative ganze Mikroschritte/STEP-Pulse; Betrag 1…4096; berechnete Laufzeit einschließlich Rampe höchstens 120 s | Kein Auftrag |
| `StepperStop` | Sofortiges Abschalten von EN, Abbruch der Pulsausgabe; keine Bremsrampe | – |
| `StepperSpeed 100` | 1…10000 Mikroschritte/s (= STEP-Pulse/s) | 100 |
| `StepperAccel 200` | 1…1000000 Mikroschritte/s² (= STEP-Pulse/s²) | 200 |
| `StepperMicrosteps 16` | 1, 2, 4, 8, 16, 32, 64, 128, 256; Mikroschritte pro Vollschritt | 16 |
| `StepperCurrent 200` | 29…1000 mA RMS angefordert; muss ≥ HoldCurrent und im gewählten Spannungsbereich darstellbar sein | 200 |
| `StepperHoldCurrent 85` | 29…Current mA RMS; zusätzlich im gemeinsamen VSENSE-Bereich darstellbar | 85 |
| `StepperMode SpreadCycle` | SpreadCycle explizit wählen | SpreadCycle |
| `StepperMode StealthChop` | Nur bei darstellbarer Stromkonfiguration und IRUN 8…31; keine automatische Stromerhöhung | – |
| `StepperEnable 1` / `StepperEnable 0` | Explizit initialisieren/bestromen bzw. abschalten/abbrechen | 0 |
| `StepperStatus` | Einstellungen, angeforderte Bewegung, letzter abgeschlossener Positionsstand, Gültigkeit und Fehler | – |
| `StepperReset` | Deaktiviert und nicht beschäftigt: relativen Mikroschrittzähler auf 0 setzen; keine Referenzfahrt | – |
| `StepperAddress 3` | UART-Adresse 0…3; ändert keine DIP-Schalter | 3 |
| `StepperHardwareTest 3 CONFIRM_POWER_WIRING_EN` | Bestehende Diagnose mit Motor deaktiviert; nur bei deaktiviertem Betriebszustand | Explizite Adresse erforderlich |

Die Stromobergrenze 1000 mA ist eine **Softwaregrenze, keine bestätigte Motor-
oder Platinenfreigabe**. Motor-, Versorgung-, Kühlungs- und Shuntdaten müssen jede
Erhöhung rechtfertigen. Die Standardwerte werden niemals automatisch erhöht.
Die Stromkonfiguration wird insgesamt geprüft: bei niedrigem Fahrstrom zunächst
Haltestrom reduzieren; bei Wechsel in einen höheren VSENSE-Bereich kann ein sehr
kleiner Haltestrom nicht mehr darstellbar sein (`CurrentNotRepresentable`).

Bei jeder Auflösung gelten dieselben Grenzen: Move −4096…−1 bzw. 1…4096,
Speed 1…10000 und Accel 1…1000000. Die Geschwindigkeits- und
Beschleunigungsgrenzen gelten direkt für STEP-Pulse und werden nicht erneut
mit `StepperMicrosteps` multipliziert. 4096 Pulse entsprechen bei 1/16 einem Weg
von 256 Vollschritten und bei 1/256 einem Weg von 16 Vollschritten.

Status kennzeichnet `Unit:Microsteps`, `SpeedUnit:Microsteps/s`,
`AccelUnit:Microsteps/s^2` und `MaxMoveMicrosteps:4096`. Null, negative Werte und
Werte außerhalb des Bereichs werden bei Speed/Accel abgelehnt; keine stille
Begrenzung. Ein über 120 s dauernder Auftrag bleibt auch bei gültigen Werten
unzulässig (`MoveDurationLimit_120s`). Es gibt keine zusätzlichen Bewegungsbefehle,
keinen Jerk-Parameter und keine Futterautomatenlogik.
Ein ungültiger Befehl ändert die Einstellungen nicht. `Busy`,
`DisableBeforeConfig`, `EnableRequired`, `MovePulseLimit_4096`,
`MoveDurationLimit_120s` und `StealthChopRequiresIRUN_8_31` benennen den Ablehnungsgrund.

## Stromberechnung und Chopper

Zentral: `TMOTOR_R_SENSE_OHM` in `include/tmotor_hardware.h`, vorläufig 0,12 Ω.
Die Betriebsdefaults und Grenzen stehen in `include/tmotor_motion.h`.
Die älteren `TMOTOR_TEST_*`-Werte bleiben ausschließlich für die deaktivierte
Diagnose erhalten (200/100 mA angefordert, nominal ebenfalls 198,874/85,232 mA).

Mit digitaler Referenz (`i_scale_analog=0`), externen Shunts und VSENSE=1:

```
I_RMS = (CS + 1) / 32 × 0,180 V / (R_SENSE + 0,020 Ω) / √2
```

Fahrstrom wird auf die darunterliegende Registerstufe abgerundet. Beim Haltestrom
wird eine ausdrücklich begrenzte Rundungstoleranz von **höchstens 0,5 mA** verwendet,
damit die als ganze mA gewünschte Stufe 85 mA nicht auf 56,821 mA fällt. Es wird
niemals um eine ganze Registerstufe nach oben gerundet; Haltestrom überschreitet
auch den nominalen Fahrstrom nicht. Bei größeren Fahrstromanforderungen wechselt
die Berechnung bei Bedarf auf VSENSE=0/0,325 V und prüft beide Ströme neu.

Für die Defaults ergibt sich:

| Sollwert | Register | Nominaler RMS-Strom |
| --- | --- | --- |
| 200 mA Fahrt | IRUN=6, VSENSE=1 | 198,874 mA |
| 85 mA Halt | IHOLD=2 | 85,232 mA |

Status liefert `Current`, `HoldCurrent`, `NominalRun_uA`, `NominalHold_uA`,
`Sense_uOhm`, `IRUN`, `IHOLD` sowie `CurrentProvisional:true`. Dies sind berechnete
Werte, keine Messungen. Shunt-Toleranz, reale Bestückung und Regelqualität sind
offen. Niedrige CS-Werte verschlechtern die nutzbare Mikroschrittauflösung.
StealthChop benötigt gemäß Datenblatt IRUN≥8: bei 0,12 Ω etwa 255,695 mA.
`StepperMode StealthChop` wird bei 200 mA deshalb abgelehnt. Nur nach separat
bestätigter elektrischer Eignung wäre z. B. 260 mA angefordert darstellbar; dies
gehört **nicht** zum ersten Bewegungstest.

Die Betriebsinitialisierung setzt `pdn_disable=1`, `mstep_reg_select=1`,
`i_scale_analog=0`, `internal_rsense=0`, MRES entsprechend der Auflösung und
berücksichtigt den invertierenden SPREAD-Eingang. CHOPCONF verwendet TOFF=3,
TBL=2 (32 Takte), HSTRT=5, HEND=0, DEDGE=0 und Interpolation. VACTUAL=0 verhindert
einen internen Geschwindigkeitsgenerator; TPWMTHRS=0 verhindert automatisches
Umschalten, TCOOLTHRS/COOLCONF=0 deaktivieren CoolStep. TPOWERDOWN=20 und
PWMCONF=0xc10d0024 werden explizit gesetzt. StealthChop benötigt zusätzlich reale
Autotuning-/Motorprüfung; zulässige Registerwerte garantieren keinen guten Lauf.
Lesbare Konfiguration wird tatsächlich über UART zurückgelesen; nicht lesbare
Register erhalten keine erfundene Rücklesung: write-only Register werden über IFCNT
quittiert, insbesondere IHOLD_IRUN bleibt nicht rücklesbar.

Grundlage: [TMC2209-Datenblatt, Kap. 5–9 und Registerbeschreibung](https://www.analog.com/media/en/technical-documentation/data-sheets/TMC2209_datasheet_rev1.09.pdf).

## Asynchronität, Position und Fehler

Der generische Controller bleibt Backend-unabhängig. `tmotor_runtime.h` übergibt die angeforderten STEP-Pulse unverändert,
verwendet Geschwindigkeit/Beschleunigung direkt als Pulsraten, verwaltet Freigabe und relativen Zähler; `tmotor_backend.cpp`
übernimmt UART/GPIO/RMT. Keine Änderungen am Tasmota-Kern erforderlich.

RMT verwendet 1 MHz, 4 µs STEP-HIGH, mindestens 1 ms DIR-Setup und eine endliche,
symmetrische Beschleunigungs-/Bremsrampe. Kurze Wege erreichen die gewünschte
Höchstgeschwindigkeit nicht. Zeitintervalle werden auf ganze µs aufgerundet.
Ein begrenzter Puffer im internen RAM enthält den kompletten Auftrag; die
Initialberechnung ist endlich, die Ausgabe läuft danach per RMT/Interrupt.
Keine wartende Bewegungsschleife und kein eigener Motor-Task. Lange LOW-Phasen
werden in zusätzliche LOW-Symbole aufgeteilt, ohne zusätzliche STEP-Flanken.

Der Fertig-Interrupt setzt nur ein atomares Flag. Tasmotas Loop prüft dieses und
schaltet nach Abschluss EN HIGH; die Abschaltung hat die normale Loop-Latenz.
Alle 100 ms wird höchstens ein Statusregister gelesen (UART-Antwortfrist 20 ms,
zusätzlich begrenzte TX-Wartezeit); DRV_STATUS, IOIN, GCONF und CHOPCONF rotieren.
Transportverlust, Fehler-/Warnflags, geänderte Konfiguration, Zeitüberschreitung
oder Pin-Konflikt führen zum Abschalten. Dies ist keine zertifizierte
Notabschaltung; bei blockierter Firmware ist die Loop-Überwachung verzögert.
Vor Settings-Speicherung, OTA-Unterbrechungsstopp und Neustart stoppt der Treiber
über vorhandene Hooks. Keine Flash-/Dateioperationen parallel zum Ersttest starten.

`Position` zählt **erfolgreich ausgegebene Mikroschritte/STEP-Pulse**, nicht gemessene
Rotorbewegung. Anfangswert 0 bedeutet relative Software-Referenz seit Neustart,
niemals absolute Position (`AbsolutePosition:false`). Während Bewegung wird nur
der letzte abgeschlossene Stand angezeigt, `PositionValid:false`. Bei Stop oder
Fehler ist die tatsächlich ausgeführte Teilstrecke unbekannt: `StepperReset` ist
vor erneuter Freigabe erforderlich. Reset ist eine bewusste neue relative Null,
kein Ausgleich möglicher Schrittverluste. Bei Änderung der Mikroschrittauflösung
bleibt der kumulierte Pulszähler erhalten; er bezeichnet dann keine einheitlich
skalierte Drehstrecke. Für eine neue Messreihe gegebenenfalls `StepperReset` nutzen. Nach vollständigem Auftrag lässt sich
die Richtung mit erneutem Enable und negativem Move wechseln. Während Bewegung
wird ein weiterer Move als `Busy` abgelehnt; für sofortigen Wechsel erst Stop,
Reset, Enable, Move. Stop ist hart; mechanisches Nachlaufen bleibt möglich.

## Erster kontrollierter Test durch den Betreiber

1. Backup und Rückweg bereithalten. Versorgung, Motoranschlüsse, Motor-Nennstrom,
   EN/Strapping und mechanischen Freiraum prüfen. Motor nie unter Spannung stecken.
   Installation/Flashen ist ein separater, hier nicht ausgeführter Schritt. Für
   OTA die App-Datei `.bin`, **nicht** `.factory.bin` verwenden.
2. Nach Start `StepperStatus`: `Disabled`, `Enabled:false`, `Busy:false`, Adresse 3,
   SpreadCycle, 200/85, Microsteps 16. GPIO2/18/23/26/27 müssen `None` bleiben.
   OLED SCL21/SDA22 und Tasten sind unabhängig. EN HIGH und keine STEP-Flanken messen.
3. Zunächst ohne angeschlossenen Motor die vorhandene Diagnose ausführen:

   ```text
   StepperHardwareTest 3 CONFIRM_POWER_WIRING_EN
   ```

   Erwartung: `Error:None`, `Communication:true`, `RegistersVerified:true`,
   `CurrentWriteAck:true`, `Cleanup:true`; keine Pulse, EN HIGH, TOFF=0.
   `HardwareLocked:true` in **dieser Diagnoseantwort** bezeichnet ihre weiterhin
   gesperrte Testfunktion, nicht die generelle Fähigkeit des neuen Builds.
4. Spannung abschalten, passenden Motor anschließen und wieder starten.
   Für den ersten kurzen Weg bewusst langsamer einstellen; Befehle einzeln:

   ```text
   StepperEnable 0
   StepperReset
   StepperSpeed 10
   StepperAccel 20
   StepperStatus
   StepperEnable 1
   ```

   Enable muss `Error:None` liefern. Ab hier kann Strom fließen/der Rotor einrasten.
   Bei Geräusch, unerwartetem Strom oder Erwärmung sofort `StepperEnable 0` bzw.
   Versorgung abschalten. Keine Stromerhöhung zur Fehlerbehebung.
5. Dann `StepperMove 1`. Erwartung: `Accepted:true`, genau ein STEP-Puls (1/16 Vollschritt), anschließend
   Status `Disabled`, `Position:1`, `PositionValid:true`, EN HIGH. Reale Stromform,
   Pulszahl, Polarität und Drehbewegung mit geeignetem Messmittel kontrollieren.
6. Nach erfolgreicher Prüfung einzeln `StepperEnable 1`, `StepperMove -1`;
   Abschlussposition 0. Anschließend ±10 Mikroschritte testen; für einen ganzen Vollschritt bei 1/16
   `StepperMove 16` bzw. `StepperMove -16` verwenden. Während einer
   längeren langsamen Bewegung `StepperStop` und die Reaktion der Weboberfläche
   prüfen; danach `StepperReset`. Status-/Registerfehler vor erneutem Versuch klären.

Aktuelle Testergebnisse, Firmwaregröße und Prüfsummen: `tmotor-pulse-units-results.json`.
`tmotor-motion-results.json` und `tmotor-microsteps-results.json` dokumentieren
die älteren Builds mit teilweise noch auf Vollschritte bezogenen Befehlen.

## Lokaler Validierungsnachweis: einheitliche Pulseinheiten

Sieben Host-Testläufe mit UBSan bestanden. Zusätzlich zu Bewegungs-, Abbruch-,
Fehler- und Statusprüfungen vergleicht die Regression die vollständige RMT-
Pulsfolge bei allen neun Auflösungen. Unabhängiger Zeitnachweis: 200 Pulse bei
100 Pulsen/s und 200 Pulsen/s² benötigen 2,5 s zuzüglich 1 ms Setup und
Mikrosekunden-Rundung. Minima/Maxima, ungültige Werte und die 120-s-Grenze werden
bei allen Auflösungen geprüft. Es sind simulierte Tests, keine realen Motorversuche.

Vollständiger Release-Build nach Clean mit leerem Objektcache: erfolgreich,
1664 Objekte, 187,48 s. Sechs bekannte `__STDC_WANT_LIB_EXT1__`-Warnungen.
OTA-App: **1.418.912 Byte**, statischer RAM: **60.644 Byte**; freier Platz in der
unveränderten App-Partition: **1.530.208 Byte**. Dynamische RMT-Puffer kommen zum
statischen RAM hinzu. Imageprüfsummen, ESP32-/4-MB-Header, Factory-Einbettung,
Partitionstabelle und unveränderter Safeboot wurden offline geprüft.

OTA-Datei: `build_output/firmware/tasmota32-tmotor-hwtest.bin` (nicht `.factory.bin`).
SHA-256: `23b50b0e1acba8a16500045e29a634100975a7d4d0b165d89415dc91cf55f63a`.
Dateiname und Versionskennung allein unterscheiden diesen Build nicht von den
vorherigen Einheitenvarianten. Kein Hardwarezugriff, Flashen oder Push.
