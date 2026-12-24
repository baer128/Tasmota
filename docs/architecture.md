# Architekturentscheidung und Integrationsgrenzen

Stand: 24.12.2026. Adapterkern und reales Diagnosebackend vorhanden; Motorbetrieb gesperrt.

## Generischer Stepper (C++)

Ziel: Ein eigener nativer Tasmota-Treiber bindet UART-Konfiguration und eine asynchrone
STEP-Engine an. Er kennt keine Kammern, Fütterungszeiten oder Leerzustände.
Tasmotas Command-Dispatcher, Web-Hooks, GPIO-Zuordnung und Statusausgabe werden
wiederverwendet; der bestehende A4988-Treiber bleibt unverändert.

Bibliotheken im isolierten Kompatibilitäts-Environment (nicht im Basisbuild):

| Bibliothek | Tag | Commit |
| --- | --- | --- |
| TMCStepper | v0.7.3 | c425c40f0adfa24c1c21ce7d6428bcffc2c921ae |
| FastAccelStepper | v0.34.0 | 8f0b9232f4ae6b2a97fdf019f24b273667db8400 |

Quellen: [TMCStepper](https://github.com/teemuatlut/TMCStepper/tree/v0.7.3),
[FastAccelStepper](https://github.com/gin66/FastAccelStepper/tree/v0.34.0).
Der Compile-/Link-Test ist erfolgreich. Ressourcenbefunde und verbleibende
Laufzeitgrenzen stehen in [stepper-compatibility.md](stepper-compatibility.md).
Der neue Diagnosepfad verwendet eine gemeinsame UART-Registry und direkt
geprüfte IDF-RMT-Allokation ohne zusätzliche Task. FastAccelStepper ist dort nicht
integriert. Keine Hardware-Kompatibilitätszusage; siehe [Hardware-Backend](tmotor-hardware-backend.md).

- Interne Position und Fahrtziele in ganzzahligen STEP-Impulsen/Mikroschritten;
  keine stillschweigende Rundung von Vollschritt-Äquivalenten.
- Bei 200 Vollschritten und 1/16-Mikroschritten entsprechen 10 Vollschritte
  genau 160 Impulsen, die halbe Kammerteilung 80 Impulsen.
- Geschwindigkeit in Impulsen/s, Beschleunigung in Impulsen/s² intern;
  Benutzeroberfläche muss ihre Einheit explizit anzeigen und umrechnen.
- Genau ein Auftrag gleichzeitig, eindeutige Auftragskennung und Abschlussereignis.
  Ein Abschluss bestätigt die Pulsausgabe, nicht die tatsächliche Rotorposition.
- Stop, Zeitüberschreitung und UART-Fehler machen eine laufende Fahrt fehlerhaft.
  Der übergeordnete Nutzer erhält ein Ereignis statt eines vorzeitigen Erfolgs.
- Mikroschrittauflösung und relevante Konfiguration dürfen während einer Fahrt
  nicht verändert werden. Stromgrenzen erfordern Motor- und Shunt-Verifikation.
- UART-Diagnose läuft mit begrenzten Zeitbudgets außerhalb des STEP-Pfades.
  Kommunikationsprüfung muss Versionskennung und erfolgreiche Schreibzugriffe
  berücksichtigen; eine Nullantwort ist kein gültiger Nachweis.
- Hardware-Ressourcen der STEP-Engine (RMT/MCPWM/PCNT, Interrupts und Tasks)
  explizit prüfen. Der Basisbuild deaktiviert IR/WS2812, garantiert aber dadurch
  allein noch keine Konfliktfreiheit.

Die Namen `StepperStatus`, `StepperMove` und `StepperStop` sind am festgelegten
Release kollisionsfrei und als gesperrte Diagnose implementiert. Die produktive
Bewegungs-API, Persistenz und Hardwareanbindung sind noch offen. Aktueller
Implementierungsstand: [stepper-adapter.md](stepper-adapter.md).

## Futterautomat (separates C++-Modul)

Die Zustandsmaschine wird als hardwareunabhängiger C++-Teil mit einem kleinen
Stepper-Adapter entworfen. So lassen sich Slotwechsel, Fehler und Resetfälle
ohne Berry-Laufzeit und ohne ESP32 testen. Berry bleibt im Basisbuild verfügbar,
ist aber keine zweite Instanz der Fütterungslogik.

MQTT, Web, Taste und lokale Timer erzeugen dieselben Ereignisse. Alle Sperren
werden zentral geprüft: leer, Nachfüllmodus, laufende Fahrt, Positionsunsicherheit
und für zeitgesteuerte Aktionen ungültige Uhrzeit. Die Zustandsmaschine fordert
160 Impulse bei 1/16 an; nur sie kennt die 20-Kammer-Geometrie.

Persistenzentwurf: vor jeder Bewegung einen ausstehenden Auftrag dauerhaft
festhalten, nach Abschluss den Folgezustand atomar sichern. Beim Start mit
ausstehendem Auftrag keine Wiederholung; Position als unsicher behandeln.
Versionskennung, Prüfsumme, Power-loss-Verhalten und Flashverschleiß müssen
an der gewählten Tasmota-Speicherschnittstelle geprüft werden. Keine STEP-weiten
Flashschreibzugriffe und keine Annahme, dass verzögertes Speichern resetfest ist.

Doppelte MQTT-Nachrichten benötigen eine definierte Auftragskennung und
Deduplizierung. Zwei gleiche nackte `Feed 1`-Nachrichten können nicht sicher als
Wiederholung oder als zwei absichtliche Fütterungen unterschieden werden.
Das endgültige Protokoll muss dies lösen; retained Bewegungsbefehle werden
nicht unterstützt. Lokale Timer benötigen einen persistenten Zeitfensterbezug.

Nachfüllen besitzt expliziten Eintritt, kontrollierte Schritte und bewusste
Abschlussbestätigung. Mechanisches Abdecken/Entfernen des Auswurfs bleibt Teil
der Bedienprozedur, nicht eine behauptete Softwaregarantie.

## Freigabestufen

1. Dokumentenabgleich und Basisbuild: keine Motorzuordnung, kein Flashen.
2. Isolierter Bibliotheksbuild: APIs und Ressourcen prüfen, keine automatische Fahrt.
3. Hardware-Inbetriebnahme: Revision, Spannungen, EN bei Reset, Shunts, Motor,
   UART und Display nachweisen; dann kontrollierter Bewegungsprototyp.
4. Simulierte Zustandsmaschine und 20-Kammer-CAD, danach Integration und reale Tests.

Das Fehlen eines verifizierten Positionssensors bleibt eine ausdrückliche Grenze.
MT6816-Unterstützung ist eine spätere Option nach Prüfung von Magnet/Bestückung
und mechanischem Bezug; sie wird nicht stillschweigend vorausgesetzt.

## Konkretisierung nach Pin-Diagramm-Abgleich

Für Version 1 wird MT6816 ausschließlich dokumentiert; seine GPIOs 15/14/12/13
sind nicht frei zu verplanen. Eine spätere Positionsrückmeldung wird über einen
optionalen Adapter an die generische Motorsteuerung angebunden. Kammerzählung,
Leerstatus und Nachfüllen bleiben ausschließlich in der Futterzustandsmaschine.

DIP-Pegel bestimmen die UART-Adresse weiterhin, auch bei per Register gewählter
Microstep-Auflösung. Die spätere Initialisierung muss Adresse und Registerwerte
prüfen, bevor sie Bewegung erlaubt; Details im Hardware-Audit. Der OLED-
Quellenwiderspruch SDA21/SCL22 versus SDA22/SCL21 bleibt bis zum Boardabgleich
offen. Die Basisfirmware erhält dadurch keine neue GPIO-Zuordnung.

## Entscheidung für den gesperrten Hardwaretest

TMCStepper schreibt Register, der Adapter liest Antworten selbst über UART und
prüft deren Rahmen/CRC sowie Sollwerte. Beim nur schreibbaren IHOLD_IRUN wird
kein Cache als Rücklesen ausgegeben. EN=HIGH und CHOPCONF.TOFF=0 halten den
Treiber während der expliziten Diagnose deaktiviert. GPIO2 wird beim Boot nicht
softwareseitig umgeschaltet; sein sicherer Strapping-/Resetzustand muss vorher
physisch nachgewiesen sein.

Die STEP-Vorbereitung nutzt einen begrenzten, vorab berechneten RMT-Pulspuffer
statt der unzureichend rückgemeldeten FastAccelStepper-Allokation. Ein
nicht blockierender Versand ist vorbereitet, bleibt aber hinter einer festen
Sperre. Für realen Betrieb fehlen noch die ausdrücklich freigegebene Strom-/
Modusentscheidung, Bewegungsfreigabe und bewegungsbegleitende UART-Überwachung.
