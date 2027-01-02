# Firmware einrichten und aufspielen (Windows)

## Einmal einrichten

Vorher nötig: Git mit Git Bash, Python 3.11, MSYS2 mit GCC in `C:/msys64/ucrt64/bin` (nur für die Logiktests) und Microsoft Edge (nur für den Test der Handy-Seite). Alle Befehle in Git Bash im Projektordner:

```
python -m venv .tools/venv
.tools/venv/Scripts/python.exe -m pip install -r tools/requirements.txt
.tools/venv/Scripts/python.exe tools/fetch_arduino_libs.py
```

Werkzeuge und Bibliotheken landen in `.tools/` im Projektordner, nicht im System.

## Aufspielen

1. Board per USB anschließen und seine Seriennummer anzeigen (Wert hinter `SER=`):

   ```
   .tools/venv/Scripts/python.exe -m serial.tools.list_ports -v
   ```

2. Diese Nummer als einzige Zeile in eine neue Datei `board.local` im Projektordner schreiben. Ohne sie verweigert der Upload, damit kein anderer ESP32 am PC überschrieben wird.
3. Webdateien erzeugen, dann Firmware und Webdateien aufspielen:

   ```
   .tools/venv/Scripts/python.exe tools/build_web.py
   .tools/venv/Scripts/python.exe tools/pio.py run -e bob_v11 -t upload
   .tools/venv/Scripts/python.exe tools/pio.py run -e bob_v11 -t uploadfs
   ```

`bob_v11` gilt für die Board-Version V1.1, `bob_v10` für V1 (ungetestet). V1.1 trägt den Versionsaufdruck rechts neben den Stiftleisten, V1 oben auf der Platine.

Ist BOB schon zusammengebaut, vor dem Aufspielen ausschalten und die Finger von den Beinen lassen: Das Board startet dabei neu.

Weiter geht es mit dem [ersten Start](KALIBRIERUNG.md).

## Nach eigenen Änderungen

```
.tools/venv/Scripts/python.exe tools/ci.py
```

Das erzeugt alle abgeleiteten Dateien, baut beide Firmware-Varianten und prüft Logik, Simulation und Handy-Seite. Dauert nach dem ersten Mal etwa zwei bis drei Minuten.

| Geändert | Danach ausführen |
|---|---|
| `sim/gestures.json` | `tools/gen_gestures.py` und `sim/make_vectors.py` |
| `studio/gaits/` | `tools/gen_gaits.py` |
| `sim/walker.py`, `sim/character.py`, `sim/bob_ref.py` | `sim/make_vectors.py`, dazu die C++-Fassung in `firmware/lib/motion` |
| `web/src/` | `tools/build_web.py` und `uploadfs` |
| `design/tokens.json` | `tools/gen_tokens.py` |
| Servopins in `firmware/src/board.h` | `tools/gen_schematic.py` |

Nicht in Git liegen `.tools/`, `.tmp/`, `.pio/`, `firmware/data/*.gz` (werden erzeugt) und `board.local`. WLAN-Passwort und Kalibrierung liegen nur auf dem Board.
