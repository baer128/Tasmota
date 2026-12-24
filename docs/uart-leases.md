# Gemeinsame UART-Reservierung

Stand: 24.12.2026. Kleine notwendige Erweiterung der bestehenden
`lib/default/TasmotaSerial-3.7.0` für das T-Motor-Hardware-Backend.

`TasmotaSerial::claimExternalUart(port)` reserviert nur UARTs oberhalb UART0.
Eine gemeinsame, durch ESP32-portMUX geschützte Registry wird sowohl von
TasmotaSerial selbst als auch vom externen IDF-Backend benutzt. Bereits durch
andere IDF-Nutzer installierte UART-Treiber werden berücksichtigt. Die neue
portable `TasmotaUartRegistry` unterscheidet normale und externe Besitzer;
eine falsche Freigabeart kann deren Reservierung nicht entfernen.

`releaseExternalUart(port)` darf erst nach erfolgreichem Löschen des eigenen
IDF-Treibers erfolgen. Es lehnt noch installierte Treiber ab. Der Aufrufer darf
nur selbst erfolgreich installierte Treiber löschen. Bei einem konkurrierenden
IDF-Nutzer darf ein Installationsfehler nicht dessen Treiber entfernen; eine
nicht sicher freizugebende Reservierung bleibt bis zur Bereinigung/Neustart
belegt und führt zu einem sichtbaren Fehler.

Der bisherige unsigned Rückwärtszähler in `freeUart()` konnte bei vollständiger
Belegung unterlaufen. Die neue begrenzte Suche liefert dann -1/false.
Die bestehende Tasmota-Logik zur normalen Konsolenverwendung bleibt verfügbar;
das T-Motor-Backend kann UART0 ausdrücklich nicht reservieren.

Dies ist eine Änderung einer vorhandenen Hilfsbibliothek, kein unveränderter
Upstream-Stand. Originale Gerätetreiber und Tasmota-Kern bleiben unangetastet.
Die Bibliotheksänderung muss bei Updates separat geprüft werden. Der neue
Besitzmechanismus ersetzt keine allgemeine GPIO-Verwaltung und schützt nicht
vor fremdem Code, der ohne Reservierung direkt einen fremden UART umkonfiguriert.

Hosttest: `tests/stepper/test_uart_registry.cpp` prüft Auswahl, vollständige
Belegung, bereits installierte Ports, Besitzart, Freigabe und UART0-Sperre.
Er ist über `tools/test-stepper.sh` erreichbar. Der Test kann auch separat mit
C++11, `-Wall -Wextra -Werror -pedantic` und UBSan gebaut werden. Mutex-/ISR-
Laufzeitverhalten und bestehende serielle Geräte benötigen weiterhin Tests auf
Hardware; Hosttests sind kein Nachweis dafür.
