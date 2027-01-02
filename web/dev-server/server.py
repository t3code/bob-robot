"""Simulierter BOB für die Handy-Oberfläche, ohne Hardware:

    .tools/venv/Scripts/python web/dev-server/server.py          # http://localhost:8080
    .tools/venv/Scripts/python web/dev-server/server.py --lan    # auch für Handys im Heimnetz erreichbar

Spricht dasselbe Protokoll wie firmware/src/net_task.cpp und bewegt sich nach sim/walker.py und sim/character.py.
"""
import argparse
import asyncio
import json
import struct
import sys
import time
from http import HTTPStatus
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / "sim"), str(ROOT / "tools")]
import bob_ref as ref  # noqa: E402
import gestures  # noqa: E402
import build_web  # noqa: E402
import gen_gaits  # noqa: E402
from character import MOODS, Character  # noqa: E402
from walker import Walker  # noqa: E402
from websockets.asyncio.server import serve  # noqa: E402
from websockets.datastructures import Headers  # noqa: E402
from websockets.exceptions import ConnectionClosed  # noqa: E402
from websockets.http11 import Response  # noqa: E402

REST, WAKING, ACTIVE, SLEEPING = range(4)
M_OFF, _, M_ACTIVE, M_CALIBRATION, M_ESTOP = range(5)
JOINTS = [f"{leg.lower()}.{part}" for leg in ref.LEGS for part in ("hip", "lift")]
PINS = [1, 2, 5, 6, 7, 8, 15, 16]
DEADMAN_S = 0.4
GAIT_IDS = [g[0] for g in gen_gaits.GAITS]
MOOD_IDS = [m[0] for m in gen_gaits.MOODS]
assert MOOD_IDS == list(MOODS)


class Robot:
    def __init__(self, calibrated=True):
        self.state, self.mode, self.dry = REST, M_OFF, False
        self.pose = ref.body_pose(ref.REST)
        self.since = 0.0
        self.auto = (0, "")
        self.style = {"gait": "elegant", "mood": "calm", "amount": 1.0, "speed": 1.0}
        self.walker, self.character = Walker(self.gait()), Character()
        self.drive, self.drive_at, self.drive_count = (0.0,) * 6, -1e9, 0      # vor, drehen, roll, nick, Höhe, gier
        self.smooth = [0.0] * 4
        self.gesture, self.gesture_time = None, 0.0
        self.eyes, self.look = "auto", None
        self.clients, self.owner, self.next_id = {}, 0, 1
        self.calibration = {"version": 1, "joints": {
            name: {"pin": pin, "direction": 1, "trimDeg": 0.0, "usPerDeg": 11.1, "confirmed": calibrated}
            for name, pin in zip(JOINTS, PINS)}}

    def gait(self):
        return gen_gaits.load(gen_gaits.GAITS[GAIT_IDS.index(self.style["gait"])][2])["params"]

    def calibrated(self):
        return all(j["confirmed"] for j in self.calibration["joints"].values())

    def enter(self, state):
        self.state, self.since, self.gesture = state, 0.0, None

    def step(self, dt):
        self.since += dt
        if self.state == WAKING:
            self.pose = ref.power_on(self.since)
            if self.since >= 3.5:
                self.enter(ACTIVE)
        elif self.state == SLEEPING:
            self.pose = ref.power_off(self.since)
            if self.since >= 2.2:
                self.enter(REST)
                self.mode, self.dry = M_OFF, False
        elif self.state == ACTIVE:
            fresh = time.monotonic() - self.drive_at < DEADMAN_S
            v, w, *body = self.drive if fresh else (0.0,) * 6
            self.smooth = [a + (b - a) * min(1, dt * 6) for a, b in zip(self.smooth, body)]
            roll, pitch, height, yaw = self.smooth
            if self.gesture and (abs(v) + abs(w) > 0.3 or self.gesture_time > gestures.duration(self.gesture)):
                self.gesture = None
            if self.gesture:
                self.gesture_time += dt
                self.pose = gestures.pose(self.gesture, self.gesture_time)
                return
            mood, amount = self.style["mood"], self.style["amount"]
            up, r, p, y = self.character.step(dt, mood, amount, self.walker)
            speed = self.style["speed"] * (1 - (1 - MOODS[mood]["speed"]) * amount)
            self.pose = self.walker.step(dt, v * speed, w * speed, 12 * height, (up, r + 8 * roll, p + 8 * pitch, y + 12 * yaw))

    def telemetry(self, client, slow):
        roll, pitch, _, _ = self.smooth
        data = {"t": "s", "st": self.state, "m": self.mode, "dry": int(self.dry), "cal": int(self.calibrated()), "imu": 1,
                "r": round(8 * roll, 1), "p": round(8 * pitch, 1), "a": [round(a, 1) for leg in ref.LEGS for a in self.pose[leg]],
                "g": list(gestures.GESTURES).index(self.gesture) if self.gesture else -1, "gt": int(self.gesture_time * 1000),
                "gait": GAIT_IDS.index(self.style["gait"]), "mood": MOOD_IDS.index(self.style["mood"]), "amt": self.style["amount"], "spd": self.style["speed"],
                "me": 1 if client == self.owner else 0 if self.owner else 2}
        data["al"], data["alt"] = self.auto
        moving = self.state == ACTIVE and time.monotonic() - self.drive_at < DEADMAN_S
        data["mv"] = [round(a, 2) for a in self.drive[:2]] if moving else [0, 0]
        if slow:
            data.update(rssi=-48, up=int(time.monotonic()), heap=170, psram=8100, tick=310, jit=40, err=0, oled=1,
                        cl=len(self.clients))
        return json.dumps(data)

    def binary(self, client, data):
        if data and data[0] == 2 and len(data) <= 8:
            return data
        if len(data) == 8 and data[0] == 1 and client == self.owner:
            *axes, height, buttons = struct.unpack("<xx4b2B", data)
            v, w, side, pitch = (a / 127 for a in axes)
            self.drive = (v, w, 0.0 if buttons & 1 else side, pitch, (height - 128) / 127, -side if buttons & 1 else 0.0)
            self.drive_at = time.monotonic()
            self.drive_count += 1
        return None

    def note(self, text, error=False):
        return {"t": "note", "text": text, "error": error}

    def text(self, client, raw):
        """Rückgabe: Liste (Client, Nachricht)."""
        if raw == "stop":
            self.enter(REST)
            self.mode, self.dry = M_ESTOP, False
            return []
        d = json.loads(raw)
        c = d.get("c")
        if c == "take":
            if not self.owner:
                self.owner = client
            elif self.owner != client:
                return [(self.owner, {"t": "ask", "id": client}), (client, self.note("Anfrage gesendet"))]
            return []
        if client != self.owner:
            return [(client, self.note("Ein anderes Handy steuert", True))]
        if c == "give" and d["id"] in self.clients:
            self.owner = d["id"]
        elif c in ("on", "dry") and self.mode == M_OFF and self.state == REST:
            if c == "dry" or self.calibrated():
                self.dry, self.mode = c == "dry", M_ACTIVE
                self.enter(WAKING)
        elif c == "off":
            if self.mode == M_CALIBRATION:
                self.mode = M_OFF
            elif self.state == ACTIVE:
                self.enter(SLEEPING)
        elif c == "reset" and self.mode == M_ESTOP:
            self.mode, self.pose = M_OFF, ref.body_pose(ref.REST)
        elif c == "gesture":
            if self.state != ACTIVE:
                return [(client, self.note("Erst einschalten", True))]
            if not self.gesture and d["id"] in gestures.GESTURES:
                self.gesture, self.gesture_time = d["id"], 0.0
        elif c == "eyes":
            self.eyes = d["e"]
        elif c == "look":
            self.look = (d["x"], d["y"])
        elif c == "style":
            if d.get("gait", "elegant") in GAIT_IDS and d.get("mood", "off") in MOOD_IDS:
                self.style.update({k: d[k] for k in ("gait", "mood", "amount", "speed") if k in d})
                self.style["speed"] = ref.clamp(self.style["speed"], 0.3, 1.0)
                self.walker.change(self.gait())
        elif c == "level":
            return [(client, self.note("Nulllage gespeichert"))]
        elif c == "cal":
            return self.calibrate(client, d)
        return []

    def finish_auto(self):
        self.auto = (2, "Heber eingestellt, jetzt speichern")
        for name in JOINTS[1::2]:
            self.calibration["joints"][name]["trimDeg"] = 2.0

    def calibrate(self, client, d):
        op, joints = d["op"], self.calibration["joints"]
        if op == "start" and self.mode == M_OFF:
            self.mode = M_CALIBRATION
        elif op == "mid" and self.mode == M_CALIBRATION:
            self.pose = {leg: (0.0, 0.0) for leg in ref.LEGS}
        elif op == "auto" and self.mode == M_CALIBRATION:
            self.auto = (1, "Vorn links: sucht den Boden")
            asyncio.get_running_loop().call_later(1, self.finish_auto)
        elif op == "move" and self.mode == M_CALIBRATION:
            leg = ref.LEGS[d["j"] // 2]
            angles = list(self.pose[leg])
            angles[d["j"] % 2] = d["v"]
            self.pose = ref.limit({**self.pose, leg: tuple(angles)})
        elif op == "save":
            return [(client, self.note("Kalibrierung gespeichert"))]
        elif op == "set":
            key = {"pin": "pin", "dir": "direction", "trim": "trimDeg", "scale": "usPerDeg", "ok": "confirmed"}[d["k"]]
            joints[JOINTS[d["j"]]][key] = bool(d["v"]) if key == "confirmed" else d["v"]
        elif op == "import":
            self.calibration = json.loads(d["cal"])
        return [(client, {"t": "cal", "cal": self.calibration})] if op in ("get", "set", "import") else []


KINDS = {"html": "text/html; charset=utf-8", "glb": "model/gltf-binary", "json": "application/json", "png": "image/png"}


def http(connection, request):
    if request.path == "/ws":
        return None
    if request.path == "/portal/done":
        return Response(302, "Found", Headers({"Location": "/portal.html?done", "Content-Length": "0", "Connection": "close"}), b"")
    name = request.path.split("?")[0].lstrip("/") or "index.html"
    found = build_web.files().get(name)  # bei jedem Aufruf frisch: speichern, neu laden, fertig
    if found is None:
        return connection.respond(HTTPStatus.NOT_FOUND, "Nicht gefunden\n")
    kind = KINDS[name.rsplit(".", 1)[1]]
    headers = Headers({"Content-Type": kind, "Content-Length": str(len(found)), "Cache-Control": "no-store", "Connection": "close"})
    return Response(200, "OK", headers, found)


async def run(robot, host="127.0.0.1", port=8080):
    async def client(ws):
        me = robot.next_id
        robot.next_id += 1
        robot.clients[me] = ws
        robot.owner = robot.owner or me
        try:
            async for message in ws:
                if isinstance(message, bytes):
                    echo = robot.binary(me, message)
                    if echo:
                        await ws.send(echo)
                    continue
                for to, answer in robot.text(me, message):
                    if to in robot.clients:
                        await robot.clients[to].send(json.dumps(answer))
        except ConnectionClosed:
            pass
        finally:
            robot.clients.pop(me, None)
            if robot.owner == me:
                robot.owner = 0

    async with serve(client, host, port, process_request=http):
        count, last = 0, time.monotonic()
        while True:
            await asyncio.sleep(0.02)
            now = time.monotonic()
            robot.step(now - last)
            last = now
            count += 1
            if count % 3 == 0:
                for me, ws in list(robot.clients.items()):
                    try:
                        await ws.send(robot.telemetry(me, count % 45 == 0))
                    except ConnectionClosed:
                        pass


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--lan", action="store_true", help="auch für andere Geräte im Netz erreichbar")
    parser.add_argument("--port", type=int, default=8080)
    parser.add_argument("--uncalibrated", action="store_true")
    args = parser.parse_args()
    print(f"BOB (simuliert): http://localhost:{args.port}")
    try:
        asyncio.run(run(Robot(not args.uncalibrated), "0.0.0.0" if args.lan else "127.0.0.1", args.port))
    except KeyboardInterrupt:
        pass
