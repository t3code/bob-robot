"""Wandelt ein PGM-Testbild in PNG, ganzzahlig vergrößert:  pgm_to_png.py in.pgm out.png [faktor]"""
import struct
import sys
import zlib
from pathlib import Path

magic, width, height, _, data = Path(sys.argv[1]).read_bytes().split(None, 4)
w, h, f = int(width), int(height), int(sys.argv[3]) if len(sys.argv) > 3 else 1
raw = b"".join((b"\0" + b"".join(bytes([v]) * f for v in data[y * w:(y + 1) * w])) * f for y in range(h))
chunk = lambda kind, body: struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))
Path(sys.argv[2]).write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w * f, h * f, 8, 0, 0, 0, 0))
                              + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))
