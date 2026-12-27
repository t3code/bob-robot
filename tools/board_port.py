"""Findet den COM-Port des BOB-Boards über seine USB-Seriennummer (steht in board.local)."""
import sys
from pathlib import Path


def find_port(root):
    """Port-Name oder None. Fragt nur Windows ab und öffnet keinen Port."""
    from serial.tools import list_ports

    cfg = Path(root) / "board.local"
    if not cfg.exists():
        return None
    serial = cfg.read_text(encoding="utf-8").strip().upper()
    return next((p.device for p in list_ports.comports() if serial and (p.serial_number or "").upper() == serial), None)


def open_board(root, timeout=0.05):
    """Öffnet die Konsole des BOB-Boards. DTR und RTS bleiben aus, sonst startet der Chip neu oder landet im Flash-Modus."""
    import serial

    s = serial.Serial(timeout=timeout, write_timeout=2)
    s.port = find_port(root)
    if not s.port:
        sys.exit("BOB-Board nicht gefunden.")
    s.baudrate = 115200
    s.dtr = s.rts = False
    s.open()
    if hasattr(s, "set_buffer_size"):
        s.set_buffer_size(rx_size=1 << 20)
    return s
