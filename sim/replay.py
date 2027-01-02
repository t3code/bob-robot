"""Spielt die Bewegung der C++-Firmware in MuJoCo ab und prüft sie.

Quelle ist .tmp/brain_trajectory.csv, geschrieben vom nativen Test test_brain (50 Hz: Abschnitt, 8 Winkel).
    python sim/replay.py
"""
import csv
import math
import sys
from itertools import groupby
from pathlib import Path

import mujoco

sys.path.insert(0, str(Path(__file__).parent))
import bob_ref as ref  # noqa: E402
from run import tiltdeg, yaw  # noqa: E402

HERE = Path(__file__).resolve().parent
LEGS = ("LF", "RF", "LR", "RR")
MAX_TILT_DEG, MAX_SIT_TILT_DEG = 15, 21   # beim Winken setzt er sich hin


def main():
    rows = [(r[0], [math.radians(float(x)) for x in r[1:]]) for r in csv.reader(open(HERE.parent / ".tmp/brain_trajectory.csv"))]
    m = mujoco.MjModel.from_xml_path(str(HERE / "bob.xml"))
    d = mujoco.MjData(m)
    act = [m.actuator(f"{j}_{leg}").id for leg in LEGS for j in ("hip", "lift")]
    first = rows[0][1]
    for i, leg in enumerate(LEGS):
        h, a = first[2 * i], first[2 * i + 1]
        for joint, v in (("hip_", h), ("lift_", a), ("foot_", -a), ("link_", a)):
            d.joint(joint + leg).qpos[0] = v
    d.qpos[2] = (ref.ANKLE_H + ref.THIGH * math.sin(first[1]) - 8.8) / 1000 + 0.0006
    d.ctrl[act] = first
    for _ in range(250):
        mujoco.mj_step(m, d)

    ok = True
    steps = round(0.02 / m.opt.timestep)
    for name, group in groupby(rows, key=lambda r: r[0]):
        start, last, turned, tilt, touch = d.qpos[:3].copy(), yaw(d), 0.0, 0.0, set()
        heading = math.radians(last)
        count = 0
        for _, target in group:
            count += 1
            d.ctrl[act] = target
            for _ in range(steps):
                mujoco.mj_step(m, d)
                now = yaw(d)
                turned += (now - last + 180) % 360 - 180
                last = now
                tilt = max(tilt, tiltdeg(d))
                for c in d.contact[: d.ncon]:
                    a, b = sorted((m.geom(c.geom1).name, m.geom(c.geom2).name))
                    if a.startswith("shin") and b.startswith("shin") and a[5:] != b[5:]:
                        touch.add((a, b))
        dx, dy = (d.qpos[:2] - start[:2]) * 1000
        ahead = dx * math.cos(heading) + dy * math.sin(heading)
        good = tilt < (MAX_SIT_TILT_DEG if name.startswith("wave") else MAX_TILT_DEG) and not touch
        ok &= good
        print(f"{'OK    ' if good else 'FEHLER'} {name:18} {count * 0.02:4.1f} s  vor {ahead:+7.1f} mm  gedreht {turned:+7.1f} Grad"
              f"  Neigung max {tilt:4.1f}  Hoehe {d.qpos[2] * 1000:4.1f} mm  Fusskontakt {sorted(touch) or 'nein'}")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
