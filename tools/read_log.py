"""Schickt Befehle an das BOB-Board und zeigt die Antworten:  python tools/read_log.py status "cal start" servos

Eine Zahl als Argument ist eine Pause in Sekunden. Ohne Argumente: status.
"""
import sys
import time
from pathlib import Path

from board_port import open_board


def show(s, seconds):
    end = time.time() + seconds
    while time.time() < end:
        sys.stdout.write(s.read(2048).decode("utf-8", "replace"))
        sys.stdout.flush()


with open_board(Path(__file__).resolve().parent.parent) as s:
    for item in sys.argv[1:] or ["status"]:
        try:
            show(s, float(item))
        except ValueError:
            print(f"> {item}")
            s.write((item + "\n").encode())
            show(s, 0.4)
