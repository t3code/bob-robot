"""Charakter-Ebene: legt Leben über Stand und Gang, ohne die Schritte zu ändern.

Ausgabe ist nur eine kleine Körperhaltung (Höhe, Roll, Nick, Gier) und ein Blick für die Augen. Die Augen gehen voraus,
der Körper folgt über eine weiche Feder und schwingt nach. Reine Rechnung, damit sie 1:1 nach C++ passt.
"""
from math import cos, pi, sin

from bob_ref import clamp

# breath: Hub mm, Dauer s | posture: Höhe mm, Nase Grad | look: alle s, Gier Grad, Nick-Neigung | curve | bounce mm, swing Grad im Schritt | speed
MOODS = {
    "off": dict(breath_mm=0.0, breath_s=4.0, posture_mm=0.0, posture_deg=0.0, look_s=0.0, look_deg=0.0, look_pitch=0.0, curve=0.0, bounce_mm=0.0, swing_deg=0.0, speed=1.0),
    "calm": dict(breath_mm=0.8, breath_s=4.5, posture_mm=0.0, posture_deg=0.0, look_s=9.0, look_deg=4.0, look_pitch=0.0, curve=0.6, bounce_mm=0.0, swing_deg=0.0, speed=1.0),
    "curious": dict(breath_mm=0.9, breath_s=3.4, posture_mm=1.0, posture_deg=1.0, look_s=3.5, look_deg=8.0, look_pitch=0.0, curve=1.0, bounce_mm=0.3, swing_deg=0.3, speed=1.0),
    "happy": dict(breath_mm=1.2, breath_s=2.6, posture_mm=2.0, posture_deg=1.5, look_s=5.0, look_deg=6.0, look_pitch=1.0, curve=1.2, bounce_mm=1.2, swing_deg=1.2, speed=1.0),
    "shy": dict(breath_mm=0.7, breath_s=3.8, posture_mm=-4.0, posture_deg=-2.5, look_s=6.0, look_deg=5.0, look_pitch=-2.0, curve=0.5, bounce_mm=0.0, swing_deg=0.0, speed=0.7),
}
SPRING = 2 * pi * 1.8           # Nachschwingen: 1,8 Hz
DAMPING = 0.5
EYES_LEAD_S = 0.18
FADE_S = 0.35
SETTLED = 0.02


class Character:
    def __init__(self, seed=1):
        self.rng = seed
        self.fade = 0.0         # 0: Ebene aus, 1: voll da
        self.breath = 0.0       # Phase 0..1
        self.height = 0.0
        self.pos = [0.0, 0.0, 0.0]      # Roll, Nick, Gier
        self.vel = [0.0, 0.0, 0.0]
        self.wait = 2.0         # bis zum nächsten Umschauen
        self.hold = 0.0         # so lange schaut er noch
        self.since = 0.0
        self.look = [0.0, 0.0, 0.0]
        self.gaze = (0.0, 0.0)  # links, oben: -1..1

    def _random(self):          # xorshift32, 0..1
        x = self.rng
        x ^= (x << 13) & 0xFFFFFFFF
        x ^= x >> 17
        x ^= (x << 5) & 0xFFFFFFFF
        self.rng = x
        return (x >> 8) / 16777216.0

    def quiet(self):
        return self.fade <= 0 and abs(self.height) < SETTLED and all(abs(a) < SETTLED for a in self.pos)

    def step(self, dt, mood, amount, walker, allowed=True):
        """allowed False (Geste, Hinlegen): die Ebene blendet sich aus. walker: Stand nach dem letzten Takt."""
        m = MOODS[mood]
        on = allowed and amount > 0 and mood != "off"
        self.fade = clamp(self.fade + (dt if on else -dt) / FADE_S, 0.0, 1.0)
        a = amount * self.fade
        speed = min(1.0, abs(walker.v) + abs(walker.w))

        if on and walker.standing() and m["look_s"] > 0:
            if self.hold > 0:
                self.hold -= dt
                self.since += dt
                if self.hold <= 0:
                    self.look = [0.0, 0.0, 0.0]
                    self.wait = m["look_s"] * (0.5 + self._random())
            else:
                self.wait -= dt
                if self.wait <= 0:
                    side = 1.0 if self._random() < 0.5 else -1.0
                    self.look = [m["look_deg"] * 0.35 * (2 * self._random() - 1), m["look_pitch"] + 2.0 * (2 * self._random() - 1),
                                 side * m["look_deg"] * (0.5 + 0.5 * self._random())]
                    self.hold = 0.9 + 1.6 * self._random()
                    self.since = 0.0
        else:
            self.look = [0.0, 0.0, 0.0]
            self.hold, self.wait = 0.0, 0.5 * m["look_s"]
        self.gaze = (clamp(self.look[2] / 8.0, -1, 1) * self.fade, clamp((self.look[1] + m["look_pitch"]) / 5.0, -1, 1) * self.fade)
        follow = 1.0 if self.hold > 0 and self.since >= EYES_LEAD_S else 0.0

        self.breath = (self.breath + dt / m["breath_s"]) % 1.0
        turn = 2 * pi * walker.phase
        target = (a * (follow * self.look[0] - 3.0 * m["curve"] * walker.w * (0.3 + 0.7 * abs(walker.v))),
                  a * (follow * self.look[1] + m["posture_deg"] * (1 - 0.7 * walker.walk) - 0.8 * m["curve"] * clamp(0.5 * walker.accel, -1, 1)),
                  a * (follow * self.look[2] + 4.0 * m["curve"] * walker.w))
        for i in range(3):
            self.vel[i] += dt * (SPRING * SPRING * (target[i] - self.pos[i]) - 2 * DAMPING * SPRING * self.vel[i])
            self.pos[i] += dt * self.vel[i]
        self.height += clamp(a * m["posture_mm"] - self.height, -12 * dt, 12 * dt)
        height = self.height + a * (m["breath_mm"] * sin(2 * pi * self.breath) * (1 - walker.walk) + m["bounce_mm"] * speed * cos(2 * turn))
        return height, self.pos[0] + a * m["swing_deg"] * walker.heading * speed * cos(turn), self.pos[1], self.pos[2]


class Performer:
    """Gang und Charakter zusammen, mit derselben Schnittstelle wie Walker (für Prüfstand und Studio)."""

    def __init__(self, walker, mood="calm", amount=1.0, seed=1):
        self.walker, self.character, self.mood, self.amount = walker, Character(seed), mood, amount

    def step(self, dt, v=0.0, w=0.0):
        body = self.character.step(dt, self.mood, self.amount, self.walker)
        k = 1 - (1 - MOODS[self.mood]["speed"]) * self.amount
        return self.walker.step(dt, v * k, w * k, 0.0, body)
