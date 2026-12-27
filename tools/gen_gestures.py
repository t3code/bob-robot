"""Erzeugt aus sim/gestures.json die Tabellen der Firmware und die Prüfwerte.  --check prüft nur."""
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "sim"))
import bob_ref as ref  # noqa: E402
import gestures as G  # noqa: E402

HEAD = "// Erzeugt von tools/gen_gestures.py aus sim/gestures.json, nicht von Hand ändern.\n"


def camel(name):
    return "".join(part.capitalize() for part in name.split("_"))


def expressions():
    names = list(G.EXPRESSIONS)
    return (HEAD + "#pragma once\n#include <cstdint>\n\nnamespace eyes {\n\n"
            "enum class Expression : uint8_t {\n" + "".join(f"  {camel(n)},\n" for n in names) + "};\n"
            f"constexpr int kExpressionCount = {len(names)};\n"
            "constexpr const char* kExpressionNames[kExpressionCount] = {\n" + "".join(f'    "{n}",\n' for n in names) + "};\n\n}  // namespace eyes\n")


def tables():
    out = [HEAD, '#include "gestures.h"\n\nnamespace brain {\nnamespace {\n\nusing E = eyes::Expression;\n']
    for name, g in G.GESTURES.items():
        out.append(f"constexpr GestureKey k{camel(name)}[] = {{")
        for k in g["keys"]:
            angles = ", ".join(str(round(a * 100)) for leg in ref.LEGS for a in k["pose"][leg])
            left, up = (round(100 * v) for v in k["look"])
            out.append(f"    {{{k['ms']}, {{{angles}}}, {str(k['linear']).lower()}, E::{camel(k['expression'])}, {left}, {up}}},")
        out.append("};")
    out.append("\n}  // namespace\n\nconst Gesture kGestures[] = {")
    for name, g in G.GESTURES.items():
        title = g["title"]
        out.append(f'    {{"{name}", "{title}", k{camel(name)}, {len(g["keys"])}}},')
    out.append(f"}};\nconst int kGestureCount = {len(G.GESTURES)};\n\n}}  // namespace brain\n")
    return "\n".join(out)


def vectors():
    data = {name: [[round(a, 4) for leg in ref.LEGS for a in G.pose(name, i * 0.07)[leg]] for i in range(int(G.duration(name) / 0.07) + 2)]
            for name in G.GESTURES}
    return json.dumps(dict(stepS=0.07, gestures=data))


def web():
    """Für die Handy-Oberfläche: Namen und Töne mit Zeitpunkt (Beginn des Schlüsselbilds)."""
    gestures = []
    for name, g in G.GESTURES.items():
        starts = [0] + [k["ms"] for k in g["keys"]]
        gestures.append([name, g["title"], [[t, *k["beep"]] for t, k in zip(starts, g["keys"]) if k["beep"]]])
    return ("const GESTURES = " + json.dumps(gestures, ensure_ascii=False) + ";\nconst EXPRESSIONS = "
            + json.dumps(list(G.EXPRESSIONS.items()), ensure_ascii=False) + ";\n")


FILES = {"firmware/lib/eyes/expressions.h": expressions, "firmware/lib/brain/gestures_data.cpp": tables, "sim/gesture_vectors.json": vectors}


def main():
    stale = []
    for path, make in FILES.items():
        target, text = ROOT / path, make()
        if target.exists() and target.read_text("utf-8") == text:
            continue
        stale.append(path)
        if "--check" not in sys.argv:
            target.write_text(text, "utf-8", newline="\n")
    print("veraltet: " + ", ".join(stale) if stale and "--check" in sys.argv else f"{len(G.GESTURES)} Gesten, {len(stale)} Dateien neu")
    return 1 if stale and "--check" in sys.argv else 0


if __name__ == "__main__":
    sys.exit(main())
