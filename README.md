# BOB

BOB ist ein kleiner vierbeiniger Laufroboter für den Schreibtisch, zum Selberdrucken. Er hat acht Servos, OLED-Augen und ein Touchdisplay auf dem Rücken. Gesteuert wird er mit dem Handy im Browser, ohne App und ohne Internet: BOB macht sein eigenes WLAN auf.

![BOB von vier Seiten, 3D-Modell](docs/bob_aktueller_stand.png)

## Stand

**BOB ist noch in Arbeit und noch nicht als ganzer Roboter gelaufen.**

- **Auf dem Board getestet:** Display, Touch, Augen, Lagesensor, WLAN und Handy-Steuerung
- **Bisher nur simuliert:** Laufen, Drehen und alle 18 Gesten
- **Noch offen:** Test mit echten Servos, Ein/Aus-Taster, Ladebuchse, Akkumessung und eigenständiges Verhalten

Wer jetzt schon nachbaut, sollte mit Änderungen an Teilen und Firmware rechnen.

## Was BOB kann

- Vorwärts und rückwärts laufen, am Ort drehen, Körper neigen und heben
- 18 Gesten, zum Beispiel Winken, Hula, Liegestütze und Tanzen
- Augen mit vielen Ausdrücken, von verliebt bis schwindelig
- Bedienung am Handy oder direkt am Display
- NOT-HALT am Handy, am Display und per Taste. Reißt die Verbindung ab, bleibt er stehen.

![Handy-Steuerung mit zwei Sticks und künstlichem Horizont, hier mit simuliertem Roboter](docs/handy_steuerung.png)

## Nachbauen

| Hauptteil | Angabe |
|---|---|
| Controller | Waveshare ESP32-S3-Touch-AMOLED-1.64, Version V1.1 (V1 wird mitgebaut, ist aber ungetestet) |
| Servos | 8 × MF90 (Bauform MG90) |
| Augen | OLED 0,96 Zoll, SSD1306, 128 × 64, I2C |
| Akku | 2 × 18650 in Reihe, mit Schutzplatine HX-2S-A10 und Sicherung |
| Spannungswandler | Mini560 (5 V) für die Servos, Mini-360 (auf 5,0 V eingestellt) für den Controller |
| Diode | 1N5819 zwischen Mini-360 und Controller, Ring zum Board |
| Kugellager | 8 × F693ZZ |

1. **Drucken:** in PETG, die Sohlen in TPU. Fünf fertige Platten für den Bambu P1S in [druck/](druck/), einzelne Teile als STL in [model/cad/](model/cad/) und als STEP in [model/step/](model/step/)
2. **Zusammenbauen:** [Montageanleitung](docs/MONTAGE.md) mit Schraubenliste
3. **Firmware bauen und aufspielen:** [Einrichtung](docs/SETUP.md) (Windows)

Maße, Pins und Entscheidungen stehen in [docs/PROJEKTSTAND.md](docs/PROJEKTSTAND.md) und [CLAUDE.md](CLAUDE.md).

### Schaltplan

[![Schaltplan: Akku, Schutzplatine, zwei Spannungswandler, Controller, Augen-OLED und acht Servos](docs/schaltplan.svg)](docs/schaltplan.svg)

Zum Vergrößern anklicken. Der Augen-Anschluss ist am Board getestet, der Rest ist geplant und noch nicht zusammen in Betrieb. Gestrichelt ist, was noch nicht entschieden ist: Hauptschalter und Ladebuchse. Auch der Wert der Sicherung steht noch nicht fest.

### Sicherheit

- **Akku:** Li-Ion-Zellen können bei Kurzschluss oder falscher Polung brennen. Lass Schutzplatine, Sicherung und Verdrahtung von jemandem mit Akku-Erfahrung prüfen.
- **Board:** Die Akkubuchse am Controller verträgt nur eine Zelle. Schließ dort nie die 7,4 V des Roboterakkus an.
- **Finger:** An den Beinen kann man sich klemmen. Kinder nur unter Aufsicht damit spielen lassen.

## Ohne Roboter ausprobieren

Nach der [Einrichtung](docs/SETUP.md) läuft die Handy-Steuerung auch mit einem simulierten BOB am PC. In Git Bash:

```
.tools/venv/Scripts/python.exe web/dev-server/server.py
```

Dann `http://localhost:8080` öffnen. Die Bewegungen in der Physiksimulation ansehen:

```
.tools/venv/Scripts/python.exe sim/run.py --view walk
```

## Was wo liegt

| Ordner | Inhalt |
|---|---|
| [firmware/](firmware/) | Firmware für den ESP32-S3 (PlatformIO, C++) |
| [web/](web/) | Handy-Steuerung und simulierter Roboter |
| [sim/](sim/) | MuJoCo-Simulation und Gesten |
| [model/](model/) | 3D-Modell, Maße und Quelldaten |
| [druck/](druck/) | Druckplatten |
| [docs/](docs/) | Montage, Einrichtung, Projektstand |

## Lizenz

[CC0 1.0](LICENSE): Nachbauen, verändern und verkaufen ist für alle Zwecke erlaubt, auch ohne Namensnennung. Ausgenommen sind die Schrift und die Bibliotheken, siehe [THIRD_PARTY.md](THIRD_PARTY.md).

---

*BOB is a 3D-printable four-legged desktop robot (ESP32-S3, 8 servos), controlled from a phone browser. Work in progress: walking is only tested in simulation so far. Documentation is in German. CC0 licensed.*
