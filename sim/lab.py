"""Prüfstand: lässt eine Gangart in MuJoCo eine feste Strecke laufen und misst sie.

Anders als run.py mit nachgebildeten Servos (Drehmoment sinkt mit der Drehzahl, Verzögerung, grobe Schritte) und mit
zufällig veränderter Welt (Reibung, Gewicht, Schwerpunkt). Was hier gut ist, soll auch am echten BOB gut sein.
"""
import math
import os
import random
import sys
from pathlib import Path

import mujoco
import numpy as np

sys.path.insert(0, str(Path(__file__).parent))
import bob_ref as ref  # noqa: E402
from walker import Walker  # noqa: E402

DT, STEPS = 0.02, 10
MAX_SPEED_DEG_S = float(os.environ.get("BOB_SERVO", 300))       # nur für Versuche ändern, die Firmware begrenzt auf 300
if "BOB_HIP" in os.environ:                                     # ebenso: weiche Hüftgrenzen, z. B. "-16,52"
    ref.HIP_MIN, ref.HIP_MAX = map(float, os.environ["BOB_HIP"].split(","))
# (Name, Dauer in s, vor, drehen)
COURSE = [("stand", 0.3, 0, 0), ("vor", 3.4, 1, 0), ("halt", 1.6, 0, 0), ("dreh", 2.2, 0, 1), ("halt2", 1.2, 0, 0), ("zurück", 2.0, -1, 0), ("halt3", 1.0, 0, 0)]
NOMINAL = {"friction": 0.8, "mass": 1.1, "com": (0.0, 0.0), "damping": 0.0172, "torque": 0.18, "delay": 1, "grid": 0.35, "play": 1.0}


def world(seed):
    """Seed 0 ist die Normalwelt, sonst zufällig."""
    if seed == 0:
        return dict(NOMINAL)
    r = random.Random(seed)
    return {"friction": r.uniform(0.45, 1.0), "mass": r.uniform(1.0, 1.25), "com": (r.uniform(-6, 6), r.uniform(-4, 4)),
            "damping": r.uniform(0.014, 0.024), "torque": r.uniform(0.14, 0.2), "delay": r.choice((1, 2, 3)), "grid": r.uniform(0.2, 0.9), "play": r.uniform(0.5, 3.0)}


class OldGait:
    """Der bisherige Gang samt Rampen aus brain.cpp, zum Vergleich."""
    def __init__(self, period=1.4):
        self.t = self.v = self.w = self.blend = 0.0
        self.since, self.period = 9.0, period

    def step(self, dt, v, w):
        step = 2.5 * dt
        self.v += ref.clamp(v - self.v, -step, step)
        self.w += ref.clamp(w - self.w, -step, step)
        moving = abs(self.v) + abs(self.w) > 0.02
        self.since = 0.0 if moving else self.since + dt
        self.blend += ref.clamp((1.0 if self.since < 1.0 else 0.0) - self.blend, -dt / 0.4, dt / 0.4)
        if moving:
            self.t = (self.t + dt) % self.period
        return ref._mix(ref.body_pose(), ref.gait(self.t, self.v, self.w, period=self.period), self.blend)


class Bench:
    def __init__(self):
        self.m = mujoco.MjModel.from_xml_path(str(Path(__file__).parent / "bob.xml"))
        self.d = mujoco.MjData(self.m)
        m = self.m
        self.act = [m.actuator(f"{j}_{k}").id for k in ref.LEGS for j in ("hip", "lift")]
        self.dof = [m.joint(f"{j}_{k}").dofadr[0] for k in ref.LEGS for j in ("hip", "lift")]
        self.qpos = [m.joint(f"{j}_{k}").qposadr[0] for k in ref.LEGS for j in ("hip", "lift")]
        self.toe = [m.site(f"toe_{k}").id for k in ref.LEGS]
        self.shin = {m.geom(f"shin_{k}").id for k in ref.LEGS}
        self.hull = {i for i in range(m.ngeom) if m.geom(i).name.startswith("col_")}
        self.base = m.body("base").id
        self.keep = (m.body_mass.copy(), m.body_inertia.copy(), m.body_ipos.copy())

    def _apply(self, w):
        m = self.m
        m.body_mass[:], m.body_inertia[:], m.body_ipos[:] = self.keep
        m.body_mass[:] *= w["mass"]
        m.body_inertia[:] *= w["mass"]
        m.body_ipos[self.base, :2] += np.array(w["com"]) / 1000
        m.geom_friction[:, 0] = w["friction"]
        m.dof_damping[self.dof] = w["damping"]
        m.actuator_forcerange[:, 0], m.actuator_forcerange[:, 1] = -w["torque"], w["torque"]

    def run(self, gait, seed=0, record=False, course=COURSE):
        m, d, w = self.m, self.d, world(seed)
        self._apply(w)
        pose = gait.step(DT, 0, 0)
        self.reset(pose)
        now = [math.radians(a) for k in ref.LEGS for a in pose[k]]

        queue, sent = [now] * (w["delay"] + 1), [math.degrees(a) for a in now]
        targets = []
        rows, frames, clash, fell, overspeed, prev_toe = [], [], 0, False, 0.0, d.site_xpos[self.toe].copy()
        grid, loose = w["grid"], [math.degrees(a) for a in now]
        for index, (_, dur, v, turn) in enumerate(course):
            for _ in range(round(dur / DT)):
                pose = gait.step(DT, v, turn)
                want = [a for k in ref.LEGS for a in pose[k]]
                jump = max(abs(a - b) for a, b in zip(want, sent)) / DT
                overspeed = max(overspeed, jump)
                step = MAX_SPEED_DEG_S * DT
                before, sent = sent, [b + ref.clamp(a - b, -step, step) for a, b in zip(want, sent)]
                targets.append(sent)
                loose = [ref.clamp(o, a - w["play"] / 2, a + w["play"] / 2) for o, a in zip(loose, sent)]      # Getriebespiel
                queue.append([math.radians(round(a / grid) * grid) for a in loose])
                d.ctrl[self.act] = queue.pop(0)
                mujoco.mj_step(m, d, STEPS)
                toe = d.site_xpos[self.toe]
                down = toe[:, 2] < 0.0012
                slip = float((np.hypot(*(toe - prev_toe)[:, :2].T) * down).sum()) * 1000
                prev_toe = toe.copy()
                force, speed = d.actuator_force[self.act], d.qvel[self.dof]
                qw, qx, qy, qz = d.qpos[3:7]
                yaw = math.atan2(2 * (qw * qz + qx * qy), 1 - 2 * (qy * qy + qz * qz))
                pitch = -math.asin(ref.clamp(2 * (qw * qy - qz * qx), -1, 1))
                roll = math.atan2(2 * (qw * qx + qy * qz), 1 - 2 * (qx * qx + qy * qy))
                for c in range(d.ncon):
                    a, b = d.contact.geom1[c], d.contact.geom2[c]
                    clash += (a in self.shin and b in self.shin) or a in self.hull or b in self.hull
                work = float(np.maximum(force * speed, 0).sum()) + 6.0 * float((force ** 2).sum())   # Wärme im Motor zählt mit
                accel = max(abs(a - b) for a, b in zip(sent, before))
                rows.append((index, d.qpos[0] * 1000, d.qpos[1] * 1000, d.qpos[2] * 1000, yaw, math.degrees(roll), math.degrees(pitch),
                             slip, work, float((np.abs(force) > 0.97 * w["torque"]).mean()), float(toe[:, 2].max()) * 1000, accel, *d.qvel[:6], int(down.sum())))
                if record:
                    frames.append(self.frame())
                if 1 - 2 * (qx * qx + qy * qy) < 0.7 or not math.isfinite(d.qpos[0]):
                    fell = True
                    break
            if fell:
                break
        out = self._measure(np.array(rows), clash, fell, overspeed, w, course)
        if not fell:            # mittlere Beschleunigung der Gelenke, in 1000 °/s²: klein heißt fließend
            out["jerky"] = float(np.sqrt((np.diff(np.array(targets), 2, axis=0) ** 2).mean())) / DT ** 2 / 1000
        if record:
            out["frames"] = frames
        return out

    def frame(self):
        """Ort, Drehung (w x y z), acht Winkel in Reihenfolge LF RF LR RR, Bodenkontakt als Bits."""
        q, down = self.d.qpos, self.d.site_xpos[self.toe][:, 2] < 0.0012
        return ([round(float(x), 4) for x in q[:7]] + [round(math.degrees(float(q[i])), 1) for i in self.qpos]
                + [sum(1 << i for i in range(4) if down[i])])

    def reset(self, pose):
        d = self.d
        mujoco.mj_resetData(self.m, d)
        for k in ref.LEGS:
            h, a = map(math.radians, pose[k])
            for j, val in (("hip_", h), ("lift_", a), ("foot_", -a), ("link_", a)):
                d.joint(j + k).qpos[0] = val
        lift = math.radians(min(pose[k][1] for k in ref.LEGS))
        d.qpos[2] = (ref.ANKLE_H + ref.THIGH * math.sin(lift) - 8.8) / 1000 + 0.0006
        d.ctrl[self.act] = [math.radians(a) for k in ref.LEGS for a in pose[k]]
        mujoco.mj_step(self.m, d, 150)

    def _measure(self, r, clash, fell, overspeed, w, course):
        if fell or len(r) < 60:
            return {"ok": False, "fell": True, "speed": 0.0, "back": 0.0, "turn": 0.0}
        names = [c[0] for c in course]
        seg = {n: r[r[:, 0] == i] for i, n in enumerate(names)}
        go, back, turn = seg["vor"], seg["zurück"], seg["dreh"]
        steady, bsteady, tsteady = go[int(len(go) * .4):], back[int(len(back) * .45):], turn[int(len(turn) * .35):]

        def along(s):
            yaw = s[0, 4]
            return float((s[-1, 1] - s[0, 1]) * math.cos(yaw) + (s[-1, 2] - s[0, 2]) * math.sin(yaw)) / ((len(s) - 1) * DT)

        def wobble(s):
            return float(np.sqrt((s[:, 5] ** 2 + s[:, 6] ** 2).mean()))
        forward = steady[:, 12] * np.cos(steady[:, 4]) + steady[:, 13] * np.sin(steady[:, 4])
        forward = np.convolve(forward * 1000, np.ones(3) / 3, "valid")
        move = r[np.isin(r[:, 0], [names.index(n) for n in ("vor", "zurück", "dreh")])]
        halts = np.vstack([seg["halt"][:40], go[:40]])
        path = float(np.hypot(np.diff(r[:, 1]), np.diff(r[:, 2])).sum())
        acc = np.diff(steady[:, 14]) / DT
        rate = np.unwrap(np.append(tsteady[:, 4], 0))[:-1]
        weight = float(self.m.body_mass.sum()) * 9.81
        speed = along(steady)
        return {
            "ok": True, "fell": False, "speed": speed, "back": -along(bsteady),
            "turn": math.degrees(rate[-1] - rate[0]) / ((len(tsteady) - 1) * DT),
            "ripple": float(forward.std() / max(20.0, abs(speed))),
            "wobble": wobble(steady), "wobble_back": wobble(bsteady), "wobble_turn": wobble(tsteady),
            "tilt": float(np.hypot(r[:, 5], r[:, 6]).max()),
            "shake": float(np.sqrt((steady[:, 15:17] ** 2).sum(1).mean())) * 57.3,
            "bounce": float(steady[:, 3].std()), "impact": float(np.abs(acc).mean()),
            "drift": abs(math.degrees(math.atan2(math.sin(go[-1, 4] - go[0, 4]), math.cos(go[-1, 4] - go[0, 4])))),
            "stop_tilt": float(np.hypot(halts[:, 5] - halts[:, 5].mean(), halts[:, 6]).max()),
            "slip": float(move[:, 7].sum()) / max(100.0, path) * 1000 / 4,
            "cost": float(go[:, 8].mean()) / weight / max(0.02, speed / 1000),
            "sat": float(move[:, 9].mean()), "clear": float(np.percentile(steady[:, 10], 90)),
            "overspeed": overspeed, "clash": int(clash),
        }


class LiveDrive:
    """Derselbe Prüfstand in Echtzeit, Takt für Takt von außen gesteuert."""
    def __init__(self, gait):
        self.bench, self.gait = Bench(), gait
        self.bench._apply(world(0))
        pose = gait.step(DT, 0, 0)
        self.sent = [a for k in ref.LEGS for a in pose[k]]
        self.bench.reset(pose)

    def step(self, v, w):
        pose, b, limit = self.gait.step(DT, v, w), self.bench, MAX_SPEED_DEG_S * DT
        self.sent = [s + ref.clamp(a - s, -limit, limit) for a, s in zip((a for k in ref.LEGS for a in pose[k]), self.sent)]
        b.d.ctrl[b.act] = [math.radians(a) for a in self.sent]
        mujoco.mj_step(b.m, b.d, STEPS)
        return b.frame(), math.hypot(*b.d.qvel[:2]) * 1000


if __name__ == "__main__":
    import time
    bench = Bench()
    for name, make in (("bisher 1.4 s", OldGait), ("bisher 0.9 s", lambda: OldGait(0.9)), ("neu, Start", Walker)):
        for seed in (0, 3):
            t = time.time()
            print(name, seed, {k: round(v, 2) for k, v in bench.run(make(), seed).items()}, f"{time.time() - t:.2f} s")
