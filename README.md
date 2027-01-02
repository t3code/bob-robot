# BOB

BOB ist ein kleiner vierbeiniger Laufroboter für den Schreibtisch, zum Selberdrucken. Er hat acht Servos, OLED-Augen und ein Touchdisplay auf dem Rücken. Gesteuert wird er mit dem Handy im Browser, ohne App-Store und ohne Internet: BOB macht sein eigenes WLAN auf.

![BOB von vier Seiten, 3D-Modell](docs/bob_modell.png)

## Stand (Januar 2027)

**Der erste BOB ist gebaut, steht auf und bewegt sich. Gelaufen ist er noch nicht.**

| | Stand |
|---|---|
| Display, Touch, Augen, Lagesensor, WLAN, Handy-Steuerung | läuft am echten BOB |
| Alle acht Servos, Kalibrierung, Ein- und Ausschalten | läuft am echten BOB |
| Aufstehen, Hula, Nicken, Warten im Stand | am echten BOB gesehen |
| Laufen und Drehen, die übrigen Gesten | nur in der Simulation geprüft |
| Hauptschalter, Ladebuchse, Wert der Sicherung, Akkuanzeige | noch offen |
| Eigenständiges Verhalten (Haustier, Tanz, Spiel) | geplant |

Druckteile und Firmware ändern sich noch. Einige Teile wurden nach dem ersten Druck verbessert, diese Fassungen sind noch nicht alle gedruckt und geprüft. Was das im Einzelnen ist, steht in [Konstruktion](docs/KONSTRUKTION.md#noch-nicht-am-gedruckten-teil-geprüft).

## Was BOB kann

- Vorwärts und rückwärts laufen, am Ort drehen, Körper neigen und heben
- 18 Gesten, zum Beispiel Winken, Hula, Liegestütze und Tanzen
- Vier Gangarten und vier Charaktere, von ruhig bis fröhlich
- Augen mit vielen Ausdrücken, von verliebt bis schwindelig
- Ein- und Ausschalten am Handy oder direkt am Display
- NOT-HALT am Handy, am Display und per Taste. Reißt die Verbindung ab, bleibt er stehen.

![Handy-Steuerung mit zwei Sticks und künstlichem Horizont, hier mit simuliertem Roboter](docs/handy_steuerung.png)

## Nachbauen

1. **Teile besorgen:** Liste unten
2. **Drucken:** fünf fertige Platten für den Bambu P1S in [druck/](druck/), Hinweise in [Konstruktion](docs/KONSTRUKTION.md#druck). Einzelne Teile als STL in [model/cad/](model/cad/) und als STEP in [model/step/](model/step/)
3. **Firmware aufspielen:** [Einrichtung](docs/SETUP.md) (Windows). Am besten vor dem Zusammenbau, denn die Servos müssen auf Mitte stehen, bevor die Hebel draufkommen.
4. **Zusammenbauen:** [Montageanleitung](docs/MONTAGE.md)
5. **Kalibrieren und einschalten:** [Erster Start](docs/KALIBRIERUNG.md)

### Teileliste

| Anzahl | Teil | Hinweis |
|---|---|---|
| 1 | Waveshare ESP32-S3-Touch-AMOLED-1.64 | Version V1.1. Für V1 wird die Firmware mitgebaut, ist dort aber ungetestet |
| 8 | Servo MF90 (Bauform MG90, 180°) | mit einarmigem Hebel, 21,7 mm. Andere MG90 können andere Maße haben |
| 1 | OLED 0,96 Zoll, SSD1306, 128 × 64, I2C | einfarbig, ohne gelben Streifen |
| 2 | Li-Ion-Zelle 18650 | in Reihe, 7,4 V |
| 1 | Schutzplatine HX-2S-A10 | 40,8 × 8 × 2,1 mm |
| 1 | Sicherung | Wert noch offen |
| 1 | Mini560, 5 V fest | nur für die Servos |
| 1 | Mini-360, auf 5,0 V eingestellt | nur für den Controller |
| 1 | Diode 1N5819 | zwischen Mini-360 und Controller, Ring zum Board |
| 8 | Kugellager F693ZZ | 3 × 8 × 4 mm mit Flansch |
| 8 | Passscheibe 3 × 5 × 0,5 mm | unter jedem Kugellager |
| | Blech, 0,3 mm | für die Akkukontakte |
| | Schrauben, Muttern, Einschmelzmuttern | [Liste in der Montageanleitung](docs/MONTAGE.md#schrauben-und-lager) |
| | PETG in Weiß, Schwarz, Orange und Dunkelgrau, etwas TPU | TPU nur für die Sohlen |

Dazu ein 2S-Ladegerät für Li-Ion (8,4 V), ein Lötkolben, Kleber und Heißkleber.

### Schaltplan

[![Schaltplan: Akku, Schutzplatine, zwei Spannungswandler, Controller, Augen-OLED und acht Servos](docs/schaltplan.svg)](docs/schaltplan.svg)

Zum Vergrößern anklicken. Gestrichelt ist, was noch nicht entschieden ist: Hauptschalter und Ladebuchse. Auch der Wert der Sicherung steht noch nicht fest. Strom und Temperatur der Wandler unter Dauerlast sind noch nicht gemessen.

### Sicherheit

- **Akku:** Li-Ion-Zellen können bei Kurzschluss oder falscher Polung brennen. Lass Schutzplatine, Sicherung und Verdrahtung von jemandem mit Akku-Erfahrung prüfen.
- **Board:** Die Akkubuchse am Controller verträgt nur eine Zelle. Schließ dort nie die 7,4 V des Roboterakkus an.
- **Finger:** An den Beinen kann man sich klemmen. Kinder nur unter Aufsicht damit spielen lassen.
- **Aus heißt nicht stromlos:** Nach dem Ausschalten am Handy liegt der Akku weiter an. Solange der Hauptschalter fehlt, die Zellen nach dem Spielen herausnehmen.

## Ohne Roboter ausprobieren

Nach der [Einrichtung](docs/SETUP.md) (ohne Aufspielen) geht alles auch am PC. Befehle in Git Bash:

| Was | Befehl |
|---|---|
| Handy-Steuerung mit simuliertem BOB, dann `http://localhost:8080` | `.tools/venv/Scripts/python.exe web/dev-server/server.py` |
| Bewegung in der Physiksimulation ansehen | `.tools/venv/Scripts/python.exe sim/run.py --view walk` |
| Bewegungsstudio: Gangarten suchen und vergleichen, dann `http://localhost:8090` | `.tools/venv/Scripts/python.exe studio/server.py` |

## Was wo liegt

| Ordner | Inhalt |
|---|---|
| [firmware/](firmware/) | Firmware für den ESP32-S3 (PlatformIO, C++) |
| [web/](web/) | Handy-Steuerung und simulierter Roboter |
| [sim/](sim/) | MuJoCo-Simulation, Laufkern, Gesten und Prüfwerte |
| [studio/](studio/) | Bewegungsstudio und gespeicherte Gangarten |
| [model/](model/) | Maße, STL, STEP und der Bauplan des 3D-Modells |
| [druck/](druck/) | Druckplatten |
| [design/](design/) | Farben für Handy und Display |
| [tools/](tools/) | Bauen, Prüfen, Aufspielen |
| [docs/](docs/) | Anleitungen und Bilder |

| Anleitung | Wofür |
|---|---|
| [MONTAGE](docs/MONTAGE.md) | Schrauben, Verdrahtung, Zusammenbau |
| [SETUP](docs/SETUP.md) | Werkzeuge einrichten, Firmware bauen und aufspielen |
| [KALIBRIERUNG](docs/KALIBRIERUNG.md) | Erster Start, Servos einstellen, Hilfe bei Problemen |
| [KONSTRUKTION](docs/KONSTRUKTION.md) | Druck, Maße, Belastungstests, offene Punkte |
| [ENTWICKLUNG](docs/ENTWICKLUNG.md) | Erkenntnisse zu Board, Display, Servos und WLAN |

Die Firmware entsteht mit Claude Code. [CLAUDE.md](CLAUDE.md) ist die Arbeitsanweisung dafür und zugleich die ausführlichste technische Beschreibung: Kinematik, Grenzwerte, Protokoll und Plan.

## Lizenz

[CC0 1.0](LICENSE): Nachbauen, verändern und verkaufen ist für alle Zwecke erlaubt, auch ohne Namensnennung. Ausgenommen sind die Schrift und die Bibliotheken, siehe [THIRD_PARTY.md](THIRD_PARTY.md).

---

*BOB is a 3D-printable four-legged desktop robot (ESP32-S3, 8 servos), controlled from a phone browser. The first one is built, stands up and performs gestures; walking is only tested in simulation so far. Documentation is in German. CC0 licensed.*
