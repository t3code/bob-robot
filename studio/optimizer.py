"""Bewertung und Suche: CMA-ES über die Parameter aus sim/walker.py, gerechnet in mehreren Prozessen."""
import math
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "sim"))
from lab import MAX_SPEED_DEG_S  # noqa: E402
from walker import DEFAULT, PARAMS  # noqa: E402

NAMES = list(PARAMS)
LOW = np.array([PARAMS[n][1] for n in NAMES])
SPAN = np.array([PARAMS[n][2] for n in NAMES]) - LOW
GOALS = {"tempo": "Tempo", "calm": "Ruhe", "flow": "Fluss", "grip": "Halt", "care": "Schonung"}
CHECK_WORLDS = [0, 101, 102, 103, 104, 105]     # feste Prüfwelten, damit Vergleiche fair sind

_bench = None


def init_worker():
    global _bench
    from lab import Bench
    if sys.platform == "win32":     # der Rechner soll dabei bedienbar bleiben
        import ctypes
        kernel = ctypes.windll.kernel32
        kernel.GetCurrentProcess.restype = ctypes.c_void_p
        kernel.SetPriorityClass(ctypes.c_void_p(kernel.GetCurrentProcess()), 0x4000)
    _bench = Bench()


def rollout(params, seed, record=False):
    """params None: der bisherige Gang."""
    from lab import OldGait
    from walker import Walker
    return _bench.run(OldGait() if params is None else Walker(params), seed, record)


def to_unit(params):
    return (np.array([params[n] for n in NAMES]) - LOW) / SPAN


def to_params(x):
    return {n: round(float(v), 4) for n, v in zip(NAMES, LOW + np.clip(x, 0, 1) * SPAN)}


def goals(m):
    """Fünf Noten von 0 bis 1 aus den Messwerten einer Fahrt, dazu Abzüge für alles, was nicht passieren darf."""
    if not m["ok"]:
        return {g: 0.0 for g in GOALS}, 100.0
    rush = max(0.0, m["overspeed"] - MAX_SPEED_DEG_S) / MAX_SPEED_DEG_S
    marks = {
        "tempo": 0.5 * min(1.6, max(0, m["speed"]) / 130) + 0.2 * min(1.6, max(0, m["back"]) / 130) + 0.3 * min(1.6, max(0, m["turn"]) / 75),
        "calm": math.exp(-((m["wobble"] + m["wobble_back"] + m["wobble_turn"]) / 9 + m["shake"] / 70 + m["bounce"] / 1.5) / 1.5),
        "flow": math.exp(-(m["ripple"] / 0.3 + m["stop_tilt"] / 5 + m["impact"] / 0.4 + m["jerky"] / 3) / 3.2),
        "grip": math.exp(-(m["slip"] / 500 + m["drift"] / 10) / 1.5),
        "care": math.exp(-(m["cost"] / 0.4 + m["sat"] / 0.05 + rush) / 2),
    }
    bad = 3.0 * m["clash"] + 4 * max(0.0, m["tilt"] - 8) + 5 * max(0.0, 7 - m["clear"]) + 40 * max(0.0, rush - 0.15)
    return marks, min(100.0, bad)


def score(runs, weights):
    """runs: Messwerte derselben Gangart in mehreren Welten. Der schlechteste Fall zählt mit 30 %."""
    total, each, marks = sum(weights.values()) or 1, [], []
    for m in runs:
        g, bad = goals(m)
        marks.append(g)
        each.append(100 * sum(weights[k] * g[k] for k in GOALS) / total - bad)
    return 0.7 * float(np.mean(each)) + 0.3 * min(each), {k: float(np.mean([g[k] for g in marks])) for k in GOALS}


class CMA:
    """Covariance Matrix Adaptation nach Hansen, Suchraum 0..1 je Parameter, größer ist besser."""

    def __init__(self, mean, sigma, population, rng):
        n = self.n = len(mean)
        self.mean, self.sigma, self.size, self.rng = np.array(mean, float), sigma, population, rng
        mu = population // 2
        w = np.log(mu + 0.5) - np.log(np.arange(1, mu + 1))
        self.w = w / w.sum()
        self.mueff = me = 1 / (self.w ** 2).sum()
        self.cc, self.cs = (4 + me / n) / (n + 4 + 2 * me / n), (me + 2) / (n + me + 5)
        self.c1 = 2 / ((n + 1.3) ** 2 + me)
        self.cmu = min(1 - self.c1, 2 * (me - 2 + 1 / me) / ((n + 2) ** 2 + me))
        self.damp = 1 + 2 * max(0, math.sqrt((me - 1) / (n + 1)) - 1) + self.cs
        self.chi = math.sqrt(n) * (1 - 1 / (4 * n) + 1 / (21 * n * n))
        self.pc, self.ps, self.C, self.count = np.zeros(n), np.zeros(n), np.eye(n), 0
        self._decompose()

    def _decompose(self):
        self.C = (self.C + self.C.T) / 2
        d, self.B = np.linalg.eigh(self.C)
        self.D = np.sqrt(np.maximum(d, 1e-14))

    def ask(self):
        z = self.rng.standard_normal((self.size, self.n))
        return np.clip(self.mean + self.sigma * (z * self.D) @ self.B.T, 0, 1)

    def tell(self, xs, scores):
        self.count += 1
        best = xs[np.argsort(-np.asarray(scores))[:len(self.w)]]
        old = self.mean
        self.mean = self.w @ best
        step = (self.mean - old) / self.sigma
        self.ps = (1 - self.cs) * self.ps + math.sqrt(self.cs * (2 - self.cs) * self.mueff) * (self.B @ ((self.B.T @ step) / self.D))
        norm = np.linalg.norm(self.ps)
        h = norm / math.sqrt(1 - (1 - self.cs) ** (2 * self.count)) < (1.4 + 2 / (self.n + 1)) * self.chi
        self.pc = (1 - self.cc) * self.pc + h * math.sqrt(self.cc * (2 - self.cc) * self.mueff) * step
        y = (best - old) / self.sigma
        self.C = ((1 - self.c1 - self.cmu) * self.C + self.c1 * (np.outer(self.pc, self.pc) + (1 - h) * self.cc * (2 - self.cc) * self.C)
                  + self.cmu * (y.T * self.w) @ y)
        self.sigma = float(np.clip(self.sigma * math.exp((self.cs / self.damp) * (norm / self.chi - 1)), 1e-4, 0.4))
        self._decompose()


assert set(DEFAULT) == set(NAMES)
