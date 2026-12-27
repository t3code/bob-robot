"""Bildschirmfotos vom BOB-Display:  screenshot.py "page 1" 1 shot:telemetrie ...   -> .tmp/lcd-<name>.png

Befehle wie bei read_log.py, dazu shot:<name>. shot:<name>:mask schwärzt den QR-Code samt Passwort.
"""
import base64
import re
import struct
import sys
import time
import zlib
from pathlib import Path

from board_port import open_board

ROOT = Path(__file__).resolve().parent.parent


def png(path, w, h, rgb):
    raw = b"".join(b"\0" + rgb[y * w * 3:(y + 1) * w * 3] for y in range(h))
    chunk = lambda kind, body: struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
                     + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


def receive(s):
    """Breite, Höhe und Pixel oder None, wenn unterwegs etwas verloren ging."""
    s.reset_input_buffer()
    s.write(b"shot\n")
    raw, end = bytearray(), time.time() + 6
    while b"ENDSHOT" not in raw and time.time() < end:
        raw += s.read(max(1, s.in_waiting))
    log = raw.decode("ascii", "replace")
    head = re.search(r"SHOT (\d+) (\d+)", log)
    lines = re.findall(r"~([A-Za-z0-9+/=]+)~", log)
    if not head or any(len(line) % 4 for line in lines):
        return None
    w, h = map(int, head.groups())
    data = b"".join(map(base64.b64decode, lines))
    return (w, h, struct.unpack(f"<{w * h}H", data)) if len(data) == w * h * 2 else None


def shoot(s, name, mask):
    for attempt in range(3):
        result = receive(s)
        if result:
            break
        print("unvollständig, noch einmal", flush=True)
    else:
        sys.exit("Kein vollständiges Bild erhalten")
    w, h, px = result
    rgb = bytearray(b"".join(bytes(((p >> 11) * 255 // 31, (p >> 5 & 63) * 255 // 63, (p & 31) * 255 // 31)) for p in px))
    if mask:
        for y in range(60, 300):
            if y < 240 or y > 272:
                rgb[(y * w + 50) * 3:(y * w + 230) * 3] = b"\x50" * 540
    png(ROOT / f".tmp/lcd-{name}.png", w, h, bytes(rgb))
    print(f"lcd-{name}.png", flush=True)


with open_board(ROOT) as s:
    for item in sys.argv[1:]:
        if item.startswith("shot:"):
            _, name, *mask = item.split(":")
            shoot(s, name, bool(mask))
            continue
        try:
            time.sleep(float(item))
        except ValueError:
            s.write((item + "\n").encode())
            time.sleep(0.15)
