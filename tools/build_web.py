"""Baut die Handy-Oberfläche: alles in eine gzip-Datei plus 3D-Modell nach firmware/data/."""
import base64
import gzip
import sys
from pathlib import Path

import gen_gaits
import gen_gestures

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "web/src"
OUT = ROOT / "firmware/data"
MAX_TOTAL_KB = 250


def page():
    font = base64.b64encode((ROOT / "web/fonts/bob-mono.woff2").read_bytes()).decode()
    css = f'@font-face{{font-family:"BOB Mono";src:url(data:font/woff2;base64,{font}) format("woff2")}}\n'
    css += (ROOT / "web/tokens.css").read_text("utf-8") + (SRC / "app.css").read_text("utf-8")
    js = gen_gestures.web() + gen_gaits.web() + (SRC / "horizon.js").read_text("utf-8") + (SRC / "app.js").read_text("utf-8")
    html = (SRC / "index.html").read_text("utf-8")
    return html.replace("<!--CSS-->", f"<style>{css}</style>").replace("<!--JS-->", f"<script>\n'use strict';\n{js}</script>")


def files():
    return {"index.html": page().encode("utf-8"), "bob_hud.glb": (ROOT / "model/ui/bob_hud.glb").read_bytes()}


def main():
    OUT.mkdir(exist_ok=True)
    total = 0
    for name, data in files().items():
        packed = gzip.compress(data, 9, mtime=0)
        (OUT / f"{name}.gz").write_bytes(packed)
        total += len(packed)
        print(f"{name}: {len(data) / 1024:.0f} kB, gzip {len(packed) / 1024:.0f} kB")
    print(f"zusammen {total / 1024:.0f} kB von {MAX_TOTAL_KB} kB")
    return total > MAX_TOTAL_KB * 1024


if __name__ == "__main__":
    sys.exit(main())
