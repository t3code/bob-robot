"""Gesten aus gestures.json: auflösen in Schlüsselbilder mit acht Winkeln und auswerten.

Die Firmware bekommt genau diese aufgelösten Schlüsselbilder (tools/gen_gestures.py), auf 0,01 Grad gerundet.
"""
import json
from math import cos, pi, sin
from pathlib import Path

import bob_ref as ref

SOURCE = json.loads((Path(__file__).parent / "gestures.json").read_text("utf-8"))
EXPRESSIONS = SOURCE["expressions"]
CIRCLE_KEYS_PER_TURN = 16
MAX_SPEED_DEG_S = 290   # die Firmware begrenzt auf 300


def _body(b):
    return ref.body_pose(b.get("h", ref.STAND), b.get("r", 0), b.get("p", 0), b.get("y", 0), b.get("hip", 0))


def _flatten(keys):
    for k in keys:
        if "repeat" in k:
            for _ in range(k["repeat"]):
                yield from _flatten(k["keys"])
        elif "circle" in k:
            c = k["circle"]
            n = CIRCLE_KEYS_PER_TURN * c["turns"]
            for i in range(1, n + 1):
                u = i / n
                a = c["amp"] * ref._smooth(u / 0.2) * ref._smooth((1 - u) / 0.2)
                w = 2 * pi * c["turns"] * u
                key = {"dt": c["dur"] / n, "ease": "linear", "b": {"r": a * cos(w), "p": a * sin(w), "y": 0.8 * a * sin(w)},
                       "look": [-0.7 * sin(w), 0.5 * cos(w)]}
                yield {**{x: k[x] for x in ("e", "beep") if x in k and i == 1}, **key}
        else:
            yield k


def resolve(gesture):
    """Liste: ms (Ende), pose {bein: (hip, lift)}, linear, expression, look (links, oben), beep"""
    t, expression, look, out = 0.0, "neutral", [0, 0], []
    for k in _flatten(gesture["keys"]):
        t += k["dt"]
        expression, look = k.get("e", expression), k.get("look", look)
        pose = ref.limit({**_body(k.get("b", {})), **{leg: tuple(a) for leg, a in {**(SOURCE["poses"][k["pose"]] if "pose" in k else {}), **k.get("legs", {})}.items()}})
        pose = {leg: tuple(round(a, 2) for a in pose[leg]) for leg in ref.LEGS}
        out.append(dict(ms=round(t * 1000), pose=pose, linear=k.get("ease") == "linear", expression=expression, look=look, beep=k.get("beep")))
    stand = {leg: (0.0, ref.STAND) for leg in ref.LEGS}
    assert all(abs(a - b) < 0.02 for leg in ref.LEGS for a, b in zip(out[-1]["pose"][leg], stand[leg])), f"{gesture['id']} endet nicht im Stand"
    assert out[-1]["expression"] == "neutral" and expression in EXPRESSIONS, gesture["id"]
    return out


GESTURES = {g["id"]: dict(title=g["title"], keys=resolve(g)) for g in SOURCE["gestures"]}


def duration(name):
    return GESTURES[name]["keys"][-1]["ms"] / 1000


def pose(name, t):
    start, before = 0.0, ref.body_pose(ref.STAND)
    for k in GESTURES[name]["keys"]:
        end = k["ms"] / 1000
        if t < end:
            u = ref.clamp((t - start) / (end - start), 0, 1)
            return ref.limit(ref._mix(before, k["pose"], u if k["linear"] else ref._smooth(u)))
        start, before = end, k["pose"]
    return before


def top_speed(name):
    """Schnellste Bewegung eines Gelenks in Grad/s, abgetastet mit 50 Hz."""
    n = int(duration(name) * 50) + 1
    poses = [pose(name, i / 50) for i in range(n + 1)]
    return max(abs(b[leg][j] - a[leg][j]) * 50 for a, b in zip(poses, poses[1:]) for leg in ref.LEGS for j in (0, 1))
