# Codex-Handlungsanweisung: Tasmota-Firmware für LILYGO T-Motor / Aquarium-Futterautomat

**Stand:** 17.12.2026 – überarbeitete 20-Kammer-Geometrie  
**Ziel:** Ein in VS Codium / PlatformIO baubares, wartbares Tasmota-Firmwareprojekt mit universeller TMC2209-Schrittmotorsteuerung und darauf aufbauender Futterautomatenlogik.

> **Arbeitsauftrag an Codex:** Arbeite im geöffneten Projektverzeichnis. Untersuche zuerst die vorhandene Tasmota-Codebasis und die Hardwareunterlagen, dokumentiere belegte Fakten und Unsicherheiten und implementiere dann in kleinen, kompilierbaren Schritten. Keine Hardwarefunktionen oder GPIO-Belegungen erfinden. Wenn eine Voraussetzung nicht verifizierbar ist, mit klarer TODO-Markierung und sicherem Standard fortfahren.

## 1. Projekt und verbindliche Grundentscheidungen

- Hardware: bestelltes **LILYGO T-Motor ESP32**-Kit mit **TMC2209**, kleinem **OLED** und mehreren Tasten; Montage auf der Rückseite eines NEMA-17-Motors. **Genaue Boardrevision und Pinbelegung anhand Hersteller-Schaltplan und tatsächlich gelieferter Platine prüfen.**
- Stromversorgung: externes **12-V-Netzteil** für die Motorseite; Logikversorgung entsprechend Board-Schaltplan. Niemals 12 V auf ESP32-GPIOs geben.
- Entwicklung: **VS Codium + PlatformIO**; Tasmota-Quellcode aus dem offiziellen Repository. Stabile, zur Hardware passende Version auswählen und Version/Commit dokumentieren.
- Architektur: **Tasmota behalten** für WLAN, Konfigurations-AP, Webserver, MQTT, OTA, Timer, Tasten und OLED. Unnötige Treiber **per Build-Konfiguration deaktivieren**, nicht aus dem Upstream-Quellcode löschen.
- Motorsteuerung als **wiederverwendbares natives C++-Modul**, unabhängig von der Futterautomatenlogik. Vorhandene Tasmota-Unterstützung (`USE_A4988_STEPPER` bzw. aktueller Nachfolger) zuerst auf Funktionsumfang und Erweiterbarkeit prüfen.
- TMC2209-UART-Konfiguration möglichst mit **TMCStepper**; STEP-Generierung zunächst über den vorhandenen Tasmota-Treiber evaluieren. **FastAccelStepper** nur ergänzen, wenn die vorhandene Implementierung für nicht blockierende Bewegungen, Rampen und Stabilität nicht genügt. Bibliotheks-/ESP32-/Tasmota-Kompatibilität vor Integration testen.
- Fütterungslogik als klar getrenntes Modul (Berry oder C++ nach Prüfung der benötigten Schnittstellen); bevorzugt Tasmota-native Befehle und Statusmeldungen.

## 2. GitHub-Fork, Branches und transparente KI-Kennzeichnung (Pflicht)

- **Eigenen GitHub-Fork** des offiziellen Repositories `arendst/Tasmota` anlegen bzw. vorhandenen Fork verwenden. **Keine Änderungen direkt im Upstream-Repository.** Wenn Codex keinen GitHub-Zugriff oder keine Berechtigung besitzt, die erforderlichen Schritte und Befehle vorbereiten und um Freigabe bitten; keine Erstellung behaupten.
- Git-Remote `origin` auf den eigenen Fork, `upstream` auf `https://github.com/arendst/Tasmota.git` setzen. Ausgangsversion und Commit-SHA dokumentieren. `main` möglichst als synchronisierbaren, stabilen Stand pflegen; Arbeit in Branches wie `feature/tmc2209` und `feature/fish-feeder` durchführen. Branches nicht ohne Not parallel mit widersprüchlichen Änderungen pflegen; sinnvoll aufeinander aufbauen.
- Regelmäßig Änderungen aus `upstream` prüfen und bewusst übernehmen; Konflikte testen. Keine automatischen ungeprüften Merges. Für jede Änderung nachvollziehbare Commits und eine kurze Änderungsbeschreibung erstellen.
- **KI-Mitwirkung offenlegen:** Datei `AI_DISCLOSURE.md` anlegen und einen kurzen Hinweis in der README platzieren. Die Hinweise müssen sachlich bleiben und dürfen weder vollständig manuelle Prüfung noch Hardwaretests behaupten, solange diese nicht erfolgt sind.
- Empfohlener englischer README-Hinweis (bei Bedarf an tatsächliche Arbeit anpassen):

  > **AI-Assisted Development**  
  > This project is a fork of Tasmota and includes custom extensions developed with the assistance of OpenAI ChatGPT and Codex. AI tools may be used for software design, code generation, documentation, and testing support. Changes are reviewed and validated by the project maintainer before release. This is not an official Tasmota release.

- `AI_DISCLOSURE.md` soll die tatsächlich eingesetzten KI-Werkzeuge, Einsatzbereiche (Entwurf, Code, Dokumentation, Tests), Grenzen der Verifikation, menschliche Verantwortung und den Stand der Hardwaretests nennen. Bei Änderungen diese Angaben aktuell halten; keine pauschalen Behauptungen über den Ursprung *sämtlichen* Upstream-Codes.
- Vor Veröffentlichung oder einem Pull Request die **aktuellen** `CONTRIBUTING`-/Lizenz-/PR-Vorgaben des Tasmota-Projekts prüfen, einschließlich möglicher Regeln für KI-generierte Beiträge. KI-Einsatz in PR-Beschreibung transparent angeben. **Keine pauschale gesetzliche Kennzeichnungspflicht unterstellen**; projektspezifische Regeln und geltende Pflichten gesondert prüfen.
- Upstream-Lizenz, Copyright-Vermerke und Autorenhinweise unverändert respektieren. Fork und Releases eindeutig als **inoffiziell** kennzeichnen. Keine Zugangsdaten, privaten MQTT-Topics oder Secrets committen.

## 3. Recherche vor dem ersten Code-Commit (Pflicht)

1. Offizielles Tasmota-Repository und aktuelle Dokumentation prüfen: https://github.com/arendst/Tasmota
2. Herstellerunterlagen zum LILYGO T-Motor prüfen: https://github.com/Xinyuan-LilyGO/T-Motor . Exakte Boardrevision, Schaltplan, Pinbelegung, TMC2209-UART-Verdrahtung, OLED-Controller, I²C-Adresse, Tasten, BOOT/FLASH-Taste, zusätzliche Anschlüsse und Spannungsversorgung dokumentieren.
3. Vorhandenen Stepper-Code in Tasmota identifizieren: tatsächliche Befehlsnamen, Bewegungsart, Schrittzählung, Geschwindigkeit, Rampen, Interrupt-/Timer-Nutzung, Enable-Verhalten und unterstützte GPIO-Funktionen. **Frühere Chat-Beispiele wie `MotorMove` nicht ungeprüft als API übernehmen.**
4. TMCStepper prüfen: https://github.com/teemuatlut/TMCStepper . TMC2209-Konfiguration über UART, Strom-Einheiten, `rms_current`, Mikroschritte, StealthChop/SpreadCycle, Diagnose und Ausfallverhalten klären.
5. Falls nötig FastAccelStepper prüfen: https://github.com/gin66/FastAccelStepper . Ressourcen-/Timerkonflikte mit Tasmota/ESP32 ausschließen.
6. Eine kurze `docs/hardware-and-upstream-audit.md` erstellen: Quellen, Boardrevision, Pin-Tabelle mit **verifiziert/unverifiziert**, verwendete Softwareversionen, Integrationsentscheidung und offene Risiken.

**Abnahmekriterium Phase 1:** Keine behauptete Pinbelegung oder API ohne belegte Quelle. Ein dokumentierter, minimaler Build-Plan liegt vor.

## 4. Firmware-Build und schlanke Tasmota-Konfiguration

- Eigenes PlatformIO-Environment und passende `user_config_override.h`/Build-Overrides anlegen; Änderungen am Tasmota-Kern minimieren.
- Aktiv lassen: WLAN, Captive-/Konfigurations-AP bei fehlender Verbindung, MQTT, Weboberfläche, OTA, Zeit-/Timerfunktionen, GPIO-/Tastenfunktionen, OLED-Unterstützung, Berry (falls für Fütterungslogik genutzt), DS18B20 und ausgewählte weitere Temperatursensoren sowie erforderliche I²C-Funktionen.
- Nicht benötigte IR-, LED-Effekt-, Funk- und sonstige Gerätetreiber soweit möglich abschalten. **Keine notwendigen Tasmota-Kernfunktionen entfernen.**
- Buildgröße und Flash-Partitionen prüfen: OTA muss bei gewähltem Layout realistisch funktionieren. Release- und Debug-Build bereitstellen.
- Zugangsdaten **nicht** in Repository oder Binärdatei fest einkodieren; Konfiguration über Tasmota-Mechanismen.
- `README.md` mit Installations-, Flash-, Backup-, Wiederherstellungs- und Update-Anleitung erstellen.

## 5. Universelles Stepper-Modul (C++)

Das Modul darf **keine Kenntnisse von Fischfutter, Kammern oder Leerstatus** haben. Es bietet eine robuste Befehls-/Statusschnittstelle und eine eigene Konfigurationsseite **„Stepper-Konfiguration“** in Tasmota.

**Konfigurierbare Werte:**

| Parameter | Bedeutung |
|---|---|
| Schritte/Umdrehung | Standard 200 Vollschritte (1,8°), änderbar |
| Mikroschrittauflösung | z. B. 1/8, 1/16, 1/32, abhängig vom Treiber |
| Fahrstrom | TMC2209-Wicklungsstrom in mA; dokumentieren, ob RMS |
| Haltestrom | Stromreduktion bei Stillstand, soweit unterstützt |
| Motor nach Fahrt deaktivieren | ENABLE nach abgeschlossener Bewegung abschalten |
| Abschaltverzögerung | ms zwischen Fahrtende und ENABLE aus |
| Geschwindigkeit | konfigurierbare Fahrgeschwindigkeit mit klarer Einheit |
| Beschleunigung/Verzögerung | definierte Rampen |
| Drehrichtung invertieren | ohne Neuverdrahtung |
| GPIOs / UART | gemäß Boardbelegung, nur sichere und verfügbare Pins |

- Alle Einstellungen persistent speichern, mit plausiblen Grenzen validieren und auf der Weboberfläche anzeigen.
- Bewegung **asynchron und nicht blockierend** ausführen; WLAN/MQTT/Webserver dürfen nicht blockieren. STEP-Signal nicht durch blockierende Delay-Schleifen im MQTT-Callback erzeugen.
- Kommandos, z. B. `StepperMove <signed_full_steps>`, `StepperStop`, `StepperStatus`, `StepperEnable`, `StepperConfig`: endgültige Namen nach Prüfung auf Tasmota-Namenskollisionen festlegen und dokumentieren.
- **Einheiten explizit:** Befehle in Vollschritt-Äquivalenten oder alternativ Mikroschritten; für halbe Kammerabstände darf die API nicht stillschweigend runden. Geeignete interne Darstellung (Mikroschritte bzw. feste Positionseinheiten) festlegen.
- Motor nach Bewegungsende optional vollständig deaktivieren. Bei Abschaltung kein Haltemoment versprechen; mechanisches Rastverhalten berücksichtigen.
- Keine gleichzeitigen Bewegungen zulassen; klare Busy-/Fehlerantworten und definierte Stop-Strategie.
- UART-Ausfall, fehlender Treiber, ungültige Parameter, Reset während Bewegung und Timeout als Fehlerzustände behandeln.
- Motorstrom konservativ voreinstellen; tatsächlichen NEMA-17-Typ und thermische Grenzen vor Hardwaretest prüfen.

## 6. Spezifische 20-Kammer-Futterautomatenlogik und verbindliche Mechanik

### Neue Drehscheibe: Maße und konstruktive Randbedingungen

Die bisherige 16-Kammer-Mechanik und das abwechselnde Fahren von 12/13 Vollschritten sind **verworfen**. Neue Konstruktion mit **20 runden, durchgehenden, zylindrischen Bohrungen**, keine kugelförmigen Mulden. Die feststehende Bodenplatte besitzt eine eigene Ausfallöffnung. Die vorhandene `rotating_plate.stl` ist lediglich Referenz für Motoraufnahme, Befestigung und Bauprinzip; **die ursprüngliche Kammerteilung nicht übernehmen**.

| Parameter | Entwurfswert |
|---|---|
| Standardmotor | NEMA17, 200 Vollschritte/Umdrehung, 1,8°/Vollschritt; Typenschild prüfen |
| Kammern | 20, gleichmäßig 18° voneinander entfernt |
| Kammerform | 20 × Ø 8,0 mm, zylindrische Durchgangsbohrungen |
| Feststehende Ausfallöffnung | zunächst kreisrund Ø 10,5 mm |
| Außenrand zwischen Kammeraußenkante und Scheibenrand | mindestens 4 mm |
| Lochkreis | **empfohlen Ø 144 mm** bei Ø 160 mm Scheibe |
| Scheibenaußendurchmesser | **empfohlen Ø 160 mm**; Ø 150 mm nur als knappe rechnerische Variante, nicht unbesehen freigeben |
| Teilung der Motorbewegung | exakt **10 Vollschritte = 18° je Kammer** |
| Mikroschritte | z. B. 1/16 während der Fahrt, Endpositionen auf Vollschrittraster |
| Parkposition | Ausfallöffnung zwischen zwei Kammern vollständig abgedeckt |

**Warum 160 mm statt des früher genannten 150-mm-Entwurfs?** Die alte Rechnung ergab bei Ø 150 mm, Ø 134 mm Lochkreis und ±0,9° Parkwinkelfehler nur rund **0,22 mm geometrischen Mindestabstand** zwischen Kammer und Ausfallöffnung. Das ist ohne weitere Druck-/Montagetoleranzen knapp. Bei Ø 160 mm und Ø 144 mm Lochkreis beträgt der rechnerische Mindestabstand rund **0,92 mm**. Diese Reserve muss mit tatsächlicher Druckqualität, Wellen-/Nabenspiel und mechanischen Toleranzen abgeglichen werden. Wenn das Gehäuse Ø 160 mm nicht zulässt, CAD-Varianten und Alternativen vergleichen; **nicht** stillschweigend die Sicherheitsreserve reduzieren.

### Winkelabweichung, D-Welle und Öffnungsüberdeckung

- Die **Abflachung der NEMA17-Welle (D-Cut)** ist nicht als herstellerübergreifend definierter Bezug zur elektrischen Vollschrittphase anzunehmen. Ein austauschbarer Motor oder ein Thingiverse-Nachbau darf keine feste D-Cut-zu-Vollschritt-Winkelbeziehung voraussetzen.
- Die elektrischen Vollschritt-Rastlagen liegen 1,8° auseinander. Zur **nächstgelegenen** Vollschritt-Rastlage beträgt der theoretische maximale Winkelabstand **±0,9°**. Dies gilt nur, wenn die Inbetriebnahme/Steuerung tatsächlich eine passende Vollschrittphase wählt; bei beliebigem Startschritt ohne Referenz ist die Ausrichtung **nicht automatisch garantiert**. Codex muss eine nachvollziehbare Erstinbetriebnahme-/Phaseneinstellroutine spezifizieren und ihre Grenzen ohne Positionssensor dokumentieren.
- Für den Ø 144-mm-Lochkreis (Radius 72 mm) entspricht ±0,9° einem Mittelpunktversatz von `2 × 72 × sin(0,45°) ≈ 1,13 mm`.
- Eine 8-mm-Kammer wird bei maximal ±0,9° Abweichung von einer kreisrunden Ø-10,5-mm-Ausfallöffnung geometrisch vollständig umfasst: Mindestdurchmesser `8 + 2 × 1,13 ≈ 10,26 mm`. Die verbleibende nominelle radiale Reserve beträgt damit nur rund **0,12 mm**; Druck- und Montagetoleranzen können sie aufbrauchen. **Ø 10,5 mm ist daher ein Prüfmaß, keine garantierte funktionssichere Serienfreigabe.** Eine größere oder entlang der Bewegungsrichtung angepasste Ausfallöffnung darf nur gewählt werden, wenn auch die Park-Abdeckung erneut nachgewiesen wird.
- In der Parkposition liegt die Ausfallöffnung geometrisch **9° zwischen zwei Kammern**. Im ungünstigsten Fall mit ±0,9° verbleiben **8,1°** zum nächstgelegenen Kammermittelpunkt. Bei Radius 72 mm beträgt dessen Sehnenabstand `2 × 72 × sin(8,1°/2) ≈ 10,17 mm`; Summe der Lochradien `4 + 5,25 = 9,25 mm`; nomineller Abstand **≈ 0,92 mm**.
- Bei Ø 160 mm / Lochkreis Ø 144 mm beträgt der Abstand benachbarter Kammermittelpunkte `144 × sin(9°) ≈ 22,53 mm`; die reine Stegbreite zwischen Ø-8-mm-Kammern beträgt **≈ 14,53 mm**.
- **Wichtige konstruktive Prüfung:** Die obige Überdeckungsrechnung setzt ideale kreisförmige Öffnungen, einen gemeinsamen Lochkreis, starre Bauteile und die definierte Parkphase voraus. Der vollständige 360°-Bewegungsablauf muss in CAD auf Überschneidungen und unbeabsichtigtes Vorab-Ausschütten geprüft werden. Der Motor wird zwischen Parkpositionen jeweils **10 Vollschritte** weitergefahren; eine Fütterung umfasst das Vorbeiführen genau einer Kammer an der Ausfallöffnung.
- **Ohne Referenzsensor** kann die Firmware nach Reset oder Motorwechsel die absolute Phasenlage nicht beweisen. Keine automatische Kalibrierung behaupten. Eine reproduzierbare Bedienprozedur für manuelle Ausrichtung/Prüfung und für Motorwechsel entwickeln. Bei abgeschaltetem Treiber kann der Rotor nachgeben; das tatsächliche Rast-/Spielverhalten testen.
- CAD-Modell der neuen Scheibe **und** Bodenplatte parametrisch erstellen (z. B. OpenSCAD oder FreeCAD, nach Projektumgebung); mindestens `chamber_count`, `chamber_diameter`, `pitch_circle_diameter`, `plate_diameter`, `outlet_diameter`, `plate_thickness` als Parameter. Motoraufnahme anhand des realen LILYGO-/NEMA17-Aufbaus prüfen. Keine unbestätigten Passungen übernehmen.

### Bewegungs- und Positionsdefinition

- `next_slot` bezeichnet die nächste auszugebende Kammer **1–20**.
- Ausgangspunkt: Parkposition **vor** Kammer 1, Ausfallöffnung vollständig geschlossen. Eine Fahrt um **10 Vollschritte** passiert Kammer 1 und endet an der nächsten geschlossenen Parkposition vor Kammer 2.
- Nach 20 Fütterungsfahrten sind **200 Vollschritte = genau eine Motorumdrehung** zurückgelegt. **Kein alternierendes 12/13-Schritt-Schema** und kein Rundungsfehler der Kammerteilung.
- Der generische Stepper-Treiber kennt nur Bewegungseinheiten; die Futterautomatenlogik gibt 10 Vollschritte je Fütterung vor. Mikroschritte dienen der sanften Fahrt, nicht der Veränderung des geometrischen Teilungsrasters.

### Zustandsmaschine

Persistente Werte: `next_slot` (1–20), `empty` (bool), `refill_mode` (bool), Phasen-/Bewegungszähler sowie Fehler-/Positionsunsicherheitsstatus. **Nicht bei jedem STEP-Impuls Flash beschreiben.** Konsistentes, verschleißarmes Persistenzkonzept entwickeln.

**Automatische Fütterung (`Feed`):**
1. Wenn `empty`, `refill_mode`, `busy` oder Positionsstatus unsicher: **keine Bewegung**; nachvollziehbaren Status zurückgeben.
2. Genau einen Kammerabstand fahren; Erfolg erst nach bestätigtem Abschluss der Bewegung melden.
3. War `next_slot` = 1..19, danach auf nächsten Slot hochzählen.
4. War `next_slot` = 20, danach Parkposition vor Slot 1 erreichen und `empty = true` setzen. **Nicht automatisch wieder freigeben.**
5. Nach Zustandswechsel MQTT-Status veröffentlichen.

**Nachfüllen:**
- Der Bediener öffnet den Automaten und füllt die Kammern. Über die konfigurierte **Hardwaretaste** und eine gleichwertige Schaltfläche **„Nachfüllen / Weiter“** kann die Scheibe kontrolliert schrittweise weitergedreht werden, damit die Kammern zugänglich werden.
- Nachfüllen ist ein **bewusster separater Modus**, nicht dasselbe wie `Feed`. Normale automatische MQTT-Fütterungen bleiben dabei gesperrt.
- Der Nachfüllmodus muss **auch ohne Internet/MQTT** bedienbar sein.
- Beim Durchschalten der Kammern darf **nicht versehentlich Futter in den Auswurf fallen**: mechanische Befüllsituation vor der endgültigen Automatisierung prüfen; ggf. Auswurf während Nachfüllens abdecken/Behälter abnehmen. Diesen Punkt nicht softwareseitig als gelöst behaupten.
- Nach dem vollständigen Nachfüllzyklus und Rückkehr zur Parkposition vor Kammer 1 `next_slot=1`, `empty=false`, `refill_mode=false` setzen. **Nur ein bewusster Bedienablauf darf den Leerstatus löschen**; nicht ein beliebiger MQTT-Feed-Befehl. Die konkrete Bediensequenz (Eintritt in Nachfüllmodus, Schrittfolge, Bestätigung) als klar dokumentierte, sichere Zustandsmaschine implementieren.
- Die Position ohne Encoder ist **nicht absolut bekannt**: Nach Stromausfall mitten in der Bewegung `position_uncertain=true` setzen und eine manuelle Prüfung/Referenzierung verlangen; keine unbegründete automatische Wiederaufnahme.

### Zeitsteuerung

- Lokale, konfigurierbare Fütterungszeiten oder Intervalle über Tasmota-Timer/Berry; **keine zwingende Abhängigkeit von ioBroker oder MQTT**.
- Alternativ kann ioBroker `Feed` über MQTT auslösen. In beiden Fällen prüft dieselbe zentrale Zustandsmaschine die Sperren.
- Keine doppelte Fütterung bei Neustart, NTP-Zeitsprung, MQTT-Wiederverbindung oder wiederholtem Befehl; Zeitgültigkeit nach Neustart berücksichtigen.

## 7. MQTT, Weboberfläche, Tasten und OLED

**MQTT:** Tasmota-übliches Topic-Schema nutzen. Beispiel (Namen vor Implementierung auf Kollisionen prüfen):

```text
cmnd/fischfutter/Feed       1
cmnd/fischfutter/FeedStatus
stat/fischfutter/RESULT     {"Feeder":{"NextSlot":3,"Empty":false,"RefillMode":false,"Busy":false,"PositionUncertain":false}}
```

- Status nach jeder Zustandsänderung und bei Bedarf periodisch publizieren; nach MQTT-Reconnect aktuellen Zustand erneut senden.
- Dokumentieren, welche Nachrichten retained sind; **Bewegungsbefehle nicht retained** verwenden, damit Reconnect keinen alten Fütterungsbefehl erneut ausführt.
- Weboberfläche: „Jetzt füttern“, „Nachfüllen / Weiter“, Status **nächste Kammer 1–20**, „Leer“, „Nachfüllmodus“, „Motor beschäftigt“, Fehlerstatus sowie Stepper-Konfiguration.
- OLED: kompakt nächste Kammer (`Slot 03/20`), `LEER`/`BEREIT`, WLAN/MQTT-Status und Fehler; Displaymodell und verfügbare Ressourcen prüfen.
- Tasten: vorhandene BOOT-/FLASH-Taste nicht ohne Prüfung für reguläre Bedienung umwidmen; nur nach belegter GPIO- und Bootprüfung eine geeignete Taste zuordnen. Entprellung, Langdruck und Schutz vor versehentlichen Doppelbetätigungen.

## 8. Zusätzliche Sensoren und GPIOs

- Tasmota-GPIO-/Taster-Grundfunktionen behalten.
- DS18B20 als optionale Wassertemperaturmessung vorsehen; ggf. ausgewählte weitere Temperatur-/I²C-Sensoren.
- Prüfen, welche Erweiterungsanschlüsse **physisch zugänglich** und nicht bereits durch Motor, Display, Tasten oder Bootfunktion belegt sind. Keine unbelegte Aussage, dass GPIO25/32/33 frei herausgeführt sind.
- Sensorwerte nach Tasmota-Standard über MQTT veröffentlichen.

## 9. Implementierungsreihenfolge (kleine, überprüfbare Schritte)

1. **Audit:** Quellen, Pinbelegung, vorhandene Tasmota-Stepper-API, Abhängigkeiten und Entscheidung dokumentieren.
2. **Basisbuild:** schlanke Tasmota-Firmware ohne eigenen Stepper-Code erfolgreich kompilieren.
3. **Stepper-Prototyp:** vorhandenen Stepper-Treiber isoliert prüfen; ggf. TMCStepper-UART ergänzen; Testbefehle und Busy-/Fehlerstatus implementieren.
4. **Stepper-Webkonfiguration:** Einstellungen persistent und validiert, Anzeige und Diagnose.
5. **CAD-/Mechanikprüfung und Futterautomaten-Zustandsmaschine:** 20-Kammer-Geometrie einschließlich Park- und Ausfallüberdeckung rechnerisch/CAD-seitig prüfen; Zustandsmaschine ohne Hardware mit simuliertem Stepper und automatisierten Tests.
6. **MQTT/Web/Tasten/OLED:** zentrale Zustandsmaschine aus allen Bedienwegen aufrufen; lokale Zeitsteuerung ergänzen.
7. **Hardwaretests nach Lieferung:** GPIO, Spannungen, UART, Drehrichtung, Motorstrom, Mikroschrittbetrieb, Endpositionen, D-Wellen-Phasenlage bei mehreren Motoren, Rastmoment, mechanische Auswurf- und Nachfüllfunktion sowie 3D-Druck-Toleranzen.
8. **Release:** reproduzierbarer Build, Firmwaredatei, Versionsinfo, Installations- und Recovery-Anleitung.

## 10. Verbindliche Tests / Abnahmekriterien

- Firmware kompiliert reproduzierbar in PlatformIO; Warnungen und Binärgröße dokumentiert.
- WLAN-Konfigurations-AP, Webserver, MQTT, OTA und OLED bleiben funktionsfähig.
- 20 erfolgreiche `Feed`-Bewegungen zu jeweils 10 Vollschritten führen zu exakt einer Umdrehung; nach der 20. Bewegung `empty=true`, keine weitere automatische Bewegung.
- `Feed` bei leer/busy/refill/unsicherer Position wird abgewiesen, ohne den Motor zu bewegen.
- Nachfüllablauf kann über Taste und Weboberfläche durchgeführt werden; Leerstatus wird erst nach bewusst abgeschlossenem Nachfüllen gelöscht.
- Zustand wird nach Neustart korrekt wiederhergestellt; Reset während Bewegung führt zu **Positionsunsicherheit statt stillschweigendem Weiterbetrieb**.
- MQTT-Status liefert mindestens `NextSlot`, `Empty`, `RefillMode`, `Busy`, `PositionUncertain`; nach Reconnect erneut veröffentlicht.
- Kein alter MQTT-Befehl löst nach Reconnect unerwartet Futter aus.
- Motor wird nach Bewegung entsprechend Konfiguration deaktiviert; reale Parkposition bleibt trotz stromlosem Rotor mechanisch sicher (durch Hardwaretest nachgewiesen, nicht nur angenommen).
- CAD-Nachweis für Ø 160 mm Scheibe, Ø 144 mm Lochkreis, 20 × Ø 8 mm Kammern und Ø 10,5 mm Ausfallöffnung: ±0,9° Phasenabweichung in Ausgabe- und Parkstellung; Toleranzanalyse und dokumentierte Freigabe/Anpassung.
- Nach Motorwechsel ist keine feste Beziehung zwischen D-Wellen-Abflachung und elektrischer Vollschrittphase vorausgesetzt; manuelle Einricht-/Prüfprozedur vorhanden.
- Fehlerbehandlung bei UART-Ausfall, blockiertem Motor (soweit ohne Sensor detektierbar), ungültigen Parametern und nicht synchronisierter Uhrzeit.
- Keine Behauptung über erfolgreiche Motorbewegung allein anhand ausgegebener STEP-Impulse: **ohne Encoder gibt es keine echte Positionsrückmeldung**.

## 11. Erwartete Codex-Artefakte

- Änderungen im Projekt mit möglichst wenig Upstream-Diff.
- `docs/hardware-and-upstream-audit.md` (Quellen und offene Punkte).
- `AI_DISCLOSURE.md`, README-Hinweis zur KI-Unterstützung sowie Dokumentation des Forks, der Remotes und der Upstream-Version.
- `docs/architecture.md` (Treiber, Zustandsmaschine, Ereignisfluss).
- `docs/mqtt-api.md` (Topics, Payloads, Fehlerantworten und Beispiele für ioBroker).
- `docs/commissioning.md` (Flashen, Boardtest, Kalibrierung, Strommessung, mechanischer Test, Wiederherstellung).
- Parametrische CAD-Dateien für Drehscheibe und feststehende Bodenplatte (soweit innerhalb des Projektauftrags umsetzbar) sowie geometrische Berechnung/Toleranzprotokoll.
- Tests für Schrittberechnung (20 × 10 = 200), Slotwechsel, Leerstatus, Nachfüllmodus, Persistenz und Reset während Bewegung.
- Eine kurze Abschlusszusammenfassung: **implementiert / kompiliert / getestet / auf Hardware noch offen**; keine nicht durchgeführten Hardwaretests als erfolgreich ausgeben.

## 12. Arbeitsweise für Codex

- Zuerst Repository inspizieren und **einen konkreten Umsetzungsplan mit Fundstellen** liefern; anschließend iterativ implementieren.
- Vor größeren Änderungen bestehende Tasmota-APIs und Build-Schalter prüfen; möglichst wiederverwendbare Module statt Core-Hacks.
- Keine erfundenen Bibliotheksfunktionen oder GPIO-Zuweisungen. Unsicherheiten transparent dokumentieren.
- Nach jedem Implementierungsschritt Build und verfügbare Tests ausführen, Ergebnisse und Fehler mitteilen.
- Änderungen so gestalten, dass spätere Tasmota-Updates durch Rebase/Cherry-Pick möglichst einfach bleiben.

**Beachte: Die 20-Kammer-Neukonstruktion ersetzt alle früheren 16-Kammer-Annahmen. Prüfe jede verbleibende Referenz auf 16 Kammern bzw. 12/13 Schritte und korrigiere sie.**

**Beginne mit dem Fork-/Git-Setup und der KI-Kennzeichnung; danach Phase 1 (Audit) und Phase 2 (Basisbuild). Implementiere Motoransteuerung erst, wenn die Board-Pins und die vorhandene Tasmota-Stepper-API geprüft sind.**
