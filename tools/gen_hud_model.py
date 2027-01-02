"""Tauscht geänderte Teile in model/ui/bob_hud.glb aus (Handy-Ansicht und Bewegungsstudio).

Aufruf: python tools/gen_hud_model.py <ordner>
Im Ordner liegen STL-Dateien in den Achsen des jeweiligen Bauteils (cad.sh --stl F --body B, ohne --on-bed),
benannt nach dem Teil in main.asm: body, lid, bezel, visor_front, visor_rear, eyes, bracket_fr, bracket_fl, thigh_fr, thigh_fl.
Fehlende Dateien bleiben im Modell, wie sie sind. Braucht das Paket fast-simplification.
"""
import json
import struct
import sys
from pathlib import Path

import fast_simplification
import numpy as np

GLB = Path(__file__).resolve().parent.parent / "model/ui/bob_hud.glb"
SHELL, DARK, EDGE = 0, 1, 4
EDGE_DEG = 28

# Lage im Rumpf (CAD: x rechts, y hinten, z oben) aus body.part und lid.part: Nullpunkt, Spalten = Achsen des Teils
FLAT = np.eye(3)
FRONT = np.array([[1, 0, 0], [0, 0, -1], [0, 1, 0]])
REAR = np.array([[-1, 0, 0], [0, 0, 1], [0, 1, 0]])
EYES = np.array([[-1, 0, 0], [0, 0, -1], [0, -1, 0]])
CAD_TO_ROBOT = np.array([[0, -1, 0], [1, 0, 0], [0, 0, 1]])  # Firmware: x vorn, y links

# Datei: (Knoten, Stelle der Fläche im Netz, Farbe, Dreiecke, Nullpunkt, Achsen). None: Achsen des Knotens
# Weniger Dreiecke als hier verziehen die Form sichtbar (Rumpf unter 5500, Beingabel unter 1800)
PARTS = {
    "body": ("base", 0, SHELL, 6000, (0, 0, 0), FLAT),
    "lid": ("base", 2, SHELL, 2200, (0, 0, -1.2), FLAT),
    "bezel": ("base", 4, DARK, 1300, (0, 0, 31.8), FLAT),
    "visor_front": ("base", 8, DARK, 700, (0, -47.2, 13.4), FRONT),
    "visor_rear": ("base", 10, DARK, 700, (0, 47.2, 13.4), REAR),
    "eyes": ("base", 16, DARK, 500, (0, -46.1, 29.8), EYES),
    "bracket_fr": ("hip_LF", 0, SHELL, 1500, None, None),
    "bracket_fl": ("hip_RF", 0, SHELL, 1500, None, None),
    "thigh_fr": ("lift_LF", 0, DARK, 1900, None, None),
    "thigh_fl": ("lift_RF", 0, DARK, 1900, None, None),
}


def read_stl(path):
    raw = path.read_bytes()
    corners = np.frombuffer(raw[84:], np.dtype([("n", "<3f4"), ("v", "<9f4"), ("a", "<u2")]))["v"].reshape(-1, 3)
    points, index = np.unique(corners.round(4), axis=0, return_inverse=True)
    return points.astype(np.float32), index.reshape(-1, 3).astype(np.int32)


def feature_edges(points, faces):
    a, b, c = (points[faces[:, i]] for i in range(3))
    normal = np.cross(b - a, c - a)
    normal /= np.maximum(np.linalg.norm(normal, axis=1, keepdims=True), 1e-12)
    owners = {}
    for i, f in enumerate(faces):
        for j in range(3):
            owners.setdefault(tuple(sorted((int(f[j]), int(f[(j + 1) % 3])))), []).append(i)
    limit = np.cos(np.radians(EDGE_DEG))
    return np.array([e for e, o in owners.items() if len(o) != 2 or normal[o[0]] @ normal[o[1]] < limit], np.uint16)


def main():
    source, raw = Path(sys.argv[1]), GLB.read_bytes()
    size = struct.unpack("<I", raw[12:16])[0]
    glb, blob = json.loads(raw[20:20 + size]), raw[28 + size:]
    views = [blob[v.get("byteOffset", 0):v.get("byteOffset", 0) + v["byteLength"]] for v in glb["bufferViews"]]
    nodes = {n.get("name"): n for n in glb["nodes"]}

    for name, (node, slot, color, target, origin, axes) in PARTS.items():
        path = source / f"{name}.stl"
        if not path.exists():
            print(f"{name}: keine Datei, bleibt")
            continue
        points, faces = read_stl(path)
        for strength in np.arange(1, 7, 0.5):  # erst die flachen Stellen, sonst verziehen sich Fenster und Vertiefungen
            if len(faces) > target:
                points, faces = fast_simplification.simplify(points, faces, target_count=target, agg=strength)
        used, faces = np.unique(faces, return_inverse=True)
        points, faces = points[used].astype(float), faces.reshape(-1, 3)
        if axes is not None:
            points = (points @ axes.T + origin) @ CAD_TO_ROBOT.T
        points = (points / 1000).astype("<f4")
        solid, lines = glb["meshes"][nodes[node]["mesh"]]["primitives"][slot:slot + 2]
        assert lines["material"] == EDGE and lines["mode"] == 1, name
        solid["material"] = color
        edges = feature_edges(points, faces)
        for accessor, data, extra in ((solid["attributes"]["POSITION"], points, {"min": points.min(0).tolist(), "max": points.max(0).tolist()}),
                                      (solid["indices"], faces.astype("<u2").ravel(), {}), (lines["indices"], edges.astype("<u2").ravel(), {})):
            entry = glb["accessors"][accessor]
            entry.update(count=len(data), **extra)
            views[entry["bufferView"]] = data.tobytes()
        lines["attributes"]["POSITION"] = solid["attributes"]["POSITION"]
        print(f"{name}: {len(faces)} Dreiecke, {len(edges)} Kanten, {points.min(0) * 1000} bis {points.max(0) * 1000} mm")

    packed = b""
    for view, data in zip(glb["bufferViews"], views):
        view.update(byteOffset=len(packed), byteLength=len(data))
        packed += data + b"\0" * (-len(data) % 4)
    glb["buffers"][0]["byteLength"] = len(packed)
    text = json.dumps(glb, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    GLB.write_bytes(struct.pack("<4sII", b"glTF", 2, 28 + len(text) + len(packed)) + struct.pack("<I4s", len(text), b"JSON") + text
                    + struct.pack("<I4s", len(packed), b"BIN\0") + packed)
    print(f"{GLB.name}: {GLB.stat().st_size / 1000:.0f} kB")


if __name__ == "__main__":
    main()
