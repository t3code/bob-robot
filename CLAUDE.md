# BOB: Firmware für einen vierbeinigen Laufroboter

Vierbeiniger Desktop-Roboter, 8 Servos, ESP32-S3 mit AMOLED-Touchdisplay, OLED-Augen in der Front. Gesteuert wird per Handy über einen Webserver auf dem Roboter. Zielgruppe: Technik-Nerds **und** Kinder. Es soll sich wie ein lebendiges kleines Wesen mit Cockpit anfühlen: auspacken, einschalten, loslegen.

**Sprache:** Antworten, UI-Texte und Commit-Texte auf Deutsch. Code, Bezeichner und Dateinamen auf Englisch.

## So arbeitest du hier

1. Lies diese Datei ganz, dann `model/kinematics.json` und `sim/bob_ref.py`.
2. Arbeite die Phasen unten der Reihe nach ab. Am Ende jeder Phase: Build grün, Tests grün, kurzer Bericht, was am echten Roboter zu prüfen ist. Dann auf Rückmeldung warten, denn du siehst die Hardware nicht.
3. Neue Bewegungen zuerst in `sim/bob_ref.py` bauen und mit `python sim/run.py` prüfen, dann nach C++ portieren.
4. Maße nie schätzen. Quelle ist `model/kinematics.json`, für Formfragen `model/cad/*.stl` (mm).
5. Was unter **Offen** steht, beim Nutzer erfragen oder konfigurierbar machen, nicht raten.
6. Die Geometrie ist fertig und wird nicht mehr geändert.
7. **Nur in diesem Projektordner arbeiten.** Außerhalb nichts anlegen, ändern, löschen oder installieren. Das gilt auch für Werkzeuge, Paket-Caches und temporäre Dateien: sie liegen unter `.tools/` bzw. `.tmp/` im Projekt. Vorhandene Programme von außerhalb dürfen nur gelesen und ausgeführt werden.
8. **Fremder Code:** Aus dem Projekt `../S.E.B. Robot` (gleiches Board) darf Code übernommen werden, dort aber nur lesen und die `secrets`-Dateien nicht öffnen. Kein Code aus anderen Laufroboter-Projekten. Unser Roboter heißt BOB.

## Was im Paket liegt

| Pfad | Inhalt |
|---|---|
| `model/kinematics.json` | Maße, Grenzen, Massen, Beinzuordnung |
| `model/ui/horizont_vorlage.html` | **Lauffähige Vorlage**: künstlicher Horizont mit halbtransparentem 3D-Modell, WebGL ohne Bibliothek. Im Browser öffnen |
| `model/ui/bob_hud.glb` | Modell für das Web-UI, 138 kB (75 kB gzip), Gelenkknoten `hip_LF`, `lift_LF`, `foot_LF`, `link_LF` usw. |
| `model/ui/bob_wire.h` | Drahtmodell je Glied für das ESP-Display (int16, 0,1 mm) |
| `model/cad/` | Alle Druckteile und der zusammengebaute Roboter als STL |
| `sim/bob.xml`, `sim/bob.urdf` | MuJoCo-Modell (geprüft) und URDF mit Massen, Gelenkgrenzen, Meshes |
| `sim/bob_ref.py` | Referenz: Kinematik, Gang, Hula, Einschalten, Ausschalten |
| `sim/run.py` | Prüft alle Bewegungen, mit `--view walk` live |
| `sim/reference_vectors.json` | Prüfwerte für die C++-Portierung |

## Hardware

**Board:** Waveshare ESP32-S3-Touch-AMOLED-1.64. ESP32-S3R8, 16 MB Flash, 8 MB PSRAM (octal). Display 280 × 456, CO5300 über QSPI. Touch FT3168. IMU QMI8658.

**Es gibt zwei Board-Versionen mit unterschiedlichen Pins.** V1 hat den Versionsaufdruck oben auf der Platine, V1.1 rechts neben den Stiftleisten.

| Funktion | V1 | V1.1 |
|---|---|---|
| LCD CS | **9** | **46** |
| LCD CLK, D0–D3, RESET | 10, 11–14, 21 | gleich |
| LCD TE | nicht verbunden | 45 |
| I2C SDA / SCL | 47 / 48 | gleich |
| Touch INT | nicht verbunden | 18 |
| IMU INT1 / INT2 | 46 / – | 9 / 17 |
| SD CS, MOSI, MISO, CLK | 38, 39, 40, 41 | gleich |
| BAT ADC / BOOT | 4 / 0 | gleich |

- Als Build-Flag `BOARD_REV` (10 oder 11) mit zwei PlatformIO-Umgebungen lösen. Touch muss auch per Polling laufen, damit V1 funktioniert.
- Offizielle Beispiele: `github.com/waveshareteam/ESP32-S3-Touch-AMOLED-1.64-v2` (V1.1). Beispiel mit LVGL 9 und PlatformIO: `github.com/jaapp/waveshare-amoled164-lvgl9-platformio` (V1-Pins).
- Display: Spaltenversatz **20 Pixel**. Bereiche beim Zeichnen auf gerade Startkoordinate und gerade Breite/Höhe runden. Helligkeit per Panel-Befehl (0x51), es gibt keinen Backlight-Pin. Die Ecken sind rund, wichtige Inhalte 16 px vom Rand weg.

**I2C-Bus (47/48, 400 kHz), alle Teilnehmer gemeinsam:** Touch 0x38, Augen-OLED 0x3C, IMU 0x6B.
Ein voller OLED-Frame (1024 Byte) belegt den Bus rund 25 ms. Deshalb: ein Task besitzt den Bus oder ein Mutex schützt ihn, nur geänderte Pages senden, dazwischen Touch und IMU drannehmen. Nie im Bewegungs-Task auf I2C warten.

**Augen-OLED:** 0,96 Zoll SSD1306, 128 × 64, 3V3. Steckt kopfüber, also Bild um 180° drehen.

**Servos:** 8 × MF90 (MG90-Klasse, 180°). 50 Hz. Startbereich 500–2500 µs, je Servo kalibrierbar.

| Bein (Sicht des Roboters) | Hüfte | Heben | Name im CAD |
|---|---|---|---|
| LF vorn links | IO1 | IO2 | `fr` |
| RF vorn rechts | IO5 | IO6 | `fl` |
| LR hinten links | IO7 | IO8 | `rr` |
| RR hinten rechts | IO15 | IO16 | `rl` |

- Die CAD-Namen sind von vorn gesehen, also seitenverkehrt. In der Firmware gilt nur die Sicht des Roboters.
- Die Zuordnung ist ein Vorschlag. Pins, Richtung und Nullpunkt müssen im UI änderbar sein.
- LEDC hat auf dem S3 genau 8 Kanäle, die Servos brauchen alle. Nichts anderes darf LEDC benutzen (kein `tone()`). 14 Bit Auflösung.
- Nicht benutzen: IO3 (Strapping), IO45/46 und IO9 (je nach Version Display oder IMU), IO17 und IO18 (auf V1.1 belegt). Frei bleibt IO42.

**Strom:** Akku → 5-V-Regler → Servos und Board, gemeinsame Masse. Acht Servos können zusammen mehrere Ampere ziehen.
- Servos nie alle gleichzeitig anlaufen lassen. Beim Aktivieren Bein für Bein mit 60 ms Abstand.
- BAT ADC (IO4, Teiler 3:1) misst **nur** die 1-Zellen-Buchse am Board, nicht den Roboterakku. Ohne eigenen Messteiler zeigt die Telemetrie „EXT“ an und **keine erfundene Prozentzahl**. Option: ein Servo auf IO42 legen und dessen ADC1-Pin für einen Teiler nutzen.
- Per Software lässt sich die Servoversorgung nicht trennen. „AUS“ heißt: PWM aus, Displays aus, Schlafmodus. Den Nutzer auf einen echten Schalter am Akku hinweisen.

## Kinematik

Koordinaten: **x vorn, y links, z oben**, Ursprung Körpermitte auf der Hüftebene. Jedes Bein hat zwei Antriebe:

- `hip_out` in Grad, **+ = vom Körper weg** (vorn nach vorn, hinten nach hinten)
- `lift` in Grad, **+ = Fuß nach unten**, der Körper steigt

Ein Parallelogramm hält den Fuß immer senkrecht, er braucht keinen eigenen Servo. Ein Bein hat nur zwei Freiheitsgrade: **Seitwärtslaufen ist nicht möglich**, und die Füße rutschen beim Laufen etwas. Das ist normal.

| Maß | Wert |
|---|---|
| Hüftachsen | x ±26, y ±26 mm |
| Hüfte bis Knie (radial) / Kniehöhe über Hüftebene | 24 / 8,8 mm |
| Oberschenkel Knie bis Knöchel | 43,174 mm |
| Knöchel bis Sohle (nach unten) | 17 mm |
| Sohlenmitte ab Knöchel | 6,46 mm radial, 6,4 mm vom Körper weg |
| Gewicht im Simulationsmodell | 418 g, davon Akku 65 g (Annahme) |

`Bauchhöhe = 7,2 + 43,174 · sin(lift)`, tiefster Punkt (Hüftarme) 5 mm darunter.

| Grenzen | hart (Mechanik) | weich (Firmware) |
|---|---|---|
| hip_out | −18 … 60° | **−12 … 36°** |
| lift | −12 … 70° | **−2 … 65°** |
| Vorder- + Hinterbein derselben Seite nach innen | | zusammen höchstens **30°**, sonst stoßen die Füße an |

Unter etwa −3° liegt der Roboter auf den Hüftarmen auf. **Jede** Sollposition läuft durch `limit()`, ohne Ausnahme, auch aus Kalibrierung, Editor und Web.

Posen: Stand `lift 40`, Ruhe `lift 2`, Hüftmitte beim Laufen `hip_out 12`.

**Servomitte bei der Montage:** hip_out ≈ 20°, lift ≈ 30°. Beide Seiten sind gespiegelt eingebaut, das Vorzeichen je Servo klärt die Kalibrierung.

### Gang und Referenzwerte aus der Simulation

Diagonalgang: RF+LR und LF+RR abwechselnd, Periode 0,8 s, Hüfthub ±24°, Schwungphase 35 %, Fuß hebt gut 10 mm. Lenken wie beim Panzerfahrzeug: linke und rechte Seite unterschiedlich weit. MuJoCo, 6 s, 0,18 N·m je Servo:

| Bewegung | Ergebnis |
|---|---|
| vorwärts | 583 mm (rund 97 mm/s), 6,8° größte Neigung |
| rückwärts | 573 mm |
| drehen am Ort | 351° nach links (rund 58°/s) |
| Hula-Kreis | 6° Neigung, bleibt am Platz |
| Füße berühren sich | nie |

Beim Laufen erreichen einzelne Servos kurz das angenommene Drehmomentlimit. Am echten Roboter mit Periode 1,2 s beginnen und dann schneller werden. Die Simulation ist eine Schätzung, Reibung und Servos weichen ab.

## Software

PlatformIO, Arduino-Core 3.x über **pioarduino** (feste Version eintragen, nicht `stable`), C++17.

- `lvgl/lvgl` 9.x mit Arduino_GFX (`Arduino_CO5300`, Versatz 20)
- `ESP32Async/ESPAsyncWebServer` und `ESP32Async/AsyncTCP`
- ArduinoJson 7, LittleFS, Preferences (NVS)
- Beim Anlegen des Projekts aktuelle Versionen nachsehen, fest eintragen und bauen.
- Board-Basis `esp32-s3-devkitc-1` mit `memory_type = qio_opi`, 16 MB Flash, PSRAM an, eigene Partitionstabelle mit zwei OTA-Slots und LittleFS.

```
firmware/
  platformio.ini
  src/        main, board (Pins je Version), tasks
  lib/motion  Kinematik, Limits, Gang, Posen, Gesten: REINES C++ ohne Arduino, damit nativ testbar
  lib/servo   LEDC, Kalibrierung, Rampen
  lib/eyes    Augen-Engine und SSD1306
  lib/ui      LVGL-Oberfläche
  lib/net     WLAN, WebSocket, OTA
  lib/sense   IMU, Lage, Ereignisse
  lib/brain   Zustände, Modi, Stimmung
  test/       native Tests gegen sim/reference_vectors.json
web/          Handy-UI, wird gzip-komprimiert nach data/ gebaut
```

| Task | Kern | Takt | Priorität |
|---|---|---|---|
| Bewegung (Rampen, Limits, PWM) | 1 | 50 Hz, exakt | hoch |
| Verhalten, Modi | 1 | 50 Hz | mittel |
| I2C: IMU, Touch, Augen | 1 | IMU 100 Hz, Augen 25–30 fps | mittel |
| LVGL | 1 | nach Bedarf, Ziel 30 fps | niedrig |
| WLAN, Webserver | 0 | – | Standard |

Austausch nur über Queues und Snapshots. Kein `delay()` in Tasks, keine Heap-Allokation im Bewegungs-Task.

### Zustände

`BOOT → REST → WAKING → ACTIVE → SLEEPING → REST`, dazu `ESTOP`, `LIFTED`, `FALLEN`, `CALIBRATION` von überall.

### Sicherheit (hat immer Vorrang)

- **Totmann:** 400 ms kein Steuerpaket → sanft auf 0 bremsen. Verbindung weg → stehen bleiben.
- **NOT-HALT** im Web, auf dem Display und über die BOOT-Taste: PWM sofort aus. Danach nur bewusst wieder einschalten.
- Umgekippt (Neigung > 60° länger als 0,3 s) → Servos aus, X-Augen.
- Hochgehoben → Laufen stoppt, Beine strampeln höchstens langsam.
- Winkelgeschwindigkeit begrenzen (Start 300°/s). Servos nach 60 s ohne Aufgabe entlasten, wenn der Roboter in Ruhe liegt.
- Letzte Pose im NVS speichern (höchstens beim Zustandswechsel). Servos kennen ihre Lage beim Start nicht und können zucken.
- Brownout-Neustarts erkennen (`esp_reset_reason`) und als „Akku/Regler schwach“ melden.
- Task-Watchdog an, OTA nur im Zustand REST.
- Die Beine haben Quetschstellen: Hinweis beim ersten Start, Kinder nur unter Aufsicht.

## Einschalten und Ausschalten (Pflicht, Referenz in `bob_ref.py`)

**An** (`power_on`, 3,5 s): Display startet mit Systemcheck → Augen blinzeln erst verschlafen, dann eines nach dem anderen auf → kurzes Muskelzucken → Aufstehen mit kleinem Überschwinger → **ein Hula-Hoop-Kreis** → kurzer Augen-Zwinkerer.

**Aus** (`power_off`, 2,2 s): kleiner Seufzer nach oben → Augenlider werden schwer → sackt in zwei Stufen zusammen → Augen zu, Display läuft auf eine Linie zusammen → erst dann PWM aus.

Beide laufen auch, wenn das Handy getrennt ist, und lassen sich nur durch NOT-HALT unterbrechen.

## Bewegungen, Gesten, Modi

Gesten sind Daten, keine Sonderfälle im Code: Keyframes mit Zeit, acht Winkeln oder Körperpose (Höhe, Roll, Nick, Gier), Easing, Augen-Ausdruck, Ton. JSON in LittleFS, eingebaute Gesten im Flash. Jede beginnt und endet im Stand und wird vorher in der Simulation geprüft (kein Umkippen, keine Fußkollision).

**Gesten:** Winken, Verbeugen, Nicken, Kopfschütteln, Hula (1 und 3 Runden), Liegestütze, Dehnen wie eine Katze, Wackeltanz, Welle durch alle Beine, Zittern, Freudenhüpfer (nur Körperhub, kein Sprung), Schnüffeln, Pfote geben, Umschauen, Einschlafen, Erschrecken, Siegertanz.
Winken geht nur mit drei Beinen am Boden: vorher das Gewicht auf das diagonale Bein verlagern (dort `lift` senken), siehe Pose 26° gegenüber 40°.

**Modi**

| Modus | Verhalten |
|---|---|
| PILOT | Direkte Steuerung per Joystick |
| HAUSTIER | Lebt von selbst: atmet, schaut sich um, wird müde, will spielen, reagiert auf Anfassen |
| TANZ | Choreografien im Takt, Tempo per Antippen (BPM), Zufallsmix |
| BALANCE | Körper bleibt waagerecht, wenn man den Untergrund kippt (IMU, ±6°) |
| WÄCHTER | Schläft, wacht bei Erschütterung auf, schaut böse, meldet sich am Handy |
| SPIEL | Reaktionsspiel: Augen schauen in eine Richtung, Kind drückt sie nach. „Kommando Pimperle“, Highscore |
| STUDIO | Eigene Bewegungen aus Posen zusammenklicken, speichern, abspielen, teilen |
| KIDS | Langsamer, große Tasten, Einstellungen gesperrt |

**Reaktionen über die IMU:** hochheben (staunt, strampelt), schütteln (Spiralaugen, schwindelig), antippen (Zwinkern), auf den Rücken (hilfloser Blick), lange nichts los (gähnt, schläft ein).

### Augen

Eigene Engine, prozedural statt Bitmaps: zwei abgerundete Rechtecke mit Parametern (Breite, Höhe, Radius, Lidwinkel oben und unten, Blickrichtung, Pupille), weich interpoliert. 

- Ausdrücke: neutral, froh, sehr froh (Bögen), traurig, wütend, misstrauisch, erstaunt, verliebt (Herzen), müde, schlafend („z z z“), schwindelig (Spiralen), X-Augen, Zwinkern links/rechts, cool (Visier), Laden, Akku leer, Verbindung sucht.
- Immer aktiv: zufälliges Blinzeln (2–6 s), kleine Blicksprünge, Blick folgt dem Joystick und eilt der Bewegung etwa 150 ms voraus.
- Pixel leicht wandern lassen gegen Einbrennen.

## Look: futuristisches Militär-Cockpit

Gemeint ist die Optik eines Cockpits oder Feldgeräts: HUD-Linien, Telemetrie, Schablonenschrift, abgeschnittene Ecken. **Keine Waffen, keine Fadenkreuze, keine Ziele, keine echten Abzeichen oder Marken.** Es bleibt ein freundlicher Roboter für Kinder.

Gleiche Farben auf Handy und Display, eine gemeinsame Quelle (`design/tokens.json`, daraus CSS und C-Header erzeugen):

| Rolle | Farbe |
|---|---|
| Hintergrund / Fläche | `#060A0B` / `#0B1213` |
| Linien | `#1D3A38` |
| HUD, Hauptfarbe | `#73FFD9` |
| Text gedämpft | `#5D8580` |
| Aktiv, Akzent (wie die orangen Teile) | `#FF8A1F` |
| Alarm, NOT-HALT | `#FF3B30` |

- Schmale Monospace-Schrift, Großbuchstaben nur für kurze Beschriftungen. Schrift selbst ausliefern (freie Lizenz), der Roboter hat kein Internet.
- Ecken schräg abgeschnitten (8 px), 1-px-Linien, feine Ticks. Orange sparsam: nur, was gerade aktiv ist.
- Bewegung hat einen Grund: Wert ändert sich, Zustand wechselt. Kein Dauerflackern. `prefers-reduced-motion` beachten.

### Handy-UI

Eine Seite, ohne Framework und ohne CDN, zusammen unter 250 kB gzip. **Querformat ist die Hauptansicht**, Hochformat muss funktionieren.

```
┌───────────────────────────────────────────────────────────┐
│ BOB-01  ● 24 ms   PILOT ▾           EXT  -48 dBm   [ AN ] │
│                                                           │
│   ╭───────╮        künstlicher Horizont        ╭───────╮  │
│   │ LAUF  │     mit durchsichtigem Modell,     │ KÖRPER│  │
│   │ STICK │      Beine bewegen sich live       │ STICK │  │
│   ╰───────╯      ROLL +02.1   PITCH -00.4      ╰───────╯  │
│                                                           │
│ [NOT-HALT]  WINKEN  HULA  TANZ  FREUEN  ▸ mehr   TEMPO ▮▮▯│
└───────────────────────────────────────────────────────────┘
```

- **Linker Daumen:** laufen und drehen. **Rechter Daumen:** Körper neigen (Roll/Nick), loslassen federt zurück. Höhe als Schieber am rechten Rand.
- Sticks erscheinen dort, wo der Daumen aufsetzt. Totzone 8 %, weiche Kennlinie. Pointer Events, `touch-action: none`, beide Daumen gleichzeitig.
- Alle Tasten mindestens 44 px, NOT-HALT immer an derselben Stelle und immer sichtbar.
- **Horizont:** `model/ui/horizont_vorlage.html` übernehmen. Der Horizont bleibt waagerecht, das Modell neigt sich nach der IMU. Beinwinkel kommen live vom Roboter. Beim Absturz des WebGL-Kontexts auf 2D-Horizont zurückfallen.
- Weitere Seiten: Gesten (Raster), Augen (Ausdruck wählen, Blick mit dem Finger lenken), Tanz/BPM, Studio (Posen-Zeitleiste, Modell als Vorschau), Telemetrie (Winkel, Lage, WLAN, Heap, Zykluszeit), Einstellungen, Kalibrierung.
- Töne macht das Handy per WebAudio (Servosurren, Piepser), der Roboter hat keinen Lautsprecher. Erst nach dem ersten Antippen möglich, abschaltbar.
- Über `http://` sperren Handys den Lagesensor, das ist also keine Grundfunktion. Vibration nur, wo vorhanden. Gamepad-API als Extra.

**Verbindung:** Der Roboter macht ein eigenes WLAN `BOB-XXXX` (WPA2, Passwort beim ersten Start erzeugt und als QR-Code auf dem Display) mit Captive Portal. Heim-WLAN optional, dann `bob.local`.

**WebSocket `/ws`:** Steuerung binär mit 25 Hz, der Rest JSON.
- Steuerpaket: `u8 typ, u8 seq, i8 vor, i8 drehen, i8 roll, i8 nick, u8 höhe, u8 tasten`. Nur das neueste zählt, keine Warteschlange.
- Telemetrie zum Handy mit 15 Hz: Zustand, Modus, 8 Winkel, Roll, Nick, RSSI, Fehler.
- Nur **ein** Handy steuert, weitere schauen zu und können die Übergabe anfragen.
- Alle Eingaben prüfen und begrenzen, auch Dateiuploads aus dem Studio.

### Display auf dem Roboter (280 × 456, Hochformat, LVGL)

Wischen zwischen den Seiten, Tasten mindestens 56 px hoch. Ausrichtung um 180° drehbar.

1. **HOME:** Drahtmodell als künstlicher Horizont (`bob_wire.h`), Zustand, Modus, großer Schieber **AN / AUS** (halten zum Bestätigen)
2. **TELEMETRIE:** acht Winkel als Balken, Roll/Nick, WLAN, verbundene Handys, Strom „EXT“ oder Messwert, Laufzeit
3. **AKTION:** sechs Gesten, auch ohne Handy nutzbar
4. **VERBINDEN:** QR-Code fürs WLAN und für die Seite
5. **SYSTEM:** Helligkeit, Drehung, KIDS-Sperre, Kalibrierung, Version

NOT-HALT ist auf jeder Seite erreichbar. Nach 30 s dimmen, bei Bewegung oder Berührung aufwachen. Statische Elemente leicht verschieben (AMOLED). Falls das Drahtmodell unter 20 fps fällt: nur `base` und die Beine mit den längsten Linien zeichnen.

## Kalibrierung (Assistent am Handy)

1. **Roboter aufbocken**, Füße frei. Servohebel noch ohne Schrauben.
2. Alle Servos auf 1500 µs. Hebel so aufstecken, dass hip_out ≈ 20° und lift ≈ 30° sind.
3. Je Servo einzeln: Pin prüfen (zuckt das richtige Gelenk?), Richtung, Nullpunkt in 1°-Schritten, zweiter Punkt für den Maßstab.
4. Fahrt an die weichen Grenzen mit 30°/s, jederzeit abbrechbar.
5. IMU: auf ebenem Boden Nulllage speichern, Achsen durch Kippen erkennen.
6. Speichern im NVS, Export und Import als JSON.

Ohne gültige Kalibrierung sind Laufen und Gesten gesperrt.

## Plan

Jede Phase ist für sich lauffähig.

| # | Inhalt | Fertig, wenn |
|---|---|---|
| 0 | Projekt, `platformio.ini` für V1, V1.1 und `native`, Tokens, CI-Skript | alle Umgebungen bauen |
| 1 | `lib/motion` nach `bob_ref.py` portieren | native Tests treffen `reference_vectors.json` auf 0,01° |
| 2 | Board-Start: Display, Touch, OLED, IMU, I2C-Scan auf dem Display | Farbbild, Touchpunkt, Augen und Lage gleichzeitig ohne Busfehler |
| 3 | Servos, Limits, Rampen, NOT-HALT, Kalibrier-Assistent | aufgebockt: jedes Gelenk stimmt in Richtung und Grenze |
| 4 | Stand, An/Aus-Animation, Laufen, Drehen | steht auf, macht den Hula-Kreis, läuft 1 m, sackt sauber zusammen |
| 5 | WLAN, WebSocket, Handy-UI mit Sticks und Horizont | Steuerung fühlt sich direkt an (unter 100 ms), Totmann greift |
| 6 | Augen-Engine, Gesten, Verkettung mit Bewegung | alle Gesten laufen in Simulation und echt |
| 7 | LVGL-Oberfläche | AN/AUS, Telemetrie und Gesten ohne Handy |
| 8 | Modi, IMU-Reaktionen, Stimmung | 10 Minuten HAUSTIER ohne Eingriff und ohne Langeweile |
| 9 | Studio, Spiel, KIDS, OTA, Feinschliff | ein Kind startet und steuert ihn ohne Erklärung |

Für das Web-UI gibt es einen Entwicklungsserver mit simuliertem Roboter (`web/dev-server`, spielt `bob_ref.py` ab), damit es ohne Hardware getestet werden kann.

## Befehle

```
pio run -e bob_v11            # bauen (bob_v10 für Board V1)
pio run -e bob_v11 -t upload -t uploadfs
pio device monitor
pio test -e native             # Logik ohne Hardware
pip install mujoco numpy
python sim/run.py              # Bewegungen prüfen
python sim/run.py --view hula  # live ansehen
python sim/make_vectors.py     # Prüfwerte neu erzeugen
```

## Regeln für guten Code hier

- Konstanten mit Einheit im Namen (`liftDeg`, `periodMs`). Maße kommen aus einer Datei `geometry.h`.
- Winkel mit Bedeutung (`hipOut`, `lift`) überall, Mikrosekunden nur in `lib/servo`.
- Keine blockierenden Aufrufe in Webserver-Callbacks.
- Nach jeder Phase Heap, PSRAM, größte Taskdauer und Bildrate melden.
- Keine Zugangsdaten ins Repo.

## Offen (beim Nutzer erfragen)

- ~~Board-Version V1 oder V1.1?~~ V1.1, per Testbild bestätigt (25.12.2026)
- Akku und Regler: Typ, Spannung, Strom? Gibt es einen Schalter und einen Messteiler?
- Sind die Servos wie oben verdrahtet?
- Reale Servowerte: Pulsbereich und Geschwindigkeit (angenommen 500–2500 µs, 0,18 N·m)
- In welche Richtung soll das Display lesbar sein?
