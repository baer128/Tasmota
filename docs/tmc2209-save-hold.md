# SettingsSave und HoldAfterMove

Stand: 2026-12-26. Ausgangspunkt `cf6be11`, Branch
`feature/tmc2209-fish-feeder`. Universeller Treiber, keine Futterlogik.

## Befund und Speicherverhalten

Der Benutzer hat UART, Freigabe, STEP/DIR/RMT, Rampen und asynchrone Abschlüsse
am LILYGO T-Motor mit 17HE19-2004S erfolgreich getestet. Die vorher vermutete
STEP-Störung war nicht bestätigt; sehr niedrige Geschwindigkeit und Beschleunigung
erschwerten die Beobachtung. Impulszeiten und Rampenform bleiben unverändert.

`SettingsSave(0)` ruft normalerweise `FUNC_SAVE_SETTINGS` vor der CRC-Prüfung auf.
Der Treiber stoppte dabei bisher jeden aktiven Auftrag, auch ohne tatsächliche
Flashänderung. `FUNC_SAVE_BEFORE_RESTART` ist ebenfalls kein zuverlässiger
Neustartindikator: `SettingsSaveAll()` verwendet ihn auch beim SaveData-Befehl.

Jetzt verschiebt eine kleine, mit `ESP32 && USE_TMC2209` geschützte Integration
am Eingang von `SettingsSave` normale Speichervorgänge während einer Fahrt.
Ein Pending-Bit fasst wiederholte Anforderungen zusammen. Der Treiber-Loop holt
den Save nach Ende/Abbruch nach, vor der Zustellung des Abschlussereignisses.
Das funktioniert auch bei `SaveData 0` nach einem expliziten Speicheraufruf.
Die bestehende CRC-Prüfung entscheidet weiterhin, ob wirklich Flash geschrieben
werden muss. Es gibt keine zusätzlichen periodischen Schreibvorgänge.

Die beiden Speicher-Hooks schalten selbst nicht mehr ab. Tatsächlicher Neustart
(`FUNC_ABOUT_TO_RESTART`), Interrupt-Stopp/OTA und Fehler schalten weiterhin ab.
Erzwungene `SettingsSave(1/2)`-Aufrufe werden nicht verschoben; eine laufende Fahrt
wird vorher mit `DisableReason: ForcedSettingsSave` abgebrochen. Wie bei Stop
bleibt ihre Endposition unbekannt. Das ist keine globale Flash-Sperre: andere
Dateisystem-/Berry-/Upstream-Schreibpfade werden nicht abgefangen. Änderungen der
Motoreinstellungen bleiben während einer Fahrt und bei aktiviertem Motor gesperrt.

Die neuen Funktionen wurden vom Agenten nicht auf Hardware getestet, geflasht
oder veröffentlicht. Hosttests verwenden simulierte UART-/RMT-/GPIO-/Dateisystem-
und HTTP-Schnittstellen. Die Simulation periodischer Saves ist kein vollständiger
Tasmota-Scheduler- oder elektrischer Echtzeittest.
