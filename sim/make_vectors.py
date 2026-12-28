"""Schreibt Pruefwerte fuer die C++-Portierung: python sim/make_vectors.py"""
import json, os
import bob_ref as K
from character import MOODS, Character
from walker import DEFAULT, Walker
r = lambda p: {k: [round(float(a), 4), round(float(b), 4)] for k, (a, b) in p.items()}
v = dict(
    foot=[dict(leg=l, hip=h, lift=a, xyz=[round(c, 4) for c in K.foot(l, h, a)]) for l in K.LEGS for h in (-12, 0, 20, 36) for a in (0, 24, 40, 60)],
    gait=[dict(t=round(t * .05, 3), v=a, w=b, out=r(K.gait(t * .05, a, b))) for a, b in ((1, 0), (-1, 0), (0, 1), (.8, .3), (0, 0)) for t in range(17)],
    hula=[dict(t=round(t * .1, 2), out=r(K.hula(t * .1))) for t in range(17)],
    power_on=[dict(t=round(t * .1, 2), out=r(K.power_on(t * .1))) for t in range(38)],
    power_off=[dict(t=round(t * .1, 2), out=r(K.power_off(t * .1))) for t in range(26)],
    body_pose=[dict(roll=a, pitch=b, yaw=c, out=r(K.body_pose(roll=a, pitch=b, yaw=c))) for a, b, c in ((6, 0, 0), (0, 6, 0), (0, 0, 8), (-4, 5, -6))])


def scenario():
    """Eine Fahrt mit allem: anfahren, Kurve, Gangwechsel im Lauf, rückwärts ohne Pause, drehen, anhalten, umschauen."""
    first = {**DEFAULT, "period": 1.1, "duty": 0.69, "lag": -0.19, "rake": 1.0, "sway": 0.8, "sway_phase": 0.2, "nod": 0.5, "nod_phase": -0.1, "bob": 0.6, "relax": 0.05, "even": 0.4}
    second = {**DEFAULT, "period": 0.55, "duty": 0.57, "stroke": 40.0, "center": 7.0, "height": 34.0}
    walker, character, rows = Walker(first), Character(7), []
    plan = [(5.0, 0, 0, "curious", 1.0), (2.5, 1, 0, "curious", 1.0), (1.5, 0.8, 0.3, "happy", 1.0), (2.0, 1, 0, "happy", 0.5), (2.0, -1, 0, "shy", 1.0), (1.5, 0, 1, "calm", 1.0), (4.0, 0, 0, "calm", 1.0), (1.0, 0, 0, "off", 1.0)]
    t = 0.0
    for part, (seconds, a, b, mood, amount) in enumerate(plan):
        if part == 3:
            walker.change(second)
        for _ in range(round(seconds / 0.02)):
            body = character.step(0.02, mood, amount, walker)
            pose = walker.step(0.02, a, b, 0.0, body)
            t += 0.02
            rows.append([part] + [round(x, 4) for k in K.LEGS for x in pose[k]] + [round(x, 4) for x in character.gaze])
    names = list(DEFAULT)
    return dict(names=names, first=[first[n] for n in names], second=[second[n] for n in names], plan=[list(p) for p in plan], moods=list(MOODS), rows=rows)


json.dump(scenario(), open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "walker_vectors.json"), "w"), separators=(",", ":"))
json.dump(v, open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "reference_vectors.json"), "w"))
print({k: len(x) for k, x in v.items()})
