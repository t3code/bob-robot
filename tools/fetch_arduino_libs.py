"""Lädt die vorkompilierten Arduino-Bibliotheken und packt nur den ESP32-S3-Teil ohne Matter nach .tools/arduino-libs.

Grund: Das volle Paket hat bis zu 200 Zeichen lange Pfade. Im Projektordner überschreitet das die
Windows-Grenze von 260 Zeichen, und die Systemeinstellung dafür soll unangetastet bleiben.
Version passend zu platform.json der pioarduino-Plattform in firmware/platformio.ini halten.
"""
import shutil
import sys
import tarfile
import urllib.request
from pathlib import Path

URL = "https://github.com/espressif/arduino-esp32/releases/download/3.3.13/esp32-core-3.3.13-libs.tar.xz"
ROOT = Path(__file__).resolve().parent.parent
DEST = ROOT / ".tools/arduino-libs"
STAMP = DEST / ".source-url"


def wanted(rel):
    # Nur die Header weglassen: libespressif__esp_matter.a steht fest in der Linkerzeile.
    if rel.startswith("esp32s3/include/espressif__esp_matter/"):
        return False
    return "/" not in rel or rel.startswith("esp32s3/")


def main():
    if STAMP.exists() and STAMP.read_text() == URL:
        return 0
    archive = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / ".tmp/arduino-libs.tar.xz"
    if len(sys.argv) < 2:
        archive.parent.mkdir(exist_ok=True)
        print("Lade", URL, flush=True)
        urllib.request.urlretrieve(URL, archive)
    if DEST.exists():
        shutil.rmtree(DEST)
    DEST.mkdir(parents=True)
    with tarfile.open(archive) as tar:
        for member in tar:
            rel = member.name.partition("/")[2]
            if rel and wanted(rel):
                member.name = rel
                tar.extract(member, DEST, filter="data")
    STAMP.write_text(URL)
    if len(sys.argv) < 2:
        archive.unlink()
    return 0


if __name__ == "__main__":
    sys.exit(main())
