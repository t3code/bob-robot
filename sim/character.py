"""Charakter-Ebene: legt Leben über Stand und Gang, ohne die Schritte zu ändern.

Ausgabe ist nur eine kleine Körperhaltung (Höhe, Roll, Nick, Gier) und ein Blick für die Augen. Die Augen gehen voraus,
der Körper folgt über eine weiche Feder und schwingt nach. Reine Rechnung, damit sie 1:1 nach C++ passt.
"""
from math import cos, pi, sin

from bob_ref import clamp
from walker import smoother

# Im Stand hält er still und macht dann eine einzelne kleine Sache: umschauen, Gewicht verlagern oder einmal tief atmen.
# pause_s: so lange hält er etwa inne | look: Gier Grad, Nick-Neigung | move_s: so lange dreht er sich hin | shift: Gewicht
# verlagern, Grad | breath: Hub mm | posture: Höhe mm, Nase Grad | curve | bounce mm, swing Grad im Schritt | speed
MOODS = {
    "off": dict(pause_s=0.0, look_deg=0.0, look_pitch=0.0, move_s=1.0, shift_deg=0.0, breath_mm=0.0, posture_mm=0.0, posture_deg=0.0, curve=0.0, bounce_mm=0.0, swing_deg=0.0, speed=1.0),
    "calm": dict(pause_s=5.0, look_deg=9.0, look_pitch=0.0, move_s=1.5, shift_deg=2.5, breath_mm=3.5, posture_mm=0.0, posture_deg=0.0, curve=0.6, bounce_mm=0.0, swing_deg=0.0, speed=1.0),
    "curious": dict(pause_s=2.5, look_deg=11.0, look_pitch=0.0, move_s=1.0, shift_deg=3.0, breath_mm=3.5, posture_mm=0.5, posture_deg=1.0, curve=1.0, bounce_mm=0.3, swing_deg=0.3, speed=1.0),
    "happy": dict(pause_s=3.0, look_deg=10.0, look_pitch=1.0, move_s=0.9, shift_deg=3.5, breath_mm=4.0, posture_mm=0.5, posture_deg=1.5, curve=1.2, bounce_mm=1.2, swing_deg=1.2, speed=1.0),
    "shy": dict(pause_s=4.0, look_deg=9.0, look_pitch=-2.0, move_s=1.7, shift_deg=2.0, breath_mm=3.0, posture_mm=-4.0, posture_deg=-2.5, curve=0.5, bounce_mm=0.0, swing_deg=0.0, speed=0.7),
}
SPRING = 2 * pi * 1.8           # Nachschwingen: 1,8 Hz
DAMPING = 0.5
EYES_LEAD_S = 0.18
FADE_S = 0.5
LOOK_SHARE, SHIFT_SHARE = 0.6, 0.2      # der Rest ist Atmen
AGAIN = 0.3                     # so oft schaut er gleich noch zur anderen Seite
SETTLED = 0.1                   # Grad, mm: kleiner als ein Schritt des Servosignals


class Character:
    def __init__(self, seed=1):
        self.rng = seed
        self.fade = 0.0         # 0: Ebene aus, 1: voll da
        self.height = 0.0
        self.pos = [0.0, 0.0, 0.0]      # Roll, Nick, Gier
        self.vel = [0.0, 0.0, 0.0]
        self.wait = 2.0         # bis zum nächsten Wechsel zwischen Innehalten und Bewegen
        self.acting = self.again = False
        self.since, self.move = 0.0, 1.0
        self.goal = [0.0] * 4   # Roll, Nick, Gier, Höhe: dahin will er
        self.start = [0.0] * 4  # von hier fährt er los
        self.now = [0.0] * 4    # so weit ist der Körper
        self.gaze = (0.0, 0.0)  # links, oben: -1..1

    def _random(self):          # xorshift32, 0..1
        x = self.rng
        x ^= (x << 13) & 0xFFFFFFFF
        x ^= x >> 17
        x ^= (x << 5) & 0xFFFFFFFF
        self.rng = x
        return (x >> 8) / 16777216.0

    def _go(self, goal, move_s):
        self.start, self.goal, self.since, self.move = self.now, goal, 0.0, move_s

    def _look(self, m, side):
        roll = 2 * self._random() - 1
        pitch = 2 * self._random() - 1
        yaw = 0.5 + 0.5 * self._random()
        deg = m["look_deg"]
        self._go([deg * 0.25 * roll, m["look_pitch"] + deg * 0.3 * pitch, side * deg * yaw, 0.0], m["move_s"])

    def _next(self, m):
        """Wechselt zwischen Innehalten und einer kleinen Sache."""
        if self.acting and self.again:
            self.again = False
            self._look(m, -1.0 if self.goal[2] > 0 else 1.0)
            self.wait = self.move + 0.6 + 1.2 * self._random()
        elif self.acting:
            self.acting = False
            self._go([0.0] * 4, m["move_s"])
            self.wait = self.move + m["pause_s"] * (0.6 + 0.8 * self._random())
        else:
            self.acting = True
            kind = self._random()
            side = 1.0 if self._random() < 0.5 else -1.0
            if kind < LOOK_SHARE:
                self._look(m, side)
                self.again = self._random() < AGAIN
            elif kind < LOOK_SHARE + SHIFT_SHARE:
                self._go([side * m["shift_deg"], 0.0, side * m["shift_deg"], -1.0], 1.3 * m["move_s"])
            else:
                self._go([0.0, 0.0, 0.0, m["breath_mm"]], 1.3 * m["move_s"])
            self.wait = self.move + 0.6 + 1.2 * self._random()

    def quiet(self):
        return self.fade <= 0 and abs(self.height) < SETTLED and all(abs(a) < SETTLED for a in self.pos)

    def step(self, dt, mood, amount, walker, allowed=True):
        """allowed False (Geste, Hinlegen): die Ebene blendet sich aus. walker: Stand nach dem letzten Takt."""
        m = MOODS[mood]
        on = allowed and amount > 0 and mood != "off"
        self.fade = clamp(self.fade + (dt if on else -dt) / FADE_S, 0.0, 1.0)
        a = amount * smoother(self.fade)
        speed = min(1.0, abs(walker.v) + abs(walker.w))

        self.since += dt
        if on and walker.standing() and m["pause_s"] > 0:
            self.wait -= dt
            if self.wait <= 0:
                self._next(m)
        else:
            if any(self.goal):
                self._go([0.0] * 4, m["move_s"])
            self.acting = self.again = False
            self.wait = 0.5 * m["pause_s"]
        self.gaze = (clamp(self.goal[2] / 10.0, -1, 1) * self.fade, clamp((self.goal[1] + m["look_pitch"]) / 5.0, -1, 1) * self.fade)
        u = smoother((self.since - EYES_LEAD_S) / self.move)
        self.now = [s + (g - s) * u for s, g in zip(self.start, self.goal)]

        turn = 2 * pi * walker.phase
        target = (a * (self.now[0] - 3.0 * m["curve"] * walker.w * (0.3 + 0.7 * abs(walker.v))),
                  a * (self.now[1] + m["posture_deg"] * (1 - 0.7 * walker.walk) - 0.8 * m["curve"] * clamp(0.5 * walker.accel, -1, 1)),
                  a * (self.now[2] + 4.0 * m["curve"] * walker.w))
        for i in range(3):
            self.vel[i] += dt * (SPRING * SPRING * (target[i] - self.pos[i]) - 2 * DAMPING * SPRING * self.vel[i])
            self.pos[i] += dt * self.vel[i]
        self.height += clamp(a * m["posture_mm"] - self.height, -12 * dt, 12 * dt)
        height = self.height + a * (self.now[3] + m["bounce_mm"] * speed * cos(2 * turn))
        return height, self.pos[0] + a * m["swing_deg"] * walker.heading * speed * cos(turn), self.pos[1], self.pos[2]


class Performer:
    """Gang und Charakter zusammen, mit derselben Schnittstelle wie Walker (für Prüfstand und Studio)."""

    def __init__(self, walker, mood="calm", amount=1.0, seed=1):
        self.walker, self.character, self.mood, self.amount = walker, Character(seed), mood, amount

    def step(self, dt, v=0.0, w=0.0):
        body = self.character.step(dt, self.mood, self.amount, self.walker)
        k = 1 - (1 - MOODS[self.mood]["speed"]) * self.amount
        return self.walker.step(dt, v * k, w * k, 0.0, body)
