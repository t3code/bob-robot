"""App-Icon für den Startbildschirm: BOBs Augen in den Farben aus design/tokens.json, ohne Bildbibliothek."""
import functools
import json
import struct
import zlib
from pathlib import Path

COLORS = json.loads((Path(__file__).resolve().parent.parent / "design/tokens.json").read_text("utf-8"))["color"]


def rgb(name):
    return [int(COLORS[name][i:i + 2], 16) for i in (1, 3, 5)]


@functools.lru_cache
def png(size):
    back, front = rgb("background"), rgb("hud")
    half_w, half_h, radius = 0.105 * size, 0.16 * size, 0.06 * size  # ein Auge, innerhalb der sicheren Mitte für runde Icons

    def cover(x, y):  # Deckung eines Pixels über den Abstand zum abgerundeten Rechteck
        dx = abs(abs(x - size / 2) - 0.17 * size) - half_w + radius
        dy = abs(y - size / 2) - half_h + radius
        distance = (max(dx, 0) ** 2 + max(dy, 0) ** 2) ** 0.5 + min(max(dx, dy), 0) - radius
        return min(max(0.5 - distance, 0), 1)

    rows = bytearray()
    for y in range(size):
        rows.append(0)
        for x in range(size):
            c = cover(x + 0.5, y + 0.5)
            rows += bytes(round(b + (f - b) * c) for b, f in zip(back, front))
    chunk = lambda kind, data: struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(bytes(rows), 9)) + chunk(b"IEND", b""))


def manifest():
    icons = [{"src": f"icon-{s}.png", "sizes": f"{s}x{s}", "type": "image/png", "purpose": p} for s in (192, 512) for p in ("any", "maskable")]
    return json.dumps({"name": "BOB", "short_name": "BOB", "lang": "de", "start_url": "/", "display": "fullscreen",
                       "background_color": COLORS["background"], "theme_color": COLORS["background"], "icons": icons}).encode()
