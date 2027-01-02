# BOB: Firmware für einen vierbeinigen Laufroboter

Vierbeiniger Desktop-Roboter, 8 Servos, ESP32-S3 mit AMOLED-Touchdisplay, OLED-Augen in der Front. Gesteuert wird per Handy über einen Webserver auf dem Roboter. Zielgruppe: Technik-Nerds **und** Kinder. Es soll sich wie ein lebendiges kleines Wesen mit Cockpit anfühlen: auspacken, einschalten, loslegen.

**Sprache:** Antworten, UI-Texte und Commit-Texte auf Deutsch. Code, Bezeichner und Dateinamen auf Englisch.

## So arbeitest du hier

1. Lies diese Datei ganz, dann `model/kinematics.json` und `sim/bob_ref.py`.
2. Arbeite die Phasen unten der Reihe nach ab. Am Ende jeder Phase: Build grün, Tests grün, kurzer Bericht, was am echten Roboter zu prüfen ist. Dann auf Rückmeldung warten, denn du siehst die Hardware nicht.
3. Neue Bewegungen zuerst in `sim/bob_ref.py` bauen und mit `python sim/run.py` prüfen, dann nach C++ portieren.
4. Maße nie schätzen. Quelle ist `model/kinematics.json`, für Formfragen `model/cad/*.stl` (mm).
5. Was unter **Offen** steht, beim Nutzer erfragen oder konfigurierbar machen, nicht raten.
6. Die Geometrie kommt aus dem 3D-Modell (siehe unten). Netze und STL-Dateien hier nicht von Hand ändern. Zusammenbau: `docs/MONTAGE.md`, Hardware, Druck und Entscheidungen: `docs/KONSTRUKTION.md`, Erkenntnisse zu Board und Firmware: `docs/ENTWICKLUNG.md`.
7. **Nur in diesem Projektordner arbeiten.** Außerhalb nichts anlegen, ändern, löschen oder installieren. Das gilt auch für Werkzeuge, Paket-Caches und temporäre Dateien: sie liegen unter `.tools/` bzw. `.tmp/` im Projekt. Vorhandene Programme von außerhalb dürfen nur gelesen und ausgeführt werden.
8. **Fremder Code:** Aus dem Projekt `../S.E.B. Robot` (gleiches Board) darf Code übernommen werden, dort aber nur lesen und die `secrets`-Dateien nicht öffnen. Kein Code aus anderen Laufroboter-Projekten. Unser Roboter heißt BOB.

9. Locker und kurz antworten. Bei einer Frage nur antworten und nichts ändern. Genau das umsetzen, was gesagt wurde, weitere Ideen nur kurz nennen.
10. Seit dem 27.12.2026 wird nur noch hier entwickelt. Stand davor: erster Git-Commit (lokal auch `archiv/`). Das Übergabepaket wurde am 02.01.2027 entfernt, es steht noch in der Git-Historie. Der Name ist **BOB**, auch wenn das Übergabepaket „Laufroboter“ sagt.

11. **README und `docs/` sind für Leute, die BOB nachbauen** (Wunsch des Nutzers, 02.01.2027): transparent, ehrlich getrennt nach „am echten BOB gesehen“ und „nur simuliert“, ohne interne Absprachen. Die gehören nur hierher. Ändert sich der Stand, die Tabelle in der README mitpflegen.

## Aktueller Stand (02.01.2027)

Bei Änderungen am Stand hier mitpflegen.

- **Firmware 0.7:** Phasen 0 bis 7 sind in Software fertig, alle Prüfungen in `tools/ci.py` grün. **Phase 8 erst nach Freigabe des Nutzers beginnen.**
- **KIDS-Sperre entfernt** (Wunsch des Nutzers, 30.12.2026).
- **Servos (02.01.2027):** alle acht angeschlossen, Hörner verschraubt, Kalibrierung vollständig, bestätigt und auf BOB gespeichert. Erstes Einschalten auf dem Ständer lief in der Firmware ohne Fehler durch. IO18 nie für einen Servo nehmen (Touch-Meldeleitung, das Bein zuckt dann beim Tippen).
- **Verrenken beim Abschalten (02.01.2027):** `ledcDetach` schnitt den laufenden Impuls ab (gemessen 98 bis 628 statt rund 1500 µs), die Servos fuhren Richtung Anschlag. Jetzt Tastgrad 0 statt Abhängen, der Impuls endet sauber, auch beim NOT-HALT (höchstens 2,5 ms). PWM an Servopins nie mitten im Impuls lösen. Ohne Servostrom nachgemessen, mit Servostrom noch zu prüfen. Messen: Konsole `pulses` (an), noch einmal `pulses` (Ergebnis).
- **Warten im Stand (02.01.2027):** Wunsch des Nutzers: weich und ausgeprägt, aber **nicht dauernd in Bewegung**. BOB hält still und macht dann eine einzelne kleine Sache (umschauen, Gewicht verlagern, einmal tief atmen), `sim/character.py` und `lib/motion/character`. Mehr Drehen geht nicht, dann stößt die Hüfte an −12°, mehr Kippen nicht, dann der Heber an 65°: beides ruckt. Vom Nutzer am echten BOB bestätigt.
- **Handy-UI (02.01.2027):** offener Horizont ohne Ring, der Boden läuft nach dem Fahrbefehl mit (Telemetrie `mv`). Das WLAN-Anmeldefenster zeigt nur `portal.html` mit WEITER, danach bekommt das Handy die Antwort „Internet ok“ und das Fenster soll zugehen. Steht in der App dauerhaft VERBINDE, obwohl das WLAN verbunden ist, schickt Android sie über die mobilen Daten (vom Nutzer bestätigt): ausschalten oder „ohne Internet verbunden bleiben“ wählen.
- **Gesten (02.01.2027):** Winken und Pfote aus der Sitzpose `sit` in `sim/gestures.json` (Hintern tief, rund 16° Nase hoch, Schwerpunkt 35 statt 22 mm innerhalb der Standfüße). Verbeugen und Schnüffeln tiefer. Das Warten im Stand gefällt dem Nutzer. Die neuen Gesten sind am echten BOB noch nicht angesehen.
- **Heber automatisch einstellen:** `lib/servo/lift_calibrator`, Handy „HEBER AUTOMATISCH“ oder Konsole `cal auto`. BOB liegt ohne TPU-Sohlen flach auf dem Tisch. In der Simulation unter 0,6° Restfehler, am echten BOB einmal gelaufen, danach lagen laut Nutzer alle Füße richtig auf. Konsole `all <huefte> <heben>` bewegt alle Beine zusammen.
- **Am echten Roboter:** Aufstehen auf dem Tisch, Nicken und Hula liefen (02.01.2027). Ungeprüft: Laufen und die übrigen Gesten. Die schnelleren Display-Tasten hat der Nutzer bestätigt (28.12.2026).
- **Board:** V1.1 an COM14, Seriennummer in `board.local` (nie committen). Andere ESP32 am PC (COM6, COM10, COM34) nie flashen.
- **Druck:** alles PETG, nur die Sohlen TPU. Der weiße Rumpf ist gedruckt und brauchbar. Displayrahmen und Beingabeln sind auf Wunsch schwarz (Platte 5).
- **Hebeltaschen (30.12.2026):** 0,30 statt 0,55 mm Luft gesamt um den Servohebel, in Hüftbügeln und Beingabeln (`horn_fit`, Platte 1 und 5). Der Nutzer druckt zuerst einen Hüftbügel als Probe.
- **Einführnut (30.12.2026):** Die Nut für die Servowelle im unteren Arm der Hüftbügel ist auf Wunsch 1,9 statt 2,9 mm tief (`way_h`, Platte 1). Beim Aufschieben fehlen rechnerisch 0,7 mm (1,7 mm nötig, 1,0 mm frei), so weit muss sich der Bügel aufbiegen. Am gedruckten Teil noch nicht geprüft. An den Beingabeln stehen beide Flanken der Nut jetzt 45° schräg, so braucht sie keine Stützen (Platte 5, Belastungstest 3,6 bei Ziel 3).
- **Zuletzt am Modell geändert:** Der Kragen der vorderen Blende ist ein eigener flacher Ring. Der Displayrahmen wird auf vier konische Zapfen am Deckel geklebt statt geschraubt. Deckel und Rahmen müssen beide aus dieser Version sein (Platte 1 und 5). Die Wand über den Hüftmuttern im Rumpf ist 1,5 mm dick, mehr geht wegen des Servos nicht (0,9 mm Luft). Unter der Passscheibe bleiben davon 1,0 mm. Dazu sind die inneren Servostege besser abgestützt (Reserve zuletzt 3,1 bei Ziel 3, schwankt je nach Rechennetz um einige Zehntel, schwächste Stelle ist die Wand an der Taille). Die Kabelnuten der Hüftservos sitzen jetzt auf der Achsseite (Bug und Heck), vorher waren sie falsch herum. Die Schlitze für die Kontaktbleche sind 0,8 statt 0,5 mm breit. Unter allen acht Kugellagern liegt eine Passscheibe statt eines dünnen Stegs (Wunsch des Nutzers: überall einheitlich). An der Hüfte liegt sie in einer 0,5 mm tiefen ebenen Mulde, das Lager sitzt so hoch wie vorher. In den ersten gedruckten Rumpf mit Steg kommt dort keine Scheibe. Am Knie ist die Lagerfläche der Hüftbügel jetzt ganz eben (die Rille lag auf dem Druckbett und wurde unsauber). Dazwischen kommt eine Passscheibe 3 × 5 × 0,5 mm (vom Nutzer am 29.12.2026 bestellt), der hintere Arm der Beingabel ist dafür außen 0,5 mm dicker (Platte 1 und 5, Hüftbügel und Beingabel müssen zusammenpassen). Es gibt nur noch eine weiße Platte, `druck/Platte 1 Weiss.3mf` (Wunsch des Nutzers, keine zweite daneben anlegen). Speichert der Nutzer eine Platte in Bambu Studio, steht seine Bambu-Nutzer-ID darin: vor dem Committen prüfen. Die Kante der Vertiefung an der Taille läuft ohne Kerben über den Wandknick, die Vertiefung ist 1,0 statt 1,3 mm tief. Das Augen-OLED steht 1,5 mm höher, der Deckel hat dafür innen eine Tasche und ein flacheres Feld. Das Feld hinten neben dem USB-Kanal steigt jetzt wie vorn in einem Zug an (12° statt 3,3°, damit um die Schraubenköpfe Platz bleibt): Rumpf und Deckel müssen beide neu gedruckt werden (Platte 1). Die Lage des Glases auf dem Modul ist noch geschätzt. Der Nutzer hat noch den ersten gedruckten Rumpf ohne diese vier Änderungen: Dort muss die Nut von Hand in den äußeren Steg gefeilt werden (rund 5 mm breit, 0,5 bis 0,8 mm tief), sonst passt der Servo nicht richtig herum hinein. Displayrahmen und Beingabeln sind auch im Modell schwarz. Die geänderten Platten wurden noch nicht in Bambu Studio geöffnet.

**Werkzeug für Modell und Platten** (nur lokal, nicht im Git):
- `.tmp/modell/project` ist die Arbeitskopie des Bauplans. Vor einer Änderung mit dem Artefakt vergleichen (`get_artifact`, `list_files`, `read_file`), danach mit `publish_files` (`mode: patch`, `base_version`) aktualisieren.
- `bash .tmp/cad.sh <absoluter Projektpfad>` baut und prüft (rund 35 s), dazu `--gap a:b`, `--stl F --body B --on-bed`, `--step F --body B`, `--picture F`, `--checked all`, `--final`. Exporte parallel nur mit eigenen Kopien des Projektordners.
- `.tmp/swap.py` tauscht ein Teil auf einer Druckplatte aus, `.tmp/merge.py` verschiebt Teile zwischen Platten.
- Danach `model/bauplan`, `model/cad`, `model/step`, `druck/`, Doku und die Version unten abgleichen. Der Nutzer kommentiert auch direkt am Modell, dort antworten.
- `tools/gen_hud_model.py <ordner>` tauscht Teile in `model/ui/bob_hud.glb` (Studio und Handy-Ansicht), danach `tools/build_web.py`. Die STL dafür mit `--stl F --body B` ohne `--on-bed` exportieren, Namen stehen im Skript. Ergebnis im Studio von vorn ansehen: Zu stark vereinfacht, verziehen sich Augenfenster und Beingabeln.

## 3D-Modell

Artefakt „Vierbeiniger Laufroboter“ (Typ 3D Builds): https://claude.ai/artifact/Xnt1Mu2X5D2P8bZ5ApC8Zf

- **Wunsch des Nutzers, bitte erhalten:** Er bearbeitet das Modell im Browser: Teile anklicken, sagen, was sich ändern soll, Gelenke bewegen, messen. Nicht in ein anderes CAD-Format umziehen, keinen eigenen 3D-Betrachter bauen, immer dasselbe Artefakt aktualisieren.
- Vor jeder Änderung den aktuellen Stand lesen, denn er ändert auch direkt dort. Klappt der Zugriff nicht, das sagen. Es ist nur mit dem claude.ai-Konto des Nutzers erreichbar, dem es gehört. Bei „not found“ ist das falsche Konto angemeldet. Letzter Abgleich mit `model/bauplan/`: 30.12.2026, Version `1798678366-4070`, Bauteile identisch. Das frühere Artefakt wurde am 29.12.2026 gelöscht und aus dieser Sicherung neu angelegt, alte Links gehen nicht mehr.
- `model/bauplan/` ist eine Sicherung des Bauplans, maßgeblich ist das Artefakt. Nie an zwei Stellen gleichzeitig am Modell arbeiten.
- **Stil (Wunsch des Nutzers):** klare Kanten, leicht entschärft, vertiefte Felder mit schrägen Flanken, überall dieselbe Formensprache, kompakt. Die Nahaufnahmen zählen: keine schmalen Restkanten, Stufen oder Spalte, Linien parallel zur Nachbarkante. Nichts darf wackeln, möglichst ohne Stützen drucken.
- Nach jeder Formänderung: Überschneidungen prüfen, Belastungstests neu rechnen, geänderte Druckdateien liefern und sagen, welche Platten neu sind.
- Ändern sich Beinlängen, Gelenkpunkte, Drehbereiche oder Massen, müssen `model/kinematics.json`, Netze, Drahtmodell, `sim/bob.xml`, `sim/bob_ref.py` und `firmware/lib/motion/geometry.h` nachgezogen werden, danach `sim/make_vectors.py`, `tools/gen_gestures.py` und `tools/ci.py`. Bei Klipsen, Radien oder Deckel nicht.

## Was im Paket liegt

| Pfad | Inhalt |
|---|---|
| `model/kinematics.json` | Maße, Grenzen, Massen, Beinzuordnung |
| `model/ui/horizont_vorlage.html` | **Lauffähige Vorlage**: künstlicher Horizont mit halbtransparentem 3D-Modell, WebGL ohne Bibliothek. Im Browser öffnen |
| `model/ui/bob_hud.glb` | Modell für Web-UI und Studio, 301 kB (178 kB gzip), Gelenkknoten `hip_LF`, `lift_LF`, `foot_LF`, `link_LF` usw. |
| `model/ui/bob_wire.h` | Drahtmodell je Glied für das ESP-Display (int16, 0,1 mm) |
| `model/cad/`, `model/step/` | Alle Druckteile und der zusammengebaute Roboter als STL und STEP |
| `druck/` | Fünf Druckplatten für den Bambu P1S |
| `docs/schaltplan.svg` | Schaltplan, auch in der README. Nicht von Hand ändern, sondern in `tools/gen_schematic.py` |
| `sim/bob.xml`, `sim/bob.urdf` | MuJoCo-Modell (geprüft) und URDF mit Massen, Gelenkgrenzen, Meshes |
| `sim/bob_ref.py` | Referenz: Kinematik, Gang, Hula, Einschalten, Ausschalten |
| `sim/run.py` | Prüft alle Bewegungen, mit `--view walk` live |
| `sim/reference_vectors.json` | Prüfwerte für die C++-Portierung |
| `sim/walker.py`, `sim/lab.py` | Laufkern mit Fußplanung (Referenz für `lib/motion/walker`) und Prüfstand mit Servomodell und Zufallswelten |
| `studio/` | Bewegungsstudio im Browser: Optimierer (CMA-ES), Vergleich, selbst fahren, Duell. Chat des Nutzers steht in `.tmp/studio/chat.jsonl`, mitlesen und antworten mit `studio/say.py`. Gespeicherte Gangarten in `studio/gaits/` |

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

**Augen-OLED:** 0,96 Zoll SSD1306, 128 × 64, 3V3. Steckt kopfüber, also Bild um 180° drehen. Im ersten gedruckten Rumpf sitzt das Modul zu tief: Augen ab Werk 5 Pixel nach oben (Konsole `eyeraise`). Im neuen Rumpf (Modul 1,5 mm höher) `eyeraise 0` einstellen und dann nach Augenmaß, die untersten 2 Pixelzeilen bleiben frei.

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
- Nicht benutzen: IO45/46 und IO9 (je nach Version Display oder IMU), IO17 und IO18 (auf V1.1 belegt). **IO42 ist nicht auf den Stiftleisten.** Noch frei: IO3 (Strapping, nur als Eingang), RXD und TXD.

**Strom:** zwei Zellen 18650 in Reihe (7,4 V) mit 2S-Schutzplatine HX-2S-A10 und Sicherung → ein Mini560 (5 V fest, 4 A dauerhaft, 5 A Spitze) nur für die acht Servos, dazu ein eigener Mini-360 auf 5,0 V nur für den Controller. Gemeinsame Masse. So startet der ESP nicht neu, wenn die Servos kurz viel Strom ziehen. Blockieren alle acht Servos gleichzeitig, reicht der Mini560 nicht.
- Zwischen Controller-Wandler und USB_5V sitzt eine Schottky-Diode 1N5819 (Ring zum Board), damit USB und Akku zusammen gesteckt sein dürfen.
- Unter 6,7 V Akkuspannung hält der Mini560 die 5 V nicht mehr sicher. Mit eigenem Messteiler am Akku: bei 7,0 V (3,5 V je Zelle) hinlegen und schlafen.
- Servos nie alle gleichzeitig anlaufen lassen. Beim Aktivieren Bein für Bein mit 60 ms Abstand.
- BAT ADC (IO4, Teiler 3:1) misst **nur** die 1-Zellen-Buchse am Board, nicht den Roboterakku. Ohne eigenen Messteiler zeigt die Telemetrie „EXT“ an und **keine erfundene Prozentzahl**. Option, noch nicht entschieden: Messteiler an IO3 (ADC1), höchstens 3,1 V bei 8,4 V Akku.
- Der Mini560 hat einen Enable-Pin (EN). An einem freien Pin (Vorschlag RXD, noch nicht entschieden) könnte die Firmware die Servos stromlos schalten. **Vorher am echten Modul messen**, welche Spannung am EN-Pin anliegt: mehr als 3,3 V darf der ESP-Pin nicht sehen, sonst Transistor dazwischen. Ohne diese Verbindung heißt „AUS“: PWM aus, Displays aus, Schlafmodus. Den Nutzer auf einen echten Schalter am Akku hinweisen.

## Kinematik

Koordinaten: **x vorn, y links, z oben**, Ursprung Körpermitte auf der Hüftebene. Jedes Bein hat zwei Antriebe:

- `hip_out` in Grad, **+ = vom Körper weg** (vorn nach vorn, hinten nach hinten)
- `lift` in Grad, **+ = Fuß nach unten**, der Körper steigt

Ein Parallelogramm hält den Fuß immer senkrecht, er braucht keinen eigenen Servo. Ein Bein hat nur zwei Freiheitsgrade: **Seitwärtslaufen ist nicht möglich**, und die Füße rutschen beim Laufen etwas. Das ist normal.

| Maß | Wert |
|---|---|
| Hüftachsen | x ±31, y ±31 mm |
| Hüfte bis Knie (radial) / Kniehöhe über Hüftebene | 24 / 8,8 mm |
| Oberschenkel Knie bis Knöchel | 48 mm |
| Knöchel bis Sohle (nach unten) | 17 mm |
| Sohlenmitte ab Knöchel | 6,46 mm radial, 6,4 mm vom Körper weg |
| Gewicht im Simulationsmodell | 448 g, davon zwei Zellen 18650 mit 92 g (gedruckte Teile geschätzt) |

`Bauchhöhe = 7,2 + 48 · sin(lift)`, tiefster Punkt (Hüftarme) 5 mm darunter.

| Grenzen | hart (Mechanik) | weich (Firmware) |
|---|---|---|
| hip_out | −18 … 60° | **−12 … 36°** |
| lift | −12 … 70° | **−2 … 65°** |
| Vorder- + Hinterbein derselben Seite nach innen | beide auf −18°: noch 4,5 mm Luft | zusammen höchstens **30°** als Reserve |

Unter etwa −3° liegt der Roboter auf den Hüftarmen auf. **Jede** Sollposition läuft durch `limit()`, ohne Ausnahme, auch aus Kalibrierung, Editor und Web.

Posen: Stand `lift 40`, Ruhe `lift 2`, Hüftmitte beim Laufen `hip_out 12`.

**Servomitte bei der Montage (Wunsch des Nutzers, 02.01.2027):** hip_out 0°, lift 0°. Hüftbügel rechtwinklig zum Rumpf, Unterseite und Füße ohne TPU-Sohlen flach auf dem Tisch. Der Heber braucht dadurch bis zu 65° Weg in eine Richtung, am echten Servo noch ungeprüft. Beide Seiten sind gespiegelt eingebaut, das Vorzeichen je Servo klärt die Kalibrierung.

### Gang und Referenzwerte aus der Simulation

Diagonalgang: RF+LR und LF+RR abwechselnd, Periode 0,9 s, Hüfthub ±24°, Schwungphase 35 %, Fuß hebt 7 mm (`FOOT_RAISE`). Mehr Fußhub bringt kein Tempo, aber mehr Wackeln. Lenken wie beim Panzerfahrzeug: linke und rechte Seite unterschiedlich weit. MuJoCo, 6 s, 0,18 N·m je Servo:

| Bewegung | Ergebnis |
|---|---|
| vorwärts | 533 mm (rund 89 mm/s), 3,5° größte Neigung |
| rückwärts | 530 mm |
| drehen am Ort | 291° nach links (rund 49°/s) |
| vorwärts mit Periode 1,4 s (Firmware ab Werk) | rund 61 mm/s |
| Hula-Kreis | 6° Neigung, bleibt am Platz |
| Füße berühren sich | nie |

Beim Laufen erreichen einzelne Servos kurz das angenommene Drehmomentlimit. Im Stand braucht ein Hebeservo rund 0,035 N·m. Am echten Roboter mit Periode 1,2 s beginnen und dann schneller werden. Die Simulation ist eine Schätzung, Reibung und Servos weichen ab.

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
Winken und Pfote geben gehen nur mit drei Beinen am Boden: BOB setzt sich vorher hin (Pose `sit` in `sim/gestures.json`).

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

- Ausdrücke: neutral, froh, sehr froh (Bögen), traurig, wütend, misstrauisch, erstaunt, verliebt (Herzen), müde, schlafend (nur geschlossene Augen), schwindelig (Spiralen), X-Augen, Zwinkern links/rechts, cool (Visier), Laden, Akku leer, Verbindung sucht.
- Immer aktiv: zufälliges Blinzeln (2–6 s), kleine Blicksprünge, Blick folgt dem Joystick und eilt der Bewegung etwa 150 ms voraus.
- Pixel leicht wandern lassen gegen Einbrennen.

### Gangarten und Charakter

- Die Firmware läuft mit `lib/motion/walker` (Port von `sim/walker.py`, Prüfwerte `sim/walker_vectors.json`). Gangarten ELEGANT, ZÜGIG, FLOTT, SPRINT kommen aus `studio/gaits/*.json`. Nach Änderungen dort `tools/gen_gaits.py` ausführen, nach Änderungen am Laufkern `sim/make_vectors.py`.
- Der Charakter (`sim/character.py`, `lib/motion/character`) legt sich nur über Körperhöhe, Neigung und Blick, nie über die Schritte: AUS, RUHIG, NEUGIERIG, FRÖHLICH, SCHÜCHTERN, Stärke 0–100 %.
- Handy: `{"c":"style","gait":id,"mood":id,"amount":0..1,"speed":0.3..1}`, jedes Feld einzeln möglich. Konsole: `style <gang> <charakter> [staerke] [tempo]`.
- FLOTT und SPRINT verlangen mehr Servotempo als die Firmware-Grenze von 300°/s zulässt. Werte erst nach der Messung echter Servos anpassen.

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
- Am Handy Ecken schräg abgeschnitten (8 px), auf dem AMOLED gerade Ecken, 1-px-Linien, feine Ticks. Orange sparsam: nur, was gerade aktiv ist.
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

**Verbindung:** Der Roboter macht ein eigenes WLAN `BOB-XXXX` (WPA2, Passwort beim ersten Start erzeugt und auf dem Display unter MEHR als Text) mit Captive Portal. Heim-WLAN optional, dann `bob.local`.

**WebSocket `/ws`:** Steuerung binär mit 25 Hz, der Rest JSON.
- Steuerpaket: `u8 typ, u8 seq, i8 vor, i8 drehen, i8 roll, i8 nick, u8 höhe, u8 tasten` (Bit 0: der rechte Stick dreht den Körper, statt ihn zu neigen). Nur das neueste zählt, keine Warteschlange.
- Telemetrie zum Handy mit 15 Hz: Zustand, Modus, 8 Winkel, Roll, Nick, RSSI, Fehler.
- Nur **ein** Handy steuert, weitere schauen zu und können die Übergabe anfragen.
- Alle Eingaben prüfen und begrenzen, auch Dateiuploads aus dem Studio.

### Display auf dem Roboter (280 × 456, Hochformat, LVGL)

Wunsch des Nutzers (27.12.2026): **ein aufgeräumter Status-Screen**, kein Wischen, Unterseiten nur als Taste und nur, wenn sie wirklich nötig sind. Keine Gesten und kein QR-Code am Display, das macht das Handy.

- **STATUS:** Drahtmodell als künstlicher Horizont (`bob_wire.h`), eine Zeile Klartext (was zu tun ist oder fehlt), Handy, WLAN, Gang, Charakter, Taste **EIN-/AUSSCHALTEN** (0,6 s halten)
- **MEHR:** Helligkeit, Bild drehen, WLAN-Name und Passwort als Text, Kalibrierstand, Version. Springt nach 60 s zurück

NOT-HALT ist immer an derselben Stelle erreichbar. Tasten mindestens 56 px hoch. Am PC-USB bleibt das Bild an, sonst nach 5 min gedimmt (noch lesbar), nach 30 min in Ruhe aus. Bewegung oder Berührung weckt. Statische Elemente leicht verschieben (AMOLED).

## Kalibrierung (Assistent am Handy)

1. **Roboter aufbocken**, Füße frei. Servohebel noch ohne Schrauben.
2. Alle Servos auf 1500 µs. Hebel so aufstecken, dass hip_out und lift 0° sind (Hüfte rechtwinklig, Unterseite und Füße ohne Sohlen flach auf dem Tisch).
3. Je Servo einzeln: Pin prüfen (zuckt das richtige Gelenk?), Richtung, Nullpunkt in 1°-Schritten, zweiter Punkt für den Maßstab.
4. Fahrt an die weichen Grenzen mit 30°/s, jederzeit abbrechbar. Danach Heber automatisch mit dem Lagesensor nachstellen (ohne Sohlen, flach auf dem Tisch).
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
python studio/server.py        # Bewegungsstudio: http://localhost:8090
```

## Regeln für guten Code hier

- Konstanten mit Einheit im Namen (`liftDeg`, `periodMs`). Maße kommen aus einer Datei `geometry.h`.
- Winkel mit Bedeutung (`hipOut`, `lift`) überall, Mikrosekunden nur in `lib/servo`.
- Keine blockierenden Aufrufe in Webserver-Callbacks.
- Nach jeder Phase Heap, PSRAM, größte Taskdauer und Bildrate melden.
- Keine Zugangsdaten ins Repo.

## Offen (beim Nutzer erfragen)

- ~~Board-Version V1 oder V1.1?~~ V1.1, per Testbild bestätigt (25.12.2026)
- Ein/Aus-Taster hinten, Ladebuchse und Messteiler am Akku: noch nicht entschieden (`docs/KONSTRUKTION.md`)
- Sind die Servos wie oben verdrahtet?
- Reale Servowerte: Pulsbereich und Geschwindigkeit (angenommen 500–2500 µs, 0,18 N·m)
- In welche Richtung soll das Display lesbar sein?
