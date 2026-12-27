"""Schreibt Pruefwerte fuer die C++-Portierung: python sim/make_vectors.py"""
import json, os
import bob_ref as K
r = lambda p: {k: [round(float(a), 4), round(float(b), 4)] for k, (a, b) in p.items()}
v = dict(
    foot=[dict(leg=l, hip=h, lift=a, xyz=[round(c, 4) for c in K.foot(l, h, a)]) for l in K.LEGS for h in (-12, 0, 20, 36) for a in (0, 24, 40, 60)],
    gait=[dict(t=round(t * .05, 3), v=a, w=b, out=r(K.gait(t * .05, a, b))) for a, b in ((1, 0), (-1, 0), (0, 1), (.8, .3), (0, 0)) for t in range(17)],
    hula=[dict(t=round(t * .1, 2), out=r(K.hula(t * .1))) for t in range(17)],
    power_on=[dict(t=round(t * .1, 2), out=r(K.power_on(t * .1))) for t in range(38)],
    power_off=[dict(t=round(t * .1, 2), out=r(K.power_off(t * .1))) for t in range(26)],
    body_pose=[dict(roll=a, pitch=b, yaw=c, out=r(K.body_pose(roll=a, pitch=b, yaw=c))) for a, b, c in ((6, 0, 0), (0, 6, 0), (0, 0, 8), (-4, 5, -6))])
json.dump(v, open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "reference_vectors.json"), "w"))
print({k: len(x) for k, x in v.items()})
