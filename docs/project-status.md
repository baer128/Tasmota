# Projektstand: LILYGO T-Motor / Fischfutterautomat

Stand: 26.12.2026 (Europe/Berlin).

Aktueller Fehlerfix: [StepperEnable bleibt im Stillstand über Speicher-Hooks aktiv](tmc2209-enable-fix.md).
Enable antwortet mit State/Enabled; Status enthält DisableReason.

## Aktuell: universeller optionaler TMC2209-Treiber

`USE_TMC2209` nutzt normale Tasmota-GPIO-Rollen, konfigurierbares persistentes
R_SENSE, Reverse, Stromgrenze, native Webkonfiguration und eindeutige asynchrone
Auftragsmeldungen für MQTT/Rules/Berry. [Bedienung und Migration](tmc2209.md),
[Audit](tmc2209-development.md), [Testergebnisse](tmc2209-results.json).
Alte GPIO-Einstellung `None` muss vor Betrieb bei abgeschalteter Motorversorgung
migriert werden. OLED SSD1306 64×32 / uDisplay 17 ist jetzt benutzerseitig bestätigt
und unverändert. Neue universelle Funktionen sind noch nicht am Board abgenommen.

## Historisch: explizite Motorsteuerung

Auf ausdrücklichen Benutzerauftrag ersetzt der bewegungsfähige Build die
permanente Bewegungssperre. [Befehle, Grenzen und Ersttest](tmotor-motion.md)
dokumentieren relative Mikroschrittbewegungen (STEP-Pulse), asynchrones RMT, explizites Enable,
Strom-/Chopperkonfiguration und Fehlerbehandlung. Adresse 3, SpreadCycle,
200/85 mA, 1/16, 100 Mikroschritte/s und 200 Mikroschritte/s² sind die Defaults.
Boot und Bewegungsende bleiben deaktiviert; keine automatische Tasten-/OLED-
oder Futterautomatenanbindung. Die Stromumrechnung verwendet den konfigurierten Rsense-Wert.

Benutzerseitig sind UART, Registerkommunikation und SpreadCycle bestätigt.
Die neue Bewegungssteuerung wurde lokal simuliert und gebaut, noch nicht real
auf dem Board geprüft. [Build-/Testnachweis](tmotor-pulse-units-results.json).
Keine Hardwarezugriffe, kein Flashen, keine Änderung an Partitionen/Safeboot,
kein Push. Die folgenden Diagnose-Nachträge sind **historische Projektstände**;
ihre globale HardwareLocked-Aussage gilt nicht mehr für den neuen Betriebsmodus.

## Historisch: Vorbereitung der ersten Hardwarediagnose

**OLED-Nachtrag:** I²C SCL21/SDA22 und 0x3C auf Bus 1 sind benutzerseitig
bestätigt. Der entfernte Displaytreiber Modell 2 wird durch den vorhandenen
nativen Universal-Treiber Modell 17 abgedeckt. Eine ROM-Beschreibung für
SSD1306 64×32_1F ist jetzt eingebunden; Aktivierung über Option A3 und
[Konsolentest](tmotor-oled.md). TMC2209-Code unverändert, Anzeige noch ungeprüft.

**Aktueller Nachtrag:** Der Benutzer bestätigt inzwischen erfolgreiche UART-/
Registerdiagnose an Adresse 3, IFCNT=4 und RMT-Allokation. Der verbliebene
StealthChopRange-Befund wurde [anhand des Datenblatts geprüft](tmotor-current-policy.md).
Die deaktivierte Diagnose wählt jetzt explizit SpreadCycle mit unveränderten
Stromwerten und berücksichtigt den SPREAD-Pin. HardwareLocked bleibt aktiv;
der neue Modus ist noch nicht auf Hardware geprüft. Kein Motorstromnachweis.

**Nachtrag nach Benutzer-Hardwaretest:** Der korrigierte Build bootet laut
Benutzer auf dem ESP32-PICO-D4; WLAN und Web funktionieren. Die Diagnose an
Adresse 0 erreicht die IOIN-Prüfung, scheitert dort aber mit der bisherigen
Sammelmeldung DriverUnavailable. UART-Kommunikation ist noch nicht bestätigt;
OFF/OFF ist ohne Pegelmessung kein Nachweis für Adresse 0. Der
[Initialisierungsaudit und die erweiterten Diagnosedaten](tmotor-uart-investigation.md)
trennen jetzt Transportfehler von gültigen, aber unpassenden IOIN-Antworten.
Der folgende Absatz beschreibt die davor liegende Vorbereitung.

Der Benutzer meldet ESP32-PICO-D4 und 4 MB Flash; das Backup der Originalfirmware
ist noch nicht als abgeschlossen bestätigt. Keine eigenen Hardwarezugriffe.
[Bedienablauf und Abbruchkriterien](commissioning.md) für den ersten Test mit
spannungslos abgetrenntem Motor sind vorbereitet. GPIO2/ENN bleibt während
Boot/Reset eine offene elektrische Abnahme; HardwareLocked ist keine
Boot-Stromsperre. DIP-Adresse muss aus den realen MS1/MS2-Pegeln bestimmt werden.

Ein belegter Fehler wurde korrigiert: EN wird jetzt als Eingang/Ausgang statt
reinem Ausgang konfiguriert, damit ESP-IDF den tatsächlichen HIGH-Pegel lesen
kann. Der realistischere Host-Fake reproduzierte vorher den Abbruch; alle fünf
Tests bestehen nach der Korrektur. Release-Build `tasmota32-tmotor-hwtest` und
Offline-Factory-Prüfung bestanden; [neuer Nachweis](tmotor-preflight-results.json).
Keine Änderung an Bewegungs-/Stromfreigabe, Parametern, Partitionen oder Safeboot.
Kein Flashen, kein Push und weiterhin keine reale UART-/Motorabnahme.

## Repository und Ausgangsbasis

| Eintrag | Wert |
| --- | --- |
| Fork / `origin` | git@github.com:baer128/Tasmota.git |
| Upstream / `upstream` | git@github.com:arendst/Tasmota.git |
| Ausgangsrelease | `v16.1.0` |
| Release-Commit | `49905cfbc4cc3a364041187801b81fe2a50e0ab0` |
| Entwicklungsbranch | `feature/tmc2209-fish-feeder` |
| Lokaler Basisbranch | `main`, auf dem unveränderten Release-Commit |
| Remote-Standardbranch des Forks | `development`; nicht verändert |

Der Benutzer hat die Fork-URL angegeben; GitHub bestätigt die Fork-Zuordnung.
SSH-Authentifizierung als `baer128` und lesender Zugriff auf beide Repositories
sind erfolgreich geprüft. GitLens und GitHub Pull Requests sind aktiviert,
die Browser-Anmeldung in VS Codium ist erfolgt. Kein Push; Schreibrechte wurden
nicht durch einen Push getestet. Kein Remote-Branch wurde verändert.

`git ls-remote upstream refs/tags/v16.1.0` und der lokal geladene Tag ergeben
denselben oben genannten Commit. Die Release-API meldet `draft=false` und
`prerelease=false`. Die Prüfung bestätigt die Zuordnung zum offiziellen Remote,
keine kryptographische Signatur. Der aktuelle Fork-HEAD wurde nicht als Basis
übernommen: Ausschließlich der freigegebene Release-Tag bestimmt die Basis.

Der erste Fetch erfolgte mit `--depth=1`. Die lokale Historie ist deshalb flach;
der Basisbranch besitzt noch keinen Remote-Tracking-Branch. Vor historischen
Vergleichen oder Rebase-Arbeiten die Historie ergänzen:

```sh
git fetch --unshallow upstream
git fetch origin
```

## Erhaltene Dateien

Die bestehenden Dateien wurden weder überschrieben noch inhaltlich verändert:

| Datei | SHA-256 vor und nach Checkout |
| --- | --- |
| `Codex_Handlungsanweisung_Tasmota_Fischfutterautomat.md` | `058f6e680b7a829608c488779f47eb6c60ee596de640a5dde01690c76b489906` |
| `.vscode/extensions.json` | `cdfa302bad7cd93e2e1a5abae2e499ed6997b4c6a15c04ccdd451282e5276956` |

Upstream ignoriert `.vscode` in `.gitignore`. Die vorhandene `extensions.json`
wird deshalb gezielt mit `git add -f .vscode/extensions.json` aufgenommen;
die allgemeine Ignore-Regel bleibt unverändert. Upstreams `.vscode/settings.json`
bleibt ebenfalls erhalten.

## Änderungen dieses Einrichtungsschritts

- Lokales Repository, beide Remotes und die lokalen Branches eingerichtet.
- Bestehende Handlungsanweisung und Editor-Empfehlungen zur Versionierung aufgenommen.
- `AI_DISCLOSURE.md` ergänzt und README um Fork-/KI-Hinweis und Projektlinks erweitert.
- Dieses Statusdokument und den vorläufigen Hardware-/Upstream-Audit angelegt.
- Keine originalen Tasmota-Treiber, Bibliotheken oder Build-Konfigurationen geändert.

Git-Autorenname und E-Mail waren bei Einrichtung nicht konfiguriert. Der Benutzer
hat anschließend `baer128` und `58108963+baer128@users.noreply.github.com`
ausdrücklich für dieses Repository vorgegeben und den ersten lokalen Commit
autorisiert. Die Identität wird ausschließlich lokal gesetzt. Der Commit-Stand
ist mit `git log -1` und `git status` sichtbar. Ein Push ist nicht autorisiert.

## Prüfstand und Voraussetzungen

- Release-Commit, Fork-Zuordnung, Remotes und Branch-Basis überprüft.
- Originale Handlungsanweisung und Editor-Empfehlungen per SHA-256 erhalten.
- Der Dokumentationscommit enthält zwei bereits vorhandene Markdown-Zeilenumbrüche
  mit doppelten Leerzeichen in der Handlungsanweisung (Zeilen 3 und 26).
- Dokumentenbasierter Schaltplanabgleich erledigt; reales Board, Motor und
  Display noch nicht geprüft. Keine Hardwarefreigabe.
- Phase 2: eigener Release- und Debug-Basisbuild erfolgreich kompiliert.
  Ergebnis und Werkzeugversionen stehen in [build.md](build.md).
- Phase 3 begonnen: isolierte TMCStepper-/FastAccelStepper-API-Probe kompiliert
  und gelinkt; inzwischen Adapterkern und gesperrte Diagnose hostgetestet.
  Jetzt echtes UART-/Register-/RMT-Diagnosebackend im separaten Hardwaretest-Build.
  Motorstrom und Bewegung bleiben gesperrt. Keine Firmware geflasht, keine Hardwaretests.
- Der zuvor vorhandene PIO-Starter war defekt. Eine getrennte CLI-Umgebung steht
  unter `~/.local/share/tasmota-build-venv`; die Plattform erfordert Core 6.2.0.

Für die Einrichtung verwendete lokale Autorenidentität und Commit-Prüfung:

```sh
git config --local user.name "baer128"
git config --local user.email "58108963+baer128@users.noreply.github.com"
git status --short
git remote -v
git diff --cached --check -- README.md AI_DISCLOSURE.md docs .vscode/extensions.json
git diff --cached --stat
git commit -m "docs: initialize T-Motor fish feeder project audit"
```

GitHub ist bereits per SSH und in VS Codium angemeldet. Für einen später
freigegebenen Push ist keine zusätzliche GitHub-CLI-Anmeldung nötig.
Keine Tokens in Remote-URLs oder Projektdateien schreiben.

## Nächste Schritte

1. Build-Ergebnisse liegen vor; vor einem Release Safeboot reproduzierbar festlegen
   und die Laufzeitfunktionen auf realer Hardware prüfen.
2. Das implementierte Diagnosebackend am freigegebenen Board prüfen. Den bei
   200 mA festgestellten StealthChop-Strombereich vor jeder Motorfreigabe klären.
3. Hardwarepunkte aus dem Audit abarbeiten; bis dahin keine Motorfreigabe.
4. Generischen Stepper und unabhängige Futterzustandsmaschine gemäß Architektur
   in kleinen, getesteten Schritten entwickeln; 20-Kammer-CAD getrennt prüfen.

Vor Veröffentlichung aktuelle Upstream-Regeln erneut prüfen. Lizenz und
Copyright-Vermerke bleiben unverändert. Kein Push ohne Benutzerfreigabe.

## Lokaler Entwicklungsstand nach dem Basisbuild

Schaltplanabgleich: Commit `d5b3a0e`. Danach eigene Build-Overrides, getrennte
CLI-/Core-Umgebung, zentrale Sense-Konstante 0,12 Ohm und Architektur ergänzt.
Release und Debug sind erfolgreich; genaue Zahlen und Artefaktprüfsummen siehe
[build.md](build.md) und [build-results.json](build-results.json).
Der anschließend durchgeführte TMCStepper-/FastAccelStepper-Kompatibilitätstest
ist in [stepper-compatibility.md](stepper-compatibility.md) dokumentiert.
Kein bedienbarer Motortreiber, kein Motorstrom und keine Flash-Freigabe.

## Ergänzung: Pin-Diagramm und DIP-Schalter

Pin-Diagramm gegen Schaltplan geprüft: UART, interne/externe Motorsignale,
Tasten und MT6816 stimmen überein. OLED ist zwischen den Herstellerquellen
vertauscht (Diagramm SDA21/SCL22, Schaltplan/README/Code SDA22/SCL21).
DIP-Pegeltabelle, Microstep-Override via UART, fortbestehende UART-Adresswahl
und Reset-Verhalten sind im Hardware-Audit beschrieben. MT6816 bleibt außerhalb
von Version 1, spätere optionale Integration ist in der Architektur berücksichtigt.
Nur Dokumentation geändert; keine neue Firmware oder GPIO-Konfiguration.

## Phase 3: Adapterkern und gesperrte Diagnose (23.12.2026)

Portabler generischer Steuerungskern mit Ressourcen-/Fehlerverträgen,
Initialisierung, Busy, Stop, Timeout, Positionsunsicherheit und Abschlussereignissen
implementiert. Hosttests prüfen simulierte Fehlerfälle und die neuen Tasmota-
Command-Handler. Das Environment `tasmota32-tmotor-stepper` bietet gesperrte
`StepperStatus`/`StepperMove`/`StepperStop`-Diagnose. Es gibt noch kein reales
Hardware-Backend und keine per Befehl aufhebbare Bewegungssperre.
Details und verbleibende Schritte: [stepper-adapter.md](stepper-adapter.md).
Hosttests mit UBSan sowie finaler Prototyp- und Basisbuild sind erfolgreich;
der Basisbuild enthält die neue Diagnose nicht. Prüfsummen und Größen siehe
[stepper-adapter-results.json](stepper-adapter-results.json).
Phase 3 ist damit fortgeschritten, aber noch nicht abgeschlossen.

## Phase 3: Hardware-Diagnosebackend (24.12.2026)

Eigenes Environment `tasmota32-tmotor-hwtest`: UART26/27 mit 115200 Baud,
gemeinsame UART1/2-Reservierung ohne Konsolenübernahme, TMCStepper-Schreibzugriffe,
echte UART-Register-/IFCNT-Prüfung und geprüfte IDF-RMT-Allokation ohne zusätzliche
Task. FastAccelStepper bleibt nur in der historischen Kompatibilitätsprobe.
Die bestehende TasmotaSerial-Hilfsbibliothek wurde dafür begrenzt geändert;
Original-Gerätetreiber, Kern, Boardprofil, Partitionierung und Safeboot bleiben erhalten.

Die zentralen Testwerte 200/100 mA RMS, 16 Microsteps und 0,12 Ohm ergeben
IRUN=6/IHOLD=2, nominal ca. 198,9/85,2 mA. IRUN=6 liegt unter dem für
StealthChop angegebenen Bereich; keine automatische Erhöhung und keine
Motorfreigabe. Ein eigener expliziter Diagnosetest ist vorbereitet. IHOLD_IRUN
ist hardwareseitig nur schreibbar; IFCNT ist kein direkter Register-Rücklesebeweis.
Details, Voraussetzungen und offene Punkte: [tmotor-hardware-backend.md](tmotor-hardware-backend.md).

Prüfstand dieses Schritts: fünf Host-Testprogramme mit UBSan erfolgreich;
Hardwaretest-Release und Basis-Regressionsbuild erfolgreich. Hardwaretest:
1.409.458 Bytes Flash / 61.580 Bytes statisches RAM. Boardprofil, 4-MB-
Partitionierung und Safeboot unverändert geprüft. Nachweise:
[tmotor-hardware-backend-results.json](tmotor-hardware-backend-results.json).
