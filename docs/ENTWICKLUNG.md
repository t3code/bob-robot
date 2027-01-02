# Entwicklung: Erkenntnisse zu Board und Firmware

Was beim Bauen Zeit gekostet hat. „S.E.B.“ ist ein früheres eigenes Projekt mit demselben Board (Rev1.1), einige Hinweise stammen von dort. Am BOB-Board geprüft ist, was so markiert ist.

## Board, Display, Touch

- **Board-Version:** S.E.B. nutzt Rev1.1 mit LCD_CS = IO46. **Am BOB-Board bestätigt** (25.12.2026): Testbild erscheint mit CS = IO46, also V1.1.
- **Ausrichtung, bestätigt:** Bei Rotation 0 steht die Schrift richtig herum, wenn der USB-Anschluss unten ist.
- **Display:** `Arduino_ESP32QSPI(CS, 10, 11, 12, 13, 14)` und `Arduino_CO5300(bus, 21, 0, false, 280, 456, 20, 0, 0, 0)`, Helligkeit mit `panel->setBrightness(0..255)`. Dort mit Arduino_GFX 1.4.9, hier 1.7.0 ohne den `ips`-Parameter: `Arduino_CO5300(bus, 21, 0, 280, 456, 20)`, am BOB-Board bestätigt.
- **Touch FT3168:** teilt sich die Reset-Leitung mit dem Display, also erst nach dem Display-Reset ansprechen. Normalbetrieb: Register 0x00 = 0x00.
- **Touch-Falle:** Nach einigen Sekunden ohne Berührung geht der FT3168 in den Monitor-Modus und beantwortet I2C nicht mehr. Jeder Fehlversuch blockierte dort rund 8 ms. Auf V1.1 deshalb nur nach einer Flanke an INT (IO18) lesen. Für V1 (ohne INT) braucht das Polling kurze Timeouts, und Lesefehler gelten als „nicht berührt“.
- **IMU:** S.E.B. verwendet einen externen ICM-20948, dessen Treiber passt nicht zum QMI8658. Übernehmen lässt sich das Vorgehen: Gyro-Nullwert nur bei Stillstand messen, Rückgabewerte des Busses immer prüfen, lauter Nullen als Sensorausfall werten.
- **Upload:** Der Wechsel auf 460800 Baud schlug bei S.E.B. wiederholt fehl, 115200 lief. Über natives USB ist beides etwa gleich schnell.

## Servos

- **PWM nie mitten im Impuls abschalten.** `ledcDetach` schnitt den laufenden Impuls ab (gemessen 98 bis 628 statt rund 1500 µs), die Servos rissen beim Ausschalten Richtung Anschlag. Jetzt geht der Tastgrad auf 0, der laufende Impuls endet sauber, auch beim NOT-HALT (höchstens 2,5 ms später). Nachmessen: Konsole `pulses` startet die Messung, noch einmal `pulses` zeigt das Ergebnis.
- **LEDC hat auf dem S3 genau acht Kanäle,** alle acht gehören den Servos. `tone()` oder ein LEDC-Backlight gehen daneben nicht.
- **IO18 ist auf V1.1 die Meldeleitung des Touchs.** Ein Servo daran zuckt bei jedem Tippen.
- **Heber-Nullpunkt mit dem Lagesensor** (`lib/servo/lift_calibrator`): Jedes Bein drückt langsam nach unten, bis der Körper kippt. In der Simulation bleibt unter 0,6° Restfehler.

## WLAN und Webserver

- Der Chip erreicht sich nicht über seine eigene AP-Adresse 192.168.4.1, wohl aber über 127.0.0.1. Der Konsolenbefehl `webtest` nutzt das und prüft Seite, 3D-Modell, Anmeldeseite (`web/src/portal.html`) und WebSocket ohne Handy.
- Beim Hochfahren verschiebt sich der 50-Hz-Takt einmal um 40 bis 50 ms (vermutlich WLAN- und Dateisystemstart). Die Servos sind da stromlos. Danach gemessen: höchstens 0,36 ms.
- `esp_read_mac` braucht im Core 3.3 ein eigenes `#include <esp_mac.h>`.

- **Android und WLAN ohne Internet:** Das Handy schickt die Seite sonst über die mobilen Daten, und der WebSocket hängt ohne Fehlermeldung. Deshalb bricht die Seite einen Verbindungsversuch nach 4 s ab und weist nach 8 s darauf hin.
- **Anmeldefenster:** Nach WEITER bekommt das Handy auf seine Internet-Prüfadressen die Antwort „Internet ok“, damit es das Fenster schließt und im WLAN bleibt.

## Display-Oberfläche

- **Prüfen ohne hinzusehen:** `tools/screenshot.py "page 1" 1 shot:name` legt `.tmp/lcd-name.png` ab. `tap x y [ms]` und `swipe x0 y0 x1 y1 ms` ahmen einen Finger nach (Koordinaten wie im Bild, USB unten). `shot:name:mask` verdeckt das Passwort auf der Seite MEHR.
- **USB-Konsole:** Den Port immer über `open_board()` in `tools/board_port.py` öffnen. Mit pyserial-Standardwerten für DTR/RTS startete der Chip neu und blieb einmal stumm, vermutlich im Flash-Modus. Abhilfe war `esptool --after hard-reset chip-id`.
- **Bildtakt:** Zeichnen und LVGL-Auffrischung laufen in einer Schleife mit 33 ms. Mit zwei getrennten Zeitgebern fiel etwa jedes dritte Bild aus.
- **Bild drehen** passiert beim Übertragen in Software, damit der Spaltenversatz des Panels keine Rolle spielt.
- Anzeige-Einstellungen werden nur im Zustand RUHE in den Flash geschrieben, weil das Schreiben den 50-Hz-Takt stören kann.
- Schriften entstehen mit `tools/gen_font.py` (braucht `freetype-py`), nur nötig bei neuen Zeichen oder Größen.

## Stiftleisten und Augen-OLED

Die Servopins (IO1, 2, 5, 6, 7, 8, 15, 16) und SDA/SCL sind am BOB-Board in Betrieb, die übrigen Angaben stammen aus S.E.B.

- **P1:** IO1, IO2, IO3, IO5, IO6, IO7, IO8, IO15, IO16, IO17, IO18
- **P2:** RXD, TXD, U_N, U_P, SDA, SCL, IO45, 3V3, VBAT, GND, USB_5V
- IO47/IO48 stehen dort nur als **SDA/SCL**, nicht als Zahl. 4,7-kΩ-Pull-ups sind auf dem Board.
- **IO42 ist nicht herausgeführt.**
- Fehlersuche: Konsolenbefehl `scan` (nur in RUHE) sucht den Bus ab, auch mit vertauschten Leitungen. OLED wird unter 0x3C und 0x3D gefunden.
- **Augen-OLED am BOB-Board bestätigt** (26.12.2026): Adresse 0x3C, angeschlossen an SDA/SCL, keine Busfehler. Die Augen nutzen die ganze Fläche, ein zweifarbiges Modul (gelb und blau) zeigt sie deshalb zweifarbig. Ab Werk sitzen sie 5 Pixel höher, einstellbar mit `eyeraise`.

## Anzeige

- Am AMOLED haben Tasten und Schieber **gerade Ecken**, am Handy sind sie schräg abgeschnitten.
- Am USB (PC) wird das AMOLED nicht gedimmt und nicht nach Leerlauf ausgeschaltet. Nach AUS geht es weiterhin aus. Ein reines Ladegerät erkennt der Chip nicht.
- NOT-HALT am AMOLED dunkelrot (`alarmFill`) und so breit wie der Schieber. Augen-OLED dunkler (`kOledContrast` 0x08). Beim Schlafen nur geschlossene Augen, kein „z z z“.

## Bauen

- Zwei Firmware-Builds nie gleichzeitig starten, sie teilen sich `pioarduino-build.py`.
