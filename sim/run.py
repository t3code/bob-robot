"""Simulation in MuJoCo.   pip install mujoco numpy
   python sim/run.py                 alle Bewegungen pruefen (Zahlen, ohne Fenster)
   python sim/run.py gestures        nur die Gesten
   python sim/run.py --view walk     live ansehen (walk, back, turn, hula, on, off, tilt)
"""
import sys, os, math
import numpy as np, mujoco
sys.path.insert(0, os.path.dirname(__file__))
import bob_ref as K
import gestures as G

HERE = os.path.dirname(os.path.abspath(__file__))
MOVES = {
    "walk": (6.0, lambda t: K.gait(t, 1, 0)), "back": (6.0, lambda t: K.gait(t, -1, 0)),
    "turn": (6.0, lambda t: K.gait(t, 0, 1)), "arc": (6.0, lambda t: K.gait(t, 0.8, 0.3)), "stepping_still": (3.0, lambda t: K.gait(t, 0, 0)), "hula": (1.8, lambda t: K.hula(t)),
    "tilt": (4.0, lambda t: K.body_pose(roll=6 * math.sin(t * 3), pitch=6 * math.sin(t * 2))),
    "on": (3.7, K.power_on), "off": (2.6, K.power_off),
}
BASIC = list(MOVES)
MOVES.update({g: (G.duration(g), lambda t, g=g: G.pose(g, t)) for g in G.GESTURES})
COM_SHIFTS_MM = [(0, 0), (6, -6), (-6, 6)]
SITTING, MAX_SIT_TILT_DEG = ("wave", "paw"), 21     # sie setzen sich absichtlich hin
MAX_GESTURE_TILT_DEG, MAX_GESTURE_DRIFT_MM, MAX_GESTURE_TURN_DEG = 16, 25, 15


def run(name, view=False, com_shift_mm=(0, 0)):
    m = mujoco.MjModel.from_xml_path(os.path.join(HERE, "bob.xml"))
    m.body("base").ipos[:2] += np.array(com_shift_mm) / 1000
    d = mujoco.MjData(m)
    dur, f = MOVES[name]
    aid = {(j, l): m.actuator(f"{j}_{l}").id for j in ("hip", "lift") for l in K.LEGS}

    def put(p):
        for l in K.LEGS:
            d.ctrl[aid["hip", l]] = math.radians(p[l][0]); d.ctrl[aid["lift", l]] = math.radians(p[l][1])
    p0 = f(0)
    for l in K.LEGS:
        h, a = map(math.radians, p0[l])
        for j, v in (("hip_", h), ("lift_", a), ("foot_", -a), ("link_", a)):
            d.joint(j + l).qpos[0] = v
    d.qpos[2] = (K.ANKLE_H + K.THIGH * math.sin(math.radians(min(p0[l][1] for l in K.LEGS))) - 8.8) / 1000 + 0.0006
    put(p0)
    for _ in range(250): mujoco.mj_step(m, d)
    x0 = d.qpos[:3].copy(); last = yaw(d); turned = 0.0; tilt = tq = 0; zmin = 9; touch = set(); belly = False; t0 = d.time

    def step():
        nonlocal tilt, tq, zmin, last, turned, belly
        t = d.time - t0
        if int(t / 0.02) != int((t - m.opt.timestep) / 0.02) or t == 0: put(f(min(t, dur)))   # 50 Hz wie das Servosignal
        mujoco.mj_step(m, d)
        y = yaw(d); turned += (y - last + 180) % 360 - 180; last = y
        tilt = max(tilt, tiltdeg(d)); tq = max(tq, np.sort(np.abs(d.actuator_force))[-1]); zmin = min(zmin, d.qpos[2])
        for c in d.contact[:d.ncon]:
            a, b = sorted((m.geom(c.geom1).name, m.geom(c.geom2).name))
            belly = belly or ("floor" in (a, b) and "col_" in a + b)
            if a.startswith("shin") and b.startswith("shin") and a[5:] != b[5:]: touch.add((a, b))
    if view:
        import time
        from mujoco import viewer
        with viewer.launch_passive(m, d) as v:
            while v.is_running():
                s = time.time(); step(); v.sync(); time.sleep(max(0, m.opt.timestep - (time.time() - s)))
                if d.time - t0 > dur + 1: t0 = d.time
        return
    n = int((dur + 0.4) / m.opt.timestep)
    for _ in range(n): step()
    dx = d.qpos[:3] - x0
    return dict(move=name, forward_mm=round(float(dx[0]) * 1000, 1), left_mm=round(float(dx[1]) * 1000, 1), yaw_deg=round(turned, 1), max_tilt_deg=round(tilt, 1), max_torque_Nm=round(float(tq), 3), end_height_mm=round(float(d.qpos[2]) * 1000, 1), feet_touch=sorted(touch), belly_touch=belly)


def yaw(d):
    w, x, y, z = d.qpos[3:7]; return math.degrees(math.atan2(2 * (w * z + x * y), 1 - 2 * (y * y + z * z)))


def tiltdeg(d):
    w, x, y, z = d.qpos[3:7]; return math.degrees(math.acos(max(-1, min(1, 1 - 2 * (x * x + y * y)))))


if __name__ == "__main__":
    if "--view" in sys.argv: run(sys.argv[sys.argv.index("--view") + 1], True)
    else:
        if "gestures" not in sys.argv:
            for k in BASIC: print(run(k))
        from concurrent.futures import ProcessPoolExecutor
        ok = True
        with ProcessPoolExecutor(min(6, os.cpu_count() or 1)) as pool:
            # Akku und Teile liegen am echten Roboter etwas anders: jede Geste muss auch mit verschobenem Schwerpunkt klappen.
            jobs = [(g, pool.submit(run, g, False, shift)) for g in G.GESTURES for shift in COM_SHIFTS_MM]
            for (_, job), shift in zip(jobs, COM_SHIFTS_MM * len(G.GESTURES)):
                r = job.result()
                speed, drift = G.top_speed(r["move"]), math.hypot(r["forward_mm"], r["left_mm"])
                good = r["max_tilt_deg"] < (MAX_SIT_TILT_DEG if r["move"] in SITTING else MAX_GESTURE_TILT_DEG) and drift < MAX_GESTURE_DRIFT_MM and abs(r["yaw_deg"]) < MAX_GESTURE_TURN_DEG and not r["feet_touch"] and not r["belly_touch"] and speed < G.MAX_SPEED_DEG_S
                ok &= good
                print(f"{'OK    ' if good else 'FEHLER'} {r['move']:12} {str(shift):8} {G.duration(r['move']):4.1f} s  Neigung {r['max_tilt_deg']:4.1f}  verschoben {drift:4.1f} mm  gedreht {r['yaw_deg']:+5.1f}  {speed:3.0f} Grad/s  Drehmoment {r['max_torque_Nm']:.2f}  Fusskontakt {r['feet_touch'] or 'nein'}  Bauch {'JA' if r['belly_touch'] else 'nein'}")
        sys.exit(0 if ok else 1)
