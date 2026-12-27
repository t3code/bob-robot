# BOB frisch einrichten (nach `git clone`, Windows)

Vorher nötig: Python 3.11, MSYS2 mit GCC in `C:/msys64/ucrt64/bin` (nur für die Logiktests), Microsoft Edge (nur für den Test der Handy-Seite). Befehle in Git Bash im Projektordner:

```
python -m venv .tools/venv
.tools/venv/Scripts/python.exe -m pip install -r tools/requirements.txt
.tools/venv/Scripts/python.exe tools/fetch_arduino_libs.py
.tools/venv/Scripts/python.exe tools/ci.py
```

Der letzte Befehl erzeugt die Webdateien, baut beide Firmware-Varianten und prüft alles.

**Aufspielen:** Die USB-Seriennummer des eigenen Boards als einzige Zeile in `board.local` schreiben. Ohne diese Datei verweigert der Upload, damit kein anderer ESP32 am PC überschrieben wird. Anzeigen mit `.tools/venv/Scripts/python.exe -m serial.tools.list_ports -v` (Wert hinter `SER=`).

```
.tools/venv/Scripts/python.exe tools/pio.py run -e bob_v11 -t upload
.tools/venv/Scripts/python.exe tools/pio.py run -e bob_v11 -t uploadfs
```

**Nicht in Git, mit Absicht:** `archiv/*.zip` (alter Stand, steht als erster Commit in der Historie), `.tools/`, `.tmp/`, `.pio/`, `firmware/data/*.gz` (werden erzeugt) und `board.local`. WLAN-Passwort und Kalibrierung liegen nur auf dem Board.

**3D-Modell:** `model/bauplan/` enthält alle Projektdateien des Artefakts, abgeglichen am 27.12.2026 (47 Dateien, byteidentisch). Mit dem Baukasten von 3D Builds daraus neu gebaut: Ansicht identisch, alle Druckteile stimmen mit `model/cad/` überein. Nach Änderungen im Browser neu abgleichen.
