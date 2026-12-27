"""Referenz fuer Kinematik, Gang und Koerperbewegung des BOB.

Reine Funktionen ohne Hardware. Die Firmware portiert genau diese Rechnung nach C++,
`pio test -e native` vergleicht gegen sim/reference_vectors.json (erzeugt mit make_vectors.py).

Winkel: hip_out > 0 = Bein schwenkt vom Koerper weg (vorn nach vorn, hinten nach hinten).
        lift    > 0 = Fuss nach unten, Koerper hoeher. Alle Winkel in Grad, Laengen in mm.
Beine aus Sicht des Roboters: LF, RF, LR, RR.
"""
from math import sin, cos, asin, atan2, radians, degrees, hypot, pi

LEGS = ("LF", "RF", "LR", "RR")
FRONT = {"LF": 1, "RF": 1, "LR": -1, "RR": -1}   # +1 vorn
LEFT = {"LF": 1, "RF": -1, "LR": 1, "RR": -1}    # +1 links
HIP_XY, KNEE_R, THIGH, TOE_R, TOE_T = 31.0, 24.0, 48.0, 6.46, 6.4
KNEE_TO_BELLY, KNEE_TO_LOWEST, ANKLE_H = 9.8, 14.8, 17.0
HIP_MIN, HIP_MAX, LIFT_MIN, LIFT_MAX = -12.0, 36.0, -2.0, 65.0
PAIR_IN_MAX = 30.0        # vorn + hinten derselben Seite zusammen hoechstens so weit nach innen
STAND, REST, HIP_CENTER, STROKE, FOOT_RAISE, PERIOD = 40.0, 2.0, 12.0, 24.0, 7.0, 0.9   # FOOT_RAISE: mm, mehr hebt hoeher, wackelt aber staerker


def clamp(v, a, b):
    return max(a, min(b, v))


def limit(p):
    """Weiche Grenzen. p: {bein: (hip_out, lift)}"""
    q = {k: [clamp(h, HIP_MIN, HIP_MAX), clamp(l, LIFT_MIN, LIFT_MAX)] for k, (h, l) in p.items()}
    for f, r in (("LF", "LR"), ("RF", "RR")):
        over = -(q[f][0] + q[r][0]) - PAIR_IN_MAX
        if over > 0:
            q[f][0] += over / 2
            q[r][0] += over / 2
    return {k: tuple(v) for k, v in q.items()}


def foot(leg, hip_out, lift):
    """Sohlenmitte im Koerpersystem (x vorn, y links, z oben, Ursprung Huefebene Mitte)."""
    r = KNEE_R + THIGH * cos(radians(lift)) + TOE_R
    a = radians(hip_out)
    out = r * sin(a) + TOE_T * cos(a)          # vom Koerper weg, entlang x
    side = r * cos(a) - TOE_T * sin(a)
    z = 8.8 - THIGH * sin(radians(lift)) - ANKLE_H
    return FRONT[leg] * (HIP_XY + out), LEFT[leg] * (HIP_XY + side), z


def lowest_clearance(lift):
    """Abstand der Hueftarme zum Boden im ebenen Stand."""
    return ANKLE_H + THIGH * sin(radians(lift)) - KNEE_TO_LOWEST


def lift_for_drop(d):
    """Knie liegt d mm ueber dem Knoechel -> lift."""
    return degrees(asin(clamp(d / THIGH, sin(radians(LIFT_MIN)), sin(radians(LIFT_MAX)))))


def body_pose(height_lift=STAND, roll=0.0, pitch=0.0, yaw=0.0, hip=0.0):
    """Stand mit geneigtem Koerper. roll > 0: linke Seite hoch, pitch > 0: Nase hoch, yaw > 0: nach links drehen."""
    d0 = THIGH * sin(radians(height_lift))
    p = {}
    for k in LEGS:
        x, y, _ = foot(k, hip, height_lift)
        d = d0 + x * sin(radians(pitch)) + y * sin(radians(roll))
        # Koerper dreht nach links: Fuss wandert im Koerpersystem nach rechts herum
        h = hip - yaw * (-LEFT[k] * FRONT[k])
        p[k] = (h, lift_for_drop(d))
    return limit(p)


def _phase(leg, t, period):
    """Diagonalgang: RF+LR und LF+RR um eine halbe Periode versetzt."""
    return ((t / period) + (0.0 if leg in ("RF", "LR") else 0.5)) % 1.0


def _smooth(u):
    u = clamp(u, 0, 1)
    return u * u * (3 - 2 * u)


def gait(t, v=1.0, w=0.0, height=STAND, period=PERIOD, stroke=STROKE):
    """v: vor/zurueck -1..1, w: drehen -1..1 (> 0 nach links). Rueckgabe {bein: (hip_out, lift)}"""
    swing = lift_for_drop(THIGH * sin(radians(height)) - FOOT_RAISE)   # Knie sinkt relativ, der Fuss hebt um FOOT_RAISE
    p = {}
    for k in LEGS:
        amp = clamp(v - LEFT[k] * w, -1, 1) * stroke
        ph = _phase(k, t, period)
        if ph < 0.35:                                   # Schwungphase: 35 % der Periode
            u = ph / 0.35
            pos = -1 + 2 * _smooth((u - 0.25) / 0.5)
            up = _smooth(u / 0.25) * _smooth((1 - u) / 0.25)
        else:                                           # Stuetzphase
            pos = 1 - 2 * _smooth((ph - 0.35) / 0.65)
            up = 0.0
        moving = clamp(abs(amp) / 4.0, 0, 1)            # im Stand nicht trampeln
        p[k] = (HIP_CENTER + FRONT[k] * amp * pos, height - (height - swing) * up * moving)
    return limit(p)


def hula(t, dur=1.6, amp=6.0, height=STAND, turns=1):
    """Koerper kreist wie beim Hula-Hoop, weich ein- und ausgeblendet."""
    u = clamp(t / dur, 0, 1)
    a = amp * _smooth(u / 0.2) * _smooth((1 - u) / 0.2)
    ph = 2 * pi * turns * u
    return body_pose(height, roll=a * cos(ph), pitch=a * sin(ph), yaw=0.8 * a * sin(ph))


def _mix(a, b, u):
    return {k: tuple(x + (y - x) * u for x, y in zip(a[k], b[k])) for k in LEGS}


def power_on(t):
    """0..0.5 s Muskeln wecken, 0.5..1.7 s aufstehen mit Ueberschwinger, 1.9..3.5 s einmal Hula."""
    if t < 0.5:
        return body_pose(REST + 3 * sin(pi * t / 0.5))
    if t < 1.4:
        return _mix(body_pose(REST), body_pose(STAND + 5), _smooth((t - 0.5) / 0.9))
    if t < 1.7:
        return _mix(body_pose(STAND + 5), body_pose(STAND), _smooth((t - 1.4) / 0.3))
    if t < 1.9:
        return body_pose(STAND)
    return hula(t - 1.9)


def power_off(t):
    """Kleiner Seufzer nach oben, dann in zwei Stufen zusammensacken, am Ende Nase zuletzt."""
    a, b, c = body_pose(STAND), body_pose(STAND + 4), body_pose(18, pitch=2)
    if t < 0.4:
        return _mix(a, b, _smooth(t / 0.4))
    if t < 1.1:
        return _mix(b, c, _smooth((t - 0.4) / 0.7))
    if t < 1.4:
        return c
    return _mix(c, body_pose(REST), _smooth((t - 1.4) / 0.8))
