"""Zeichnet docs/schaltplan.svg. Die Servopins kommen aus firmware/src/board.h."""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BATT, SERVO5, CTRL5, GND, SIG, I2C, V33 = "#d62828", "#e8710a", "#8e44ad", "#30363d", "#1a7f37", "#0b72c4", "#b8860b"
INK, MUTED, OPEN = "#1b1f24", "#57606a", "#8c6d00"
out = []


def text(x, y, s, size=17, color=INK, anchor="start", bold=False):
    out.append(f'<text x="{x}" y="{y}" font-size="{size}" fill="{color}" text-anchor="{anchor}"'
               f'{" font-weight=" + chr(34) + "700" + chr(34) if bold else ""}>{s}</text>')


def wire(d, color, dash=False):
    out.append(f'<path d="{d}" fill="none" stroke="{color}" stroke-width="3.5" stroke-linejoin="round"'
               f'{" stroke-dasharray=" + chr(34) + "9 6" + chr(34) if dash else ""}/>')


def dot(x, y, color):
    out.append(f'<circle cx="{x}" cy="{y}" r="6" fill="{color}"/>')


def box(x, y, w, h, fill="#f6f8fa", stroke=INK, dash=False):
    out.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="8" fill="{fill}" stroke="{stroke}" stroke-width="2"'
               f'{" stroke-dasharray=" + chr(34) + "8 5" + chr(34) if dash else ""}/>')


def pin(x, y, label, side):
    """Anschlusspunkt am Rand, Beschriftung innen."""
    out.append(f'<circle cx="{x}" cy="{y}" r="5" fill="#fff" stroke="{INK}" stroke-width="2"/>')
    dx, anchor = {"l": (12, "start"), "r": (-12, "end")}[side]
    text(x + dx, y + 6, label, 16, anchor=anchor, bold=True)


def hop(x):
    """Bogen über eine senkrechte Leitung bei x, ohne Verbindung."""
    return f"H{x - 9} a9 9 0 0 1 18 0"


def power():
    box(40, 105, 300, 405)
    text(56, 132, "Akku 2 × 18650 in Reihe (7,4 V)", 17, bold=True)
    for y, name in ((190, "Zelle 1"), (350, "Zelle 2")):
        out.append(f'<rect x="110" y="{y}" width="110" height="90" rx="10" fill="#fff" stroke="{INK}" stroke-width="2"/>')
        text(165, y + 26, "+", 24, BATT, "middle", True)
        text(165, y + 52, name, 16, anchor="middle", bold=True)
        text(165, y + 78, "–", 24, GND, "middle", True)
    wire("M165 190 V160 H520", BATT)
    wire("M165 280 V350", BATT)
    wire("M165 315 H520", BATT)
    dot(165, 315, BATT)
    wire("M165 440 V475 H520", GND)
    text(350, 306, "Mitte (U-Blech)", 15, MUTED)
    out.append(f'<rect x="385" y="146" width="76" height="28" rx="4" fill="#fff" stroke="{BATT}" stroke-width="3"/>')
    wire("M385 160 H461", BATT)
    text(423, 134, "Sicherung", 16, anchor="middle", bold=True)
    text(423, 197, "Wert noch offen", 14, OPEN, "middle")

    box(520, 105, 180, 405)
    text(610, 235, "Schutzplatine", 17, anchor="middle", bold=True)
    text(610, 258, "HX-2S-A10", 16, MUTED, "middle")
    pin(520, 160, "B+", "l"), pin(520, 315, "BM", "l"), pin(520, 475, "B–", "l")
    pin(700, 160, "P+", "r"), pin(700, 475, "P–", "r")

    wire("M700 160 H880", BATT)
    wire("M930 160 H1080", BATT)
    out.append(f'<path d="M880 160 L926 138" stroke="{BATT}" stroke-width="3.5"/>')
    dot(880, 160, BATT), dot(930, 160, BATT)
    out.append(f'<rect x="858" y="126" width="94" height="50" rx="6" fill="none" stroke="{OPEN}" stroke-width="2" stroke-dasharray="8 5"/>')
    text(905, 113, "Hauptschalter", 16, anchor="middle", bold=True)
    text(905, 197, "noch offen", 14, OPEN, "middle")

    wire("M770 160 V270 M770 370 V475", OPEN, True)
    dot(770, 160, BATT), dot(770, 475, GND)
    box(728, 270, 160, 100, "#fffbe6", OPEN, True)
    text(808, 297, "Ladebuchse", 16, anchor="middle", bold=True)
    text(808, 320, "2S Li-Ion, 8,4 V, 1 A", 14, MUTED, "middle")
    text(808, 345, "noch offen", 14, OPEN, "middle")

    wire("M700 475 H1040 V225 H1080", GND)
    wire("M1040 445 H1080", GND)
    dot(1040, 445, GND)
    wire(f"M1000 160 V385 {hop(1040)} H1080", BATT)
    dot(1000, 160, BATT)

    box(1080, 105, 210, 165)
    text(1185, 187, "Mini560", 18, anchor="middle", bold=True)
    text(1185, 208, "5 V fest, nur Servos", 14, MUTED, "middle")
    text(1185, 258, "EN: frei lassen", 14, MUTED, "middle")
    pin(1080, 160, "IN+", "l"), pin(1080, 225, "IN–", "l"), pin(1290, 160, "OUT+", "r"), pin(1290, 225, "OUT–", "r")
    box(1080, 335, 210, 145)
    text(1185, 360, "Mini-360", 18, anchor="middle", bold=True)
    text(1185, 413, "auf 5,0 V einstellen,", 14, MUTED, "middle")
    text(1185, 431, "nur Controller", 14, MUTED, "middle")
    pin(1080, 385, "IN+", "l"), pin(1080, 445, "IN–", "l"), pin(1290, 385, "OUT+", "r"), pin(1290, 445, "OUT–", "r")

    # Controller: Masse innen herum, 5 V außen herum, so kreuzt sich nichts
    wire("M1290 445 H1315 V525 H880 V640", GND)
    wire("M1290 385 H1340 V575 H1135 M1095 575 H1010 V640", CTRL5)
    out.append(f'<path d="M1135 559 V591 L1099 575 Z" fill="{CTRL5}"/><path d="M1097 558 V592" stroke="{CTRL5}" stroke-width="5"/>')
    text(1040, 616, "Diode 1N5819, Ring zum Board", 16, bold=True)


def servos(pins):
    legs = (("LF", "vorn links"), ("RF", "vorn rechts"), ("LR", "hinten links"), ("RR", "hinten rechts"))
    top, step = 690, 72
    last = top + 7 * step
    wire(f"M1290 160 H1730 V{last - 14}", SERVO5)
    wire(f"M1290 225 H1690 V{last + 16}", GND)
    text(1400, 148, "5 V für alle acht Servos", 16, SERVO5, bold=True)
    text(1400, 249, "GND", 16, GND, bold=True)
    for i, gpio in enumerate(pins):
        y = top + i * step
        leg, where = legs[i // 2]
        wire(f"M1160 {y} H1400", SIG)
        wire(f"M1620 {y - 14} {hop(1690)} H1730", SERVO5)
        wire(f"M1620 {y + 16} H1690", GND)
        dot(1730, y - 14, SERVO5), dot(1690, y + 16, GND)
        box(1400, y - 31, 220, 62)
        text(1452, y - 4, f"{leg} {('Hüfte', 'Heben')[i % 2]}", 17, bold=True)
        text(1452, y + 18, where, 14, MUTED)
        pin(1160, y, f"IO{gpio}", "r"), pin(1400, y, "S", "l"), pin(1620, y - 14, "+", "r"), pin(1620, y + 16, "–", "r")
    text(1510, 642, "8 × Servo MF90", 18, anchor="middle", bold=True)


def controller():
    box(760, 640, 400, 610, "#eef6ff")
    text(945, 760, "Controller", 20, anchor="middle", bold=True)
    for k, line in enumerate(("Waveshare", "ESP32-S3-Touch-", "AMOLED-1.64", "Version V1.1")):
        text(945, 788 + 22 * k, line, 16, MUTED, "middle")
    for x, name in ((880, "GND"), (1010, "USB_5V")):
        out.append(f'<circle cx="{x}" cy="640" r="5" fill="#fff" stroke="{INK}" stroke-width="2"/>')
        text(x, 666, name, 16, anchor="middle", bold=True)
    text(945, 1060, "Frei lassen:", 15, anchor="middle", bold=True)
    text(945, 1082, "IO3, IO17, IO18, IO45,", 15, MUTED, "middle")
    text(945, 1102, "RXD, TXD, U_N, U_P", 15, MUTED, "middle")
    text(945, 1160, "USB-C nur zum Aufspielen", 15, MUTED, "middle")
    text(945, 1180, "und für die Konsole", 15, MUTED, "middle")

    box(130, 690, 250, 260)
    text(235, 805, "Augen-OLED", 18, anchor="middle", bold=True)
    text(235, 830, "0,96 Zoll, SSD1306", 15, MUTED, "middle")
    text(235, 852, "I2C, Adresse 0x3C", 15, MUTED, "middle")
    for y, oled, board, color in ((730, "VCC", "3V3", V33), (790, "GND", "GND", GND), (850, "SDA", "SDA (IO47)", I2C), (910, "SCL", "SCL (IO48)", I2C)):
        wire(f"M380 {y} H760", color)
        pin(380, y, oled, "r"), pin(760, y, board, "l")
    wire("M690 985 H760", BATT)
    out.append(f'<path d="M676 973 L700 997 M700 973 L676 997" stroke="{BATT}" stroke-width="5"/>')
    pin(760, 985, "VBAT", "l")
    text(664, 981, "Hier nichts anschließen!", 16, BATT, "end", True)
    text(664, 1002, "Verträgt nur 1 Zelle, nie 7,4 V", 14, MUTED, "end")


def legend():
    box(40, 1030, 660, 220, "#fff", "#d0d7de")
    for k, (color, name) in enumerate(((BATT, "Akku, 7,4 V"), (SERVO5, "5 V Servos"), (CTRL5, "5 V Controller"), (V33, "3,3 V"),
                                       (GND, "GND (Masse)"), (SIG, "Servosignal"), (I2C, "I2C-Daten"), (OPEN, "noch offen"))):
        x, y = 60 + 160 * (k % 4), 1062 + 30 * (k // 4)
        wire(f"M{x} {y} h26", color, color == OPEN)
        text(x + 34, y + 5, name, 14)
    for k, line in enumerate(("Punkt = verbunden, Bogen = kreuzt ohne Verbindung. Alle Massen hängen zusammen.",
                              "Servokabel meist: Orange = S, Rot = +, Braun = –. Am eigenen Servo prüfen.",
                              "Servos nie aus dem Board versorgen, weder aus 3V3 noch aus USB_5V.",
                              "Mini-360 vor dem Anschließen auf 5,0 V einstellen und nachmessen.",
                              "Lage der Pins ist nicht maßstäblich, nach dem Aufdruck am Teil gehen.")):
        text(60, 1132 + 25 * k, line, 15)


def main():
    source = (ROOT / "firmware/src/board.h").read_text(encoding="utf-8")
    pins = [int(p) for p in re.search(r"kDefaultServoPins\[8\] = \{([^}]*)\}", source)[1].split(",")]
    text(40, 48, "BOB: Schaltplan", 32, bold=True)
    text(40, 76, "Stand 31.12.2026. Links und rechts aus Sicht des Roboters. Akku, Wandler und Servos sind so geplant, aber noch nicht zusammen getestet.", 16, MUTED)
    power(), controller(), servos(pins), legend()
    svg = ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1780 1280" font-family="Segoe UI, Helvetica, Arial, sans-serif">\n'
           "<title>BOB: Schaltplan</title>\n" + '<rect width="1780" height="1280" fill="#fff"/>\n' + "\n".join(out) + "\n</svg>\n")
    (ROOT / "docs/schaltplan.svg").write_text(svg, encoding="utf-8", newline="\n")


if __name__ == "__main__":
    main()
