"""Erzeugt die Gangarten der Firmware und die Auswahl der Handy-Seite aus studio/gaits/*.json.

    .tools/venv/Scripts/python tools/gen_gaits.py [--check]
"""
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "sim"))
from walker import PARAMS  # noqa: E402

OUT = ROOT / "firmware/lib/motion/gaits_data.cpp"
# id, Titel, Datei im Studio, Beschreibung. Reihenfolge = Index in der Firmware, 0 gilt ab Werk und bei KIDS.
GAITS = [
    ("elegant", "ELEGANT", "Elegant", "Gleitet, ganz ruhig"),
    ("brisk", "ZÜGIG", "Zügig und schön", "Für jeden Tag, ruhig und etwas zügiger"),
    ("quick", "FLOTT", "Flott", "Schnell, noch sauber"),
    ("sprint", "SPRINT", "Sprint", "Vollgas, laut, braucht viel Akku"),
]
MOODS = [("off", "AUS"), ("calm", "RUHIG"), ("curious", "NEUGIERIG"), ("happy", "FRÖHLICH"), ("shy", "SCHÜCHTERN")]


def load(name):
    return json.loads((ROOT / f"studio/gaits/{name}.json").read_text("utf-8"))


def cpp():
    lines = ["// Erzeugt aus studio/gaits/*.json mit tools/gen_gaits.py. Nicht von Hand ändern.", '#include "gaits.h"', "", "namespace motion {", "",
             "const std::array<Gait, kGaitCount> kGaits = {{"]
    for gait_id, title, name, _ in GAITS:
        p = load(name)["params"]
        values = ", ".join(repr(float(p.get(k, v[0]))) + "f" for k, v in PARAMS.items())
        lines.append(f'    {{"{gait_id}", "{title}", {{{values}}}}},')
    titles = ", ".join(f'"{title}"' for _, title in MOODS)
    return "\n".join(lines + ["}};", "", f"const std::array<const char*, kMoodCount> kMoodTitles = {{{{{titles}}}}};", "", "}  // namespace motion", ""])


def web():
    gaits = [[i, title, text, round((load(name).get("proof") or load(name)["metrics"])["speed"])] for i, title, name, text in GAITS]
    return f"const GAITS={json.dumps(gaits, ensure_ascii=False)},MOODS={json.dumps([list(m) for m in MOODS], ensure_ascii=False)};\n"


if __name__ == "__main__":
    if "--check" in sys.argv:
        ok = OUT.exists() and OUT.read_text("utf-8") == cpp()
        print("Gangarten aktuell" if ok else "gaits_data.cpp ist veraltet: tools/gen_gaits.py ausführen")
        sys.exit(0 if ok else 1)
    OUT.write_text(cpp(), "utf-8", newline="\n")
    print(OUT)
