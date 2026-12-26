# LILYGO T-Motor OLED: nativer Tasmota-Treiber und Konsolentest

> Historischer Entwicklungsstand. Aktuelle GPIO-Zuordnung, Persistenz, Rsense,
> Befehle und Abnahme: [Universeller TMC2209-Treiber](tmc2209.md).
> Die funktionierende OLED-Integration ist inzwischen benutzerseitig bestätigt.

Stand: 25.12.2026. Vom Benutzer am Board bestätigt: GPIO21=SCL,
GPIO22=SDA, I²C-Bus 1 und ACK an 0x3C. Damit ist der zuvor dokumentierte
SDA/SCL-Widerspruch für dieses konkrete Board geklärt. Ein I²C-ACK allein
identifiziert weder Controller noch Auflösung.

## Ursache von DisplayModel 2 → 0

Im vorhandenen Quellstand ist der alte SSD1306-Treiber (Modell 2) entfernt:
`tasmota/include/tasmota_configurations.h` kennzeichnet `USE_DISPLAY_SSD1306`
als REMOVED; ein zugehöriger xdsp_02-Treiber existiert nicht mehr.
`CmndDisplayModel()` übernimmt eine Nummer nur, wenn ein vorhandener Treiber
sie bestätigt; andernfalls stellt es den vorherigen Wert, hier 0, wieder her.
Ein zusätzliches Define für den entfernten Treiber würde nichts aktivieren.

Der passende **native Tasmota-Treiber ist uDisplay, Modell 17**. Er war bereits
mit USE_DISPLAY, USE_UNIVERSAL_DISPLAY und USE_I2C eingebaut, hatte aber noch
keine passende ROM-Displaybeschreibung. Zusätzlich verlangt seine Initialisierung
den virtuellen Marker Option A3. Kein separater Arduino-Displaytreiber und keine
Änderung am Tasmota-Kern erforderlich.

## Controller, Geometrie und neue Konfiguration

Das [fixierte LILYGO-Factory-Beispiel](https://github.com/Xinyuan-LilyGO/T-Motor/blob/a867ce9fb0b56c491e3272ae722d607ec00b9259/examples/factory/factory.ino)
verwendet `U8G2_SSD1306_64X32_1F_F_HW_I2C`: SSD1306, monochrom, 64×32 Pixel.
Die [zugehörige u8g2-Implementierung](https://github.com/olikraus/u8g2/blob/master/csrc/u8x8_d_ssd1306_64x32.c)
belegt die 1F-Panelparameter und 32 Pixel Spaltenversatz.
Dieser Controller-/Paneltyp ist durch Hersteller-Code belegt, die sichtbare
Ausgabe mit unserer Firmware noch nicht durch Hardware bestätigt.

`include/tmotor_display.h` enthält nun DSP_ROM_DESC; eingebunden über den
bestehenden `tasmota/user_config_override.h` in allen T-Motor-Buildvarianten.
Der vorhandene native `xdsp_17_universal.ino` liest diese Beschreibung aus Flash:

- 64×32, 1 Bit pro Pixel, Framebuffer 256 Bytes.
- I2C1, Adresse 0x3C, SCL/SDA aus der vorhandenen Tasmota-GPIO-Konfiguration.
- Kein Reset-GPIO: -1. Keine Umbelegung oder Nutzung von Motorpins.
- Sichtbare Spalten 32…95 im Controller-RAM, Multiplex 0x1F, COM-Konfiguration 0x12.
- Page-Adressmodus 0x02 passend zu Tasmotas `i2c_panel::updateFrame()`.
  Die Beschreibung ist daher keine unveränderte Kopie einer 128×32-Vorlage.
- Ein/Aus, Kontrast und Invertierung sind als native Befehle hinterlegt.

Die vorhandene Modultemplate-/GPIO-Konfiguration wird nicht überschrieben.
Displayaktivierung bleibt ein bewusster Bedienerschritt. Keine Motor-, Encoder-
oder Futterlogik hinzugefügt. TMC2209-Quellcode und Stromparameter bleiben unverändert.

## Einmalige Aktivierung nach einem separat durchgeführten Firmwareupdate

Hier wird nichts geflasht oder auf dem Board ausgeführt. Motor während späterer
Updates/Neustarts abgetrennt lassen; die bekannte Boot-/EN-Grenze bleibt bestehen.

1. Im Tasmota-Webmenü **Konfiguration → Gerät konfigurieren** die bereits
   bestätigten Zuordnungen beibehalten: GPIO21 **I2C SCL**, GPIO22 **I2C SDA**,
   jeweils erster Bus. Keine Vertauschung anhand üblicher ESP32-Standardpins.
2. Einen ansonsten unbenutzten Eintrag, beispielsweise **GPIO5**, auf
   **Option A**, Index **3** (Anzeige „Option A3“) setzen. Dies ist ein rein
   virtueller Marker: `GpioInit()` setzt damit ein Optionsbit und behandelt
   den Pin anschließend als GPIO_NONE. Keine Leitung anschließen. Motorpins
   2/18/23/26/27 unverändert lassen. GPIO5 nicht wählen, falls dort inzwischen
   eine andere benötigte Funktion konfiguriert wurde.
3. Speichern und den dadurch ausgelösten Neustart abwarten. Der Marker bleibt
   gespeichert. `DisplayModel 17` allein initialisiert den Treiber nicht.
4. Falls bereits eine `/display.ini`, ein Script-Deskriptor oder ein als
   Deskriptor verwendeter Rule3-Inhalt vorhanden ist: vor Änderungen sichern
   und prüfen. Diese Quellen haben Vorrang vor DSP_ROM_DESC. Keine Rules oder
   Dateien pauschal löschen. Für den ROM-Test darf kein abweichender Deskriptor
   Vorrang haben; eine zusätzliche Displaydatei ist nicht erforderlich.
5. In der Konsole einzeln abfragen:

   ```text
   DisplayModel
   DisplayWidth
   DisplayHeight
   StepperStatus
   ```

   Erwartet: DisplayModel 17, Breite 64, Höhe 32 sowie weiterhin Stepper State
   Locked / Error HardwareLocked. Modell 17 bestätigt Softwareinitialisierung,
   noch keine sichtbare Darstellung. Nicht erneut Modell 2 einstellen.

Aktivierungsmechanismus: [Tasmota uDisplay-Dokumentation](https://tasmota.github.io/docs/Universal-Display-Driver/),
lokal `xdsp_17_universal.ino` und `support_tasmota.ino` (GPIO_OPTION_A).

## Einfacher Texttest

Diese Befehle einzeln in der Konsole ausführen:

```text
DisplayMode 0
DisplayRotate 0
DisplayDimmer 50
DisplayText [z][O][f0][s1][C1][B0][x0][y0]T-Motor[x0][y12]Test[d]
```

Erwartung auf dem OLED: oben `T-Motor`, darunter `Test`, weiße Schrift auf
schwarzem Hintergrund. Font 0 ist die kleine klassische GFX-Schrift, Größe 1.
Der komplette Text mit Leerzeichen wäre mit 12 Zeichen × 6 Pixeln zu breit
für eine 64-Pixel-Zeile. Die Befehlsantwort allein beweist keine sichtbare Ausgabe.

Weitere einfache Tests:

```text
DisplayText [z][d]
DisplayText [o]
DisplayText [O]
DisplayInvert 1
DisplayInvert 0
```

`[z]` löscht, `[d]` aktualisiert, `[o]` schaltet das Display aus, `[O]` ein.
Nach dem Löschen den Texttest erneut senden. Keine `Power`-/Motorbefehle nötig.
Bei verkehrter Orientierung kann anschließend `DisplayRotate 2` und der Texttest
ohne erneutes `DisplayRotate 0` versucht werden.

Verfügbar über den nativen Treiber: positionierter Text, Schriftgröße, monochrome
Grafikprimitiven über DisplayText, Rotation, Invertierung, Ein/Aus und Kontrast.
Es gibt keinen Touch-Controller, keine Farbe und keine Futterautomatenanzeige.
Automatische Sensor-/Uhrseiten sind nicht Teil dieses Tests; Modus 0 vermeidet,
dass solche Inhalte den Testtext ersetzen.

## Fehlerauswertung

- **Modell bleibt 0:** richtige neue Firmware, Option-A3-Marker, Neustart und
  priorisierte Deskriptorquellen prüfen. Bei Bedarf temporär `WebLog 3` setzen
  und Initialisierung beobachten; für ROM-Nutzung ist `DSP: Flash descriptor used`
  die relevante Meldung. Danach `WebLog 2` wiederherstellen.
- **Modell 17, andere Abmessungen:** wahrscheinlich anderer Deskriptor oder
  gespeicherte Rotation; Quelle/Rotation prüfen, nicht blind Breite/Höhe ändern.
- **Schwarz trotz Modell 17:** Modus 0, Display-Einschaltung, Kontrast, Adresse,
  Versorgung und tatsächlichen Paneltyp prüfen. I²C-ACK ist kein Renderingtest.
- **Verschoben/abgeschnitten:** tatsächliche Panelrevision/Geometrie mit
  Herstellerangaben abgleichen. Der neue Deskriptor ist ausdrücklich 64×32_1F
  mit RAM-Offset 32, nicht 128×64 oder 128×32.

## Validierung

Vorhandene sechs Stepper-Hostläufe mit UBSan bestanden. Zusätzlich offline geprüft:
C-Kompatibilität/Größe des ROM-Deskriptors, Bus-/Adress-/Pin-Platzhalter,
Geometrie, Page-Adressierung, Spaltenfenster und Platzbedarf des zweizeiligen Texts.
Dies sind keine simulierten vollständigen Display-/I²C-Hardwaretests.
Vollständiger PlatformIO-Neubau nach Clean mit leerem Objektcache; Nachweise,
Firmwaregrößen und Hashes: [tmotor-oled-results.json](tmotor-oled-results.json).
Sichtbare Ausgabe, Kontrast und Orientierung müssen noch am Board geprüft werden.

Abschluss: vollständiger Build erfolgreich, 1.664 Objekte ohne Cache neu kompiliert.
Flash laut PIO: 1.411.154 Bytes; statisches RAM: 61.604 Bytes. Sechs bekannte
`__STDC_WANT_LIB_EXT1__`-Warnungen, keine Compilerfehler.
App-Datei: `build_output/firmware/tasmota32-tmotor-hwtest.bin`, 1.411.728 Bytes.
SHA-256: `fb3e26e2b5ca343114caa9643578e9facda70364e3266433588ab684654f5164`.
Für ein späteres Web-OTA ist die App-Datei vorgesehen, nicht die Factory-Datei.
TMC2209-/Stepper-Quellen wurden per Hashvergleich unverändert bestätigt;
`start()` gibt im ELF weiterhin unmittelbar false zurück. Partitionierung und
Safeboot unverändert. Kein Hardwarezugriff, Flashen oder Push durchgeführt.
