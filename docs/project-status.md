# Projektstand: LILYGO T-Motor / Fischfutterautomat

Stand: 17.12.2026 (Europe/Berlin).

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

Der Benutzer hat die Fork-URL angegeben. Die öffentliche GitHub-API bestätigt
`fork=true` und `parent.full_name=arendst/Tasmota`; `git ls-remote` bestätigt
Lesezugriff. Authentifizierter Schreibzugriff wurde nicht geprüft. Es wurde
nichts gepusht und kein Remote-Branch verändert.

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
- Erhalt der beiden vorhandenen Dateien per SHA-256 überprüft.
- `git diff --cached --check` meldet ausschließlich die bereits vorhandenen
  doppelten Leerzeichen für Markdown-Zeilenumbrüche in der unverändert
  übernommenen Handlungsanweisung (Zeilen 3 und 26). Die neu verfassten
  Dokumente und der README-Zusatz bestehen die Prüfung ohne Meldung.
- Keine Firmware kompiliert, geflasht oder auf Hardware getestet.
- `pio`, `platformio` und `gh` wurden im Shell-Pfad nicht gefunden. Das beweist
  nicht, dass keine isolierte PlatformIO-Installation einer Editor-Erweiterung existiert.
- Öffentlicher HTTPS-Lesezugriff funktioniert ohne Anmeldung. Ein späterer Push
  benötigt GitHub-Authentifizierung; diese ist für die lokale Einrichtung unnötig.
- Phase 1 ist noch offen: insbesondere Schaltplan, reale Boardrevision und
  Hardwareabgleich. Phase 2 (Basisbuild) wurde noch nicht begonnen.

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

Vor einem später gewünschten Push kann die GitHub-CLI installiert und mit
`gh auth login --hostname github.com --git-protocol https --web` angemeldet
werden. Anschließend `gh auth setup-git` und `gh auth status` verwenden.
Alternativ einen bereits eingerichteten Git-Credential-Manager verwenden.
Keine Tokens in Remote-URLs oder Projektdateien schreiben.

## Nächste Schritte

1. Hersteller-Schaltplan auswerten; Boardrevision, Versorgung, GPIOs, UART,
   OLED, BOOT-Taste und Erweiterungsanschlüsse abgleichen. Unsicherheiten im
   Audit explizit offenhalten, bis die tatsächliche Hardware geprüft wurde.
2. Audit und Integrationsentscheidung abschließen. TMCStepper und eine
   nicht blockierende STEP-Erzeugung gegen die Release-Toolchain prüfen.
3. PlatformIO verfügbar machen und einen minimalen ESP32-Basisbuild mit den
   benötigten Tasmota-Funktionen erstellen; Flashlayout, OTA und Größe prüfen.
4. Erst danach das separate generische Stepper-Modul schrittweise entwickeln.
   Futterlogik und 20-Kammer-CAD folgen getrennt gemäß Handlungsanweisung.

Vor einer Veröffentlichung die aktuellen Upstream-Regeln erneut prüfen.
`CONTRIBUTING.md` der Ausgangsversion wurde gelesen; es ersetzt diese spätere
Prüfung nicht. Lizenz und Copyright-Vermerke wurden nicht verändert.

## Fortschritt nach GitHub-Einrichtung

SSH-Authentifizierung als `baer128` und lesender Zugriff auf beide Remotes sind
bestätigt. GitLens und GitHub Pull Requests sind aktiviert; die Browser-Anmeldung
in VS Codium ist erfolgt. Kein Push. Die oben beschriebenen anfänglichen
Authentifizierungs-/Werkzeugbeschränkungen sind historische Einrichtungsschritte.

Der dokumentenbasierte Schaltplanabgleich ist durchgeführt (siehe Audit).
Motorstrom-Sense-Widerstand und Boot-Enable-Verhalten benötigen reale Prüfung.
Der vorhandene PlatformIO-Starter unter `~/.platformio/penv/bin/pio` scheitert
mit `ModuleNotFoundError: platformio`. Eine getrennte Python-Umgebung unter
`~/.local/share/tasmota-build-venv` enthält PlatformIO Core 6.1.19.
