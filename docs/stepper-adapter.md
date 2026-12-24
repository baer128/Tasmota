# Generischer Stepper: gesperrter Prototyp

Historischer Stand dieses Teilschritts: 23.12.2026. Der anschließende Stand mit
realem, gesperrtem Diagnosebackend ist in [tmotor-hardware-backend.md](tmotor-hardware-backend.md)
beschrieben. Zweiter Software-Teilschritt von Phase 3. Noch keine
Motorfreigabe und noch kein aktives TMC2209-/FastAccelStepper-Hardware-Backend.

## Implementiert

- `include/generic_stepper.h` und `tasmota/generic_stepper.cpp`: portabler
  C++11-Steuerungskern, ohne Arduino-Abhängigkeiten und ohne Fütterungsbegriffe.
- `Backend`: Schnittstelle für geprüfte UART-Reservierung, TMC-Konfiguration,
  STEP-Engine, Status, Halt und Ressourcenfreigabe. **Die ESP32-Implementierung
  dieser Schnittstelle fehlt noch.** Hosttests verwenden ausschließlich Fakes.
- `xdrv_125_generic_stepper.ino`: Tasmota-Command-Dispatcher für Status und
  ausdrücklich gesperrte Move-/Stop-Anfragen. Treibernummer 125 und Befehlsnamen
  waren im festgelegten Upstream-Stand frei; vor einem Rebase erneut prüfen.
- Eigenes Environment `tasmota32-tmotor-stepper`. Der Name entspricht erstmals
  dem vom Upstream-Post-Skript erwarteten Präfix. Basis- und Kompatibilitätsbuilds
  bleiben eigenständige Environments.

Der Firmware-Controller wird ohne Backend und ohne Inbetriebnahmefreigabe
konstruiert. Er bleibt `Locked` und erzeugt keine GPIO-, UART-, RMT- oder
Task-Zuweisung. Es gibt keinen Befehl und keinen gespeicherten Schalter, der
ihn entsperrt. TMCStepper und FastAccelStepper bleiben ausschließlich im
bisherigen Compile-/Link-Probe-Environment eingebunden.

## Lebensdauer und Fehlerverträge

Die spätere Integration muss Controller und Backend für die gesamte Laufzeit
halten; Aufrufe erfolgen serialisiert aus einer Besitzer-Task, niemals aus
ISR-/Bibliothekscallbacks. Konstruktoren führen keine Hardwarezugriffe aus.
Keine temporären Engine-Objekte wie in der unaufgerufenen Link-Probe verwenden.

Initialisierung: Konfiguration prüfen, EN abschalten, UART reservieren,
Treiberidentität/Schreibzugriffe/Registerrücklesen prüfen, dann STEP-Ressourcen
reservieren. Bei einem Fehler keine weitere Initialisierungsstufe starten;
Halt und Freigabe versuchen, einschließlich bereits teilweise angelegter
Ressourcen. Eine fehlgeschlagene Bereinigung erhält einen eigenen Fehler.
Nach Initialisierungsfehler ist kein erneuter Startversuch im selben Controller
zulässig. Vor Prüf-/Reservierungsbeginn müssen die Backend-Pins bereits als
sicher und frei verifiziert sein; das ist keine Aufgabe dieses portablen Kerns.

Die Bibliotheksprobleme aus [stepper-compatibility.md](stepper-compatibility.md)
sind **nicht behoben**: TasmotaSerial bietet keinen öffentlichen Blick auf seinen
UART-Belegungsbitmap; die fehlerhafte Erschöpfungsschleife lässt sich deshalb
nicht allein durch `getUart()` nach `begin()` absichern. Ebenso reicht ein
FastAccelStepper-Zeiger nicht als Nachweis erfolgreicher Task-/RMT-Allokation.
Es gibt deshalb bewusst keinen Wrapper, der diese Rückgabewerte als Erfolg
umdeutet. Vor dem echten Backend ist eine geprüfte, eng begrenzte Lösung für
Reservierung, Fehlerweitergabe und Lebensdauer nötig. Originalbibliotheken und
Tasmota-Kern wurden in diesem Schritt nicht geändert.

Nach Bewegungsausfall werden Ressourcen nicht freigegeben, während noch ein
Callback oder eine Task darauf zugreifen könnte. `halt()` muss die Pulsausgabe
abbrechen und EN deaktivieren; bei Fehlschlag wird `StopFailed` gemeldet. Eine
weitere Stop-Anfrage darf Halt wiederholen, löscht aber keinen Fehler. Recovery
nach `Fault` erfordert in diesem Prototyp Neustart plus neue Referenzierung.
Die tatsächliche Wirksamkeit von Halt ist erst mit einem Hardware-Backend prüfbar.

## Einheiten, Aufträge und Position

Die interne API verarbeitet vorzeichenbehaftete STEP-Impulse (`int32_t`, ohne
Null und INT32_MIN), die letzte abgeschlossene Position ist ein `int64_t`-Zähler.
Geschwindigkeit: Impulse/s; Beschleunigung: Impulse/s²; Timeout: Millisekunden.
Vor Bewegungsannahme sind Referenzierung, freie Auftragsposition, Grenzen und
Zählerüberlauf zu prüfen. Es gibt keine Rundung oder implizite Vollschrittumrechnung.

`move(job_id, pulses, now_ms)` bestätigt nur die Annahme. Während der Fahrt
werden zweite Aufträge abgewiesen. `poll()` wertet das Backend und den Timeout
aus; signierte Pulssummen außerhalb des Auftragsbereichs sowie falsche
Endpositionen gelten als Fehler. Unsigned-Zeitdifferenzen behandeln einen
`millis()`-Überlauf; regelmäßiger Aufruf bleibt Pflicht. Bei Ablauf des Timeouts
hat die Fehlerbehandlung Vorrang vor einem erst dann abgefragten Abschluss.

Das Backend muss `sample()` ohne wartenden UART-Zugriff aus einem aktuellen
Statusabbild bedienen. Eine angenommene, noch wartende Fahrt zählt bereits als
laufend. UART-Diagnose muss separat mit begrenztem Zeitbudget aktualisiert
werden; dieser Scheduler ist Teil des noch fehlenden Hardware-Backends.

Ein Abschlussereignis mit Auftragskennung und Ergebnis bleibt bis
`takeCompletion()` erhalten. Vor dessen Abholung wird keine weitere Bewegung
angenommen. Auch ein fehlgeschlagener Teilstart erzeugt ein Fehlerereignis:
Bereits ausgegebene Impulse sind nicht auszuschließen. Jeder Fahrtfehler macht
die Position unsicher; es erfolgt keine automatische Wiederholung.

`reference()` setzt ausschließlich einen manuell bestätigten Softwarebezug.
Während einer Fahrt ist `positionKnown()` falsch; der gespeicherte Zähler bleibt
bis zum Abschluss unverändert. Auch nach erfolgreicher Pulsausgabe gibt es keine
Bestätigung der Rotorposition. Der Prototyp deaktiviert nach Fahrtende immer EN;
Nachgeben des Rotors wird ohne Sensor nicht erkannt. Haltestrom-/Abschaltpolitik,
Persistenz und physische Referenzierung sind noch zu integrieren.

Die Kennung korreliert Aufträge und Ereignisse, bietet aber noch keine
Wiederholungserkennung. MQTT-Deduplizierung, persistentes In-flight-Journal und
Neustart-/Zeitplanbehandlung gehören zu späteren Integrationsschritten. Der
Futterautomat ist weiterhin unimplementiert und bleibt ein separates Modul.

## Konfiguration

Kein Motorstrom wird voreingestellt. RMS-Fahrstrom muss positiv und höchstens
so groß wie eine verifizierte Motor-/Boardgrenze sein; Haltestrom darf den
Fahrstrom nicht überschreiten. Diese Grenze muss später aus der freigegebenen
Hardwarekonfiguration kommen, nicht aus einem ungeprüften MQTT-Payload.
Mikroschritte: Zweierpotenzen 1 bis 256; UART-Adresse: 0 bis 3; Sense-Widerstand:
endlich, größer 0 und höchstens 1 Ohm. Für T-Motor bleibt die Quelle
`TMOTOR_R_SENSE_OHM = 0.12f` in `include/tmotor_hardware.h`; das spätere Backend
muss den zentralen Wert übernehmen. Im Kern bedeutet Sense=0 „unkonfiguriert“.

Vorläufige Softwareobergrenzen sind 100.000 Impulse/s, 1.000.000 Impulse/s² und
INT32_MAX ms Timeout. Dies sind Validierungsgrenzen, **keine erprobten
Motorbetriebswerte**; für die reale Mechanik sind engere Grenzen festzulegen.
GPIO-Konfiguration, persistente Einstellungen und Webkonfiguration fehlen noch.
Die Stromwerte im Testprogramm sind synthetische Fake-Daten, keine Vorgabe für
unseren unbekannten NEMA17-Motor.

## Diagnosebefehle

Nur in `tasmota32-tmotor-stepper` verfügbar, über Tasmotas üblichen
Command-Dispatcher. Konsolen-/MQTT-Laufzeit auf dem ESP32 wurde nicht getestet.

| Befehl | Verhalten dieses Builds |
| --- | --- |
| `StepperStatus` | State=`Locked`, Error=`HardwareLocked`, Busy=false, PositionReferenced=false, HardwareBackend=false |
| `StepperMove 160` | Accepted=false, Error=`HardwareLocked`; Einheit STEP-Impulse |
| `StepperMove -160` | Ebenfalls gesperrt |
| `StepperMove 160x`, `StepperMove 0`, fehlender/überlaufender Wert | Error=`InvalidMove`, keine stille Teilkonvertierung |
| `StepperStop` | Error=`HardwareLocked`; behauptet keine Wirkung auf reale Hardware |

Die numerische Syntax ist eine optionale Vorzeichenstelle und mindestens eine
Ziffer, ohne Leerzeichen/Nachkommastellen; der vollständige Payload wird geprüft.
Dies ist noch kein freigegebenes Bewegungsprotokoll: Die Command-Schicht bekommt
erst zusammen mit dem echten Backend Auftragskennungen und Abschlussmeldungen.

## Reproduzieren und Prüfgrenzen

```sh
./tools/test-stepper.sh
./tools/build-tmotor.sh -e tasmota32-tmotor-stepper
```

Die zwei Host-Testprogramme verwenden C++11, `-Wall -Wextra -Werror -pedantic`
und UndefinedBehaviorSanitizer. Sie prüfen Initialisierungsreihenfolge und
Teilfehler-Bereinigung, fehlende Freigabe/Backend/Konfiguration, Stromgrenzen,
Busy-/Ereignisverhalten, Vorzeichen/Überläufe, Kommunikations-/Enginefehler,
Teilstart, Stopfehler, Positionsabweichung, Timeout einschließlich Zeitgeberüberlauf
sowie die tatsächlichen Tasmota-Handler gegen einen kleinen Host-Shim.
Dieser Shim ersetzt keine Prüfung von Tasmotas Dispatcher, MQTT oder WLAN.

Beide Host-Testprogramme sind erfolgreich, ohne UBSan-Befund. Die abschließenden
Firmwarebuilds vom 23.12.2026 sind ebenfalls erfolgreich:

| Environment | Flash laut PIO | Statisches RAM |
| --- | --- | --- |
| `tmotor-base` | 1.395.962 Bytes (47,3 %) | 60.316 Bytes |
| `tasmota32-tmotor-stepper` | 1.397.242 Bytes (47,4 %) | 60.396 Bytes |

Die ELF-Symbolprüfung bestätigt die drei Command-Handler und `Xdrv125` im
Prototyp; der Basisbuild enthält sie nicht. Beide enthalten weder TMC2208Stepper-
UART-Implementierungen noch die FastAccelStepper-Task. Unaufgerufene Teile des
Steuerungskerns werden durch den Linker entfernt. Der Zuwachs von 1.280 Bytes
Flash und 80 Bytes RAM ist daher keine Größenprognose für den aktiven Motortreiber.

Der erste vollständige Prototyp-Build meldete sechs bekannte
`__STDC_WANT_LIB_EXT1__`-Redefinitionswarnungen. Der abschließende inkrementelle
Lauf meldete keine Compilerwarnungen; das ist keine Zusicherung eines
warnungsfreien Clean-Builds. Der bestehende Basis-Environment-Name löst weiterhin
die dokumentierte Upstream-Namenswarnung aus; das neue Environment tut dies nicht.

Firmwaregrößen, Prüfsummen, getestete Quellprüfsummen und Logpfade stehen in
[stepper-adapter-results.json](stepper-adapter-results.json).
Kein Flashen, keine Hardwaretests, kein Push. Originale Tasmota-
Treiber, die bestehenden Bibliotheken und die VS-Codium-Installation bleiben
unverändert. Motor-/Boarddaten, EN bei Boot, OLED-Pinwiderspruch und späteres
MT6816-Backend bleiben offen.
