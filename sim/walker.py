"""Laufkern mit Fußplanung. Reine Rechnung ohne Hardware und ohne numpy, damit er 1:1 nach C++ passt.

Unterschied zu bob_ref.gait(): Der Standfuß läuft gleichmäßig unter dem Körper durch (kein Pulsieren), der Schwungfuß
wird dorthin gesetzt, wo er für das momentane Tempo hingehört. Anfahren, Anhalten und Kurven entstehen daraus von
selbst, ohne dass Füße über den Boden geschoben werden.

Winkel in Grad, Längen in mm, Zeiten in s. Vorzeichen wie in bob_ref.
"""
from math import asin, atan2, cos, degrees, floor, hypot, pi, radians, sin

import bob_ref as ref

# name: (Start, Minimum, Maximum, Einheit, Gruppe, Beschriftung)
PARAMS = {
    "period": (0.9, 0.34, 1.4, "s", "Takt", "Schrittdauer"),
    "slow": (0.25, 0.0, 0.8, "", "Takt", "Langsamer bei wenig Tempo"),
    "duty": (0.62, 0.52, 0.76, "", "Takt", "Anteil am Boden"),
    "relax": (0.0, 0.0, 0.15, "", "Takt", "Mehr Bodenkontakt bei wenig Tempo"),
    "lag": (0.0, -0.25, 0.25, "", "Takt", "Versatz der hinteren Beine in Laufrichtung"),
    "stroke": (44.0, 20.0, 62.0, "mm", "Schritt", "Schrittlänge"),
    "raise": (8.0, 5.0, 15.0, "mm", "Schritt", "Fußhub"),
    "peak": (0.45, 0.25, 0.65, "", "Schritt", "Höchster Punkt"),
    "even": (0.0, 0.0, 1.0, "", "Schritt", "Gleichmäßiger Schwung"),
    "retract": (0.6, 0.0, 1.0, "", "Schritt", "Mitlaufen beim Aufsetzen"),
    "center": (12.0, 2.0, 18.0, "°", "Haltung", "Beine gespreizt"),
    "rake": (0.0, -5.0, 5.0, "mm", "Haltung", "Füße nach vorn versetzt"),
    "height": (40.0, 30.0, 52.0, "°", "Haltung", "Körperhöhe"),
    "bob": (0.0, -2.5, 2.5, "mm", "Körper", "Auf und ab"),
    "sway": (0.0, 0.0, 4.0, "°", "Körper", "Wiegen seitlich"),
    "sway_phase": (0.0, -0.5, 0.5, "", "Körper", "Wiegen: Zeitpunkt"),
    "nod": (0.0, 0.0, 4.0, "°", "Körper", "Wiegen längs"),
    "nod_phase": (0.0, -0.5, 0.5, "", "Körper", "Wiegen längs: Zeitpunkt"),
    "t_start": (0.6, 0.25, 1.2, "s", "Anfahren", "Anfahrzeit"),
    "t_stop": (0.45, 0.2, 0.7, "s", "Anfahren", "Bremszeit"),
    "lean": (1.5, 0.0, 6.0, "°", "Anfahren", "Vorlehnen"),
}
DEFAULT = {k: v[0] for k, v in PARAMS.items()}
STILL = 0.02                    # darunter gilt das Tempo als null
PLACED_MM = 1.5                 # so genau steht ein Fuß an seinem Platz
OFFSET = {"RF": 0.0, "LR": 0.0, "LF": 0.5, "RR": 0.5}


def smoother(u):
    u = ref.clamp(u, 0.0, 1.0)
    return u * u * u * (u * (6 * u - 15) + 10)


def reach(lift):
    return ref.KNEE_R + ref.THIGH * cos(radians(lift)) + ref.TOE_R


def out_mm(hip, lift):
    """Abstand der Sohlenmitte von der Hüftachse, vom Körper weg."""
    return reach(lift) * sin(radians(hip)) + ref.TOE_T * cos(radians(hip))


def hip_for(out, lift):
    r = reach(lift)
    return degrees(asin(ref.clamp(out / hypot(r, ref.TOE_T), -1, 1)) - atan2(ref.TOE_T, r))


def swing_path(u, x0, x1, v0, v1, even):
    """Von x0 nach x1 mit Anfangs- und Endgeschwindigkeit (je Schwungdauer). even 0: Polynom 5. Grades, ganz weich,
    Spitze 1,9-faches Durchschnittstempo. even 1: 3. Grades, Spitze nur 1,5-fach, der Servo schafft damit mehr Weg."""
    d, u3 = x1 - x0, u * u * u
    cubic = x0 + u * (v0 + u * ((3 * d - 2 * v0 - v1) + u * (v0 + v1 - 2 * d)))
    quintic = x0 + v0 * u + u3 * ((10 * d - 6 * v0 - 4 * v1) + u * ((-15 * d + 8 * v0 + 7 * v1) + u * (6 * d - 3 * v0 - 3 * v1)))
    return quintic + even * (cubic - quintic)


class Walker:
    def __init__(self, params=None):
        self.p = {**DEFAULT, **(params or {})}
        self.goal = None
        self.phase = 0.0
        self.v = self.w = self.v_raw = self.w_raw = 0.0
        self.accel = 0.0
        self.heading = 0.0                                  # 1 vorwärts, -1 rückwärts, 0 am Ort drehen
        self.walk = 0.0                                     # 0 Stand, 1 Laufhaltung
        self.stepping = False
        home = out_mm(0.0, ref.STAND)
        self.foot = {k: ref.FRONT[k] * home for k in ref.LEGS}     # x je Fuß ab Hüftachse, vorn positiv
        self.start = dict(self.foot)
        self.lift_mm = {k: 0.0 for k in ref.LEGS}
        self.swinging = {k: False for k in ref.LEGS}

    def _speed(self, dt, v, w):
        p = self.p
        old = self.v
        for raw, soft, goal in (("v_raw", "v", v), ("w_raw", "w", w)):
            r, s = getattr(self, raw), getattr(self, soft)
            slower = abs(goal) < abs(r) or goal * r < 0
            t = p["t_stop"] if slower else p["t_start"]
            r += ref.clamp(goal - r, -dt / t, dt / t)
            s += (r - s) * min(1.0, dt / (0.22 * t))         # rundet beide Enden der Rampe ab
            if r == 0 and abs(s) < 0.004:
                s = 0.0
            setattr(self, raw, r)
            setattr(self, soft, s)
        self.accel += ((self.v - old) / dt - self.accel) * min(1.0, dt / 0.08)

    def change(self, params):
        """Andere Gangart, auch mitten im Laufen: die Werte gleiten hinüber."""
        self.goal = {**DEFAULT, **params}

    def standing(self):
        return self.walk <= 0 and not self.stepping

    def step(self, dt, v=0.0, w=0.0, raise_deg=0.0, body=(0.0, 0.0, 0.0, 0.0)):
        """Ein Takt (20 ms). v, w: -1..1. raise_deg: Körperhöhe als lift gegenüber dem normalen Stand.
        body: (Höhe mm, Roll, Nick, Gier in Grad), legt sich nur über die Haltung. Rückgabe {bein: (hip_out, lift)}"""
        p = self.p
        if self.goal:
            for name in p:
                p[name] += (self.goal[name] - p[name]) * min(1.0, dt / 0.25)
        self._speed(dt, ref.clamp(v, -1, 1), ref.clamp(w, -1, 1))
        speed = min(1.0, abs(self.v) + abs(self.w))
        moving = speed > STILL
        self.walk += ref.clamp((1.0 if moving else 0.0) - self.walk, -dt / 0.4, dt / 0.4)
        period = p["period"] * (1 + p["slow"] * (1 - speed))
        duty = min(0.8, p["duty"] + p["relax"] * (1 - speed))
        top = p["stroke"] / (p["duty"] * p["period"])             # mm/s des Körpers bei vollem Tempo

        # Rückwärts ist das Spiegelbild von vorwärts: Schrittfolge, Wiegen und Versatz drehen sich mit um.
        if moving:
            want = self.v / (abs(self.v) + abs(self.w))
            self.heading = self.heading + ref.clamp(want - self.heading, -dt / 0.4, dt / 0.4) if self.stepping else want

        height = ref.STAND + (p["height"] - ref.STAND) * smoother(self.walk) + raise_deg
        home = out_mm(p["center"] if moving else 0.0, height)
        side = {k: ref.clamp(self.v - ref.LEFT[k] * self.w, -1, 1) * top for k in ref.LEGS}
        goal = {k: ref.FRONT[k] * home + (p["rake"] * self.heading if moving else 0.0) + side[k] * duty * period / 2 for k in ref.LEGS}

        settled = not any(self.swinging.values()) and all(abs(self.foot[k] - goal[k]) < PLACED_MM for k in ref.LEGS)
        if moving:
            self.stepping = True
        elif settled:
            self.stepping, self.phase = False, 0.0
        if self.stepping:
            self.phase = (self.phase + dt / period) % 1.0

        for k in ref.LEGS:
            ph = (self.phase + OFFSET[k] + p["lag"] * (1 - ref.FRONT[k] * self.heading) / 2) % 1.0
            swing = self.stepping and ph < 1 - duty
            if swing and not moving and not self.swinging[k]:    # beim Anhalten hebt nur noch ab, wer falsch steht
                swing = ph <= 1.5 * dt / period and abs(self.foot[k] - goal[k]) >= PLACED_MM
            if swing and not self.swinging[k]:
                self.start[k] = self.foot[k]
            self.swinging[k] = swing
            if swing:
                u, time = ph / (1 - duty), (1 - duty) * period
                self.foot[k] = swing_path(u, self.start[k], goal[k], -side[k] * time * p["retract"], -side[k] * time * p["retract"], p["even"])
                far = ref.clamp(abs(goal[k] - self.start[k]) / 10.0, 0, 1)   # kein Trampeln, wenn der Fuß schon richtig steht
                self.lift_mm[k] = p["raise"] * far * (smoother(u / p["peak"]) if u < p["peak"] else smoother((1 - u) / (1 - p["peak"])))
            else:
                self.foot[k] -= side[k] * dt
                self.lift_mm[k] = 0.0

        turn = 2 * pi * self.phase
        roll = p["sway"] * self.heading * speed * cos(turn - 2 * pi * p["sway_phase"])
        pitch = p["nod"] * speed * cos(turn - 2 * pi * p["nod_phase"]) - p["lean"] * ref.clamp(self.accel * 0.6, -1, 1)
        roll, pitch = roll + body[1], pitch + body[2]
        drop = body[0] + ref.THIGH * sin(radians(height)) + p["bob"] * speed * cos(2 * turn)
        pose = {}
        for k in ref.LEGS:
            x = ref.FRONT[k] * ref.HIP_XY + self.foot[k]
            y = ref.LEFT[k] * (ref.HIP_XY + reach(height))
            lift = ref.lift_for_drop(drop + x * sin(radians(pitch)) + y * sin(radians(roll)) - self.lift_mm[k])
            pose[k] = (hip_for(ref.FRONT[k] * self.foot[k], lift) + body[3] * ref.LEFT[k] * ref.FRONT[k], lift)
        return ref.limit(pose)
