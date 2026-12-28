"""BOB Bewegungsstudio: sucht live nach besseren Gangarten, der Browser schaut zu.

    .tools/venv/Scripts/python studio/server.py        # http://localhost:8090

Nur auf diesem Rechner erreichbar. Gerechnet wird nur, solange ein Browser offen ist.
Nachrichten aus dem Chat landen in .tmp/studio/chat.jsonl, geantwortet wird mit studio/say.py.
"""
import argparse
import asyncio
import json
import math
import os
import re
import sys
import time
from concurrent.futures import ProcessPoolExecutor
from http import HTTPStatus
from pathlib import Path

import numpy as np
from websockets.asyncio.server import serve
from websockets.datastructures import Headers
from websockets.exceptions import ConnectionClosed
from websockets.http11 import Response

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "sim"))
sys.path.insert(0, str(Path(__file__).parent))
import bob_ref as ref  # noqa: E402
import lab  # noqa: E402
import optimizer as opt  # noqa: E402
from character import MOODS, Performer  # noqa: E402
from walker import DEFAULT, PARAMS, Walker  # noqa: E402

FILES = {"": ("studio/index.html", "text/html; charset=utf-8"), "studio.js": ("studio/studio.js", "text/javascript; charset=utf-8"),
         "scene.js": ("studio/scene.js", "text/javascript; charset=utf-8"), "tokens.css": ("web/tokens.css", "text/css; charset=utf-8"),
         "bob_hud.glb": ("model/ui/bob_hud.glb", "model/gltf-binary")}
FONT = next(iter(sorted((ROOT / "web/fonts").glob("*.woff2"))), None)
if FONT:
    FILES["font.woff2"] = (str(FONT.relative_to(ROOT)), "font/woff2")
WORK = ROOT / ".tmp/studio"
SAVED = ROOT / "studio/gaits"
IDLE_GENERATIONS = 30       # so lange ohne Fortschritt, dann neuer Anlauf
PROOF_WORLDS = range(5000, 5030)    # damit wird nie gesucht, nur am Ende geprüft
STYLES = {      # Ziele für den großen Durchlauf
    "Allrounder": {"tempo": 2.0, "calm": 1.2, "flow": 1.6, "grip": 0.7, "care": 0.6},
    "Sprint": {"tempo": 3.0, "calm": 0.5, "flow": 0.8, "grip": 0.3, "care": 0.4},
    "Elegant": {"tempo": 0.9, "calm": 2.0, "flow": 2.6, "grip": 0.8, "care": 0.6},
}
# Gezielte Durchläufe: Name, Ziele, kürzeste Schrittdauer in s (darunter wird es Trippeln)
BLENDS = {"brisk": ("Zügig und schön", {"tempo": 1.6, "calm": 1.6, "flow": 2.2, "grip": 0.7, "care": 0.6}, 0.5),
          "quick": ("Flott", {"tempo": 4.0, "calm": 1.4, "flow": 1.8, "grip": 0.5, "care": 0.8}, 0.42)}
MAX_RESTARTS = 4            # so viele Anläufe ohne Fortschritt, dann fertig


def clean(params):
    out = {}
    for name, (start, low, high, *_) in PARAMS.items():
        value = float(params.get(name, start))
        out[name] = ref.clamp(value, low, high) if math.isfinite(value) else start
    return out


class Studio:
    def __init__(self, workers, work=WORK, saved=SAVED):
        self.pool = ProcessPoolExecutor(workers, initializer=opt.init_worker)
        self.clients = set()
        self.weights = {g: 1.0 for g in opt.GOALS}
        self.locked = {}
        self.running, self.finished = False, False
        self.generation, self.runs, self.restarts = 0, 0, 0
        self.history, self.archive, self.recent = [], [], []
        self.best = self.today = self.manual = None
        self.rng = np.random.default_rng()
        self.cma, self.quiet, self.last_seen = None, 0, time.monotonic()
        self.floor = {}         # Untergrenzen nur für einen Durchlauf
        self.duel, self.tour, self.tour_text = None, None, ""
        self.drivers = {}
        self.chat = []
        self.saved = saved
        work.mkdir(parents=True, exist_ok=True)
        saved.mkdir(parents=True, exist_ok=True)
        self.state_file, self.chat_file = work / "state.json", work / "chat.jsonl"
        if self.chat_file.exists():
            self.chat = [json.loads(line) for line in self.chat_file.read_text("utf-8").splitlines() if line.strip()][-60:]

    # ---- Rechnen ----
    async def rollout(self, params, seed, record=False):
        self.runs += 1
        return await asyncio.get_running_loop().run_in_executor(self.pool, opt.rollout, params, seed, record)

    async def judge(self, params):
        """Vollständige Prüfung in allen Prüfwelten samt Aufzeichnung der Normalwelt."""
        runs = await asyncio.gather(*(self.rollout(params, s, s == 0) for s in opt.CHECK_WORLDS))
        frames = runs[0].pop("frames")
        return self.rate({"params": params, "runs": runs, "frames": frames})

    def rate(self, item):
        item["score"], item["goals"] = opt.score(item["runs"], self.weights)
        keys = [k for k, v in item["runs"][0].items() if not isinstance(v, bool)]
        item["metrics"] = {k: float(np.mean([r[k] for r in item["runs"] if k in r])) for k in keys}
        item["stable"] = all(r["ok"] for r in item["runs"])
        return item

    def restart(self, fresh=False):
        n = len(opt.NAMES)
        base = opt.to_unit(self.best["params"])
        if fresh:           # halb Zufall, halb Bester: neue Ideen, ohne ganz bei null anzufangen
            base = np.clip(0.5 * base + 0.5 * self.rng.random(n), 0, 1)
        self.cma = opt.CMA(base, 0.22 if fresh else 0.15, 18 + 6 * min(3, self.restarts), self.rng)
        self.quiet = 0

    async def generation_step(self):
        cma, weights = self.cma, dict(self.weights)
        xs = cma.ask()
        for name, value in self.locked.items():
            i = opt.NAMES.index(name)
            xs[:, i] = (value - opt.LOW[i]) / opt.SPAN[i]
        for name, value in self.floor.items():
            i = opt.NAMES.index(name)
            xs[:, i] = np.maximum(xs[:, i], (value - opt.LOW[i]) / opt.SPAN[i])
        seeds = [0] + [int(s) for s in self.rng.integers(1000, 10 ** 6, 2)]
        params = [opt.to_params(x) for x in xs]
        flat = await asyncio.gather(*(self.rollout(p, s) for p in params for s in seeds))
        groups = [flat[i:i + len(seeds)] for i in range(0, len(flat), len(seeds))]
        rated = [opt.score(g, weights) for g in groups]
        if cma is not self.cma:
            return              # Ziele wurden währenddessen geändert
        scores = [r[0] for r in rated]
        cma.tell(xs, scores)
        self.generation += 1
        order = np.argsort(-np.array(scores))
        self.recent = [{"params": params[i], "score": scores[i]} for i in order]
        center = opt.to_params(cma.mean)
        center.update({k: max(center[k], v) for k, v in self.floor.items()})
        center.update(self.locked)
        better = False
        for item in await asyncio.gather(self.judge(params[order[0]]), self.judge(center)):
            self.rate(item)     # Gewichte können sich inzwischen geändert haben
            self.archive.append(item)
            if item["stable"] and item["score"] > self.best["score"] + 0.02:
                better = better or item["score"] > self.best["score"] + 0.15
                self.best = item
                self.save_state()
                await self.send({"t": "best", "item": self.public(item)})
        self.archive = sorted(self.archive, key=lambda a: -a["score"])[:60]
        self.quiet = 0 if better else self.quiet + 1
        if better:
            self.restarts = 0
        self.history.append([self.generation, round(self.best["score"], 2), round(float(np.mean(sorted(scores)[len(scores) // 2:])), 2)])
        await self.send({"t": "gen", "n": self.generation, "runs": self.runs, "h": self.history[-1], "sigma": round(cma.sigma, 4),
                         "dots": [[round(np.mean([m["speed"] for m in g]), 1), round(100 * r[1]["calm"], 1), round(r[0], 1)] for g, r in zip(groups, rated)]})
        if self.tour:
            return
        if self.quiet >= IDLE_GENERATIONS or cma.sigma < 0.004:
            self.restarts += 1
            if self.restarts > MAX_RESTARTS:
                self.running, self.finished = False, True
                await self.log("Fertig: Auch neue Anläufe finden nichts Besseres mehr. Ändere die Ziele oder starte neu.")
                await self.send(self.status())
            else:
                self.restart(fresh=True)
                await self.log(f"Kein Fortschritt mehr, neuer Anlauf {self.restarts} von {MAX_RESTARTS} mit frischen Ideen.")

    async def search(self):
        await self.prepare()
        while True:
            if self.clients:
                self.last_seen = time.monotonic()
            if self.tour or not self.running or time.monotonic() - self.last_seen > 20:
                await asyncio.sleep(0.1)
                continue
            await self.generation_step()

    async def one_pass(self, title, start, weights, seconds, sigma):
        self.tour_text = title
        self.weights, self.history, self.archive = dict(weights), [], []
        self.rate(self.today)
        self.best = await self.judge({**start, **self.locked})
        self.cma, self.quiet = opt.CMA(opt.to_unit(self.best["params"]), sigma, 24, self.rng), 0
        await self.send({"t": "rescored", "history": []})
        await self.send(self.status())
        await self.send({"t": "today", "item": self.public(self.today)})
        await self.send({"t": "best", "item": self.public(self.best)})
        end = time.monotonic() + seconds
        while time.monotonic() < end and self.cma.sigma > 0.004 and self.quiet < 45:
            await self.generation_step()
        await self.log(f"{title}: Note {self.best['score']:.1f}, {self.best['metrics']['speed']:.0f} mm/s".replace(".", ","))
        return self.best

    async def prove(self, name, item, weights):
        runs = await asyncio.gather(*(self.rollout(item["params"], s) for s in PROOF_WORLDS))
        falls = sum(r["fell"] for r in runs)
        proof = {k: round(float(np.mean([r[k] for r in runs if r["ok"]])), 3) for k in item["metrics"]} if falls < len(runs) else {}
        proof |= {"worlds": len(runs), "falls": falls, "clashes": sum(r.get("clash", 0) for r in runs)}
        self.store(name, item, weights, proof)
        await self.log(f"{name}: {proof.get('speed', 0):.0f} mm/s, {falls} Stürze in {len(runs)} fremden Welten")

    async def blend_passes(self, scale, name, weights, period):
        """Sucht den Gang zwischen den gespeicherten Siegern: zügig, aber ohne Trippeln."""
        self.floor = {"period": period}
        starts = [DEFAULT] + [clean(json.loads(p.read_text("utf-8"))["params"]) for p in sorted(self.saved.glob("*.json"))[:5]]
        found = []
        for i, start in enumerate(starts):
            start = {**start, "period": max(period, start["period"])}
            found.append(await self.one_pass(f"{name}, Start {i + 1} von {len(starts)}", start, weights, 45 * scale, 0.2))
        found.sort(key=lambda a: -a["score"])
        fine = [await self.one_pass(f"{name}, verfeinern {i + 1} von 2", f["params"], weights, 90 * scale, 0.1) for i, f in enumerate(found[:2])]
        best = max(fine, key=lambda a: a["score"])
        await self.prove(name, best, weights)
        return best

    async def grand_tour(self, scale=1.0, blend=None):
        """Viele Startpunkte, die besten verfeinern, daraus drei Stile, dann Gegenprobe in fremden Welten."""
        previous, main, n = self.best, STYLES["Allrounder"], len(opt.NAMES)
        self.running = False
        try:
            if blend:
                self.best = await self.blend_passes(scale, *blend)
                return await self.log(f"Durchlauf fertig: „{blend[0]}“ liegt unter „Gespeichert“.")
            found, starts = [], [self.best["params"], DEFAULT] + [opt.to_params(0.35 * opt.to_unit(DEFAULT) + 0.65 * self.rng.random(n)) for _ in range(6)]
            for i, start in enumerate(starts):
                found.append(await self.one_pass(f"Durchgang {i + 1} von 13, neuer Startpunkt", start, main, 35 * scale, 0.22))
            found.sort(key=lambda a: -a["score"])
            fine = [await self.one_pass(f"Durchgang {9 + i} von 13, verfeinern", f["params"], main, 80 * scale, 0.10) for i, f in enumerate(found[:2])]
            best = max(fine, key=lambda a: a["score"])
            results = {}
            for i, (name, weights) in enumerate(reversed(STYLES.items())):
                results[name] = await self.one_pass(f"Durchgang {11 + i} von 13, {name}", best["params"], weights, 90 * scale, 0.08)
            self.tour_text = "Gegenprobe in fremden Welten"
            await self.send(self.status())
            for name, item in results.items():
                await self.prove(name, item, STYLES[name])
            self.best = results["Allrounder"]
            await self.log("Großer Durchlauf fertig. Allrounder, Sprint und Elegant liegen unter „Gespeichert“.")
        except asyncio.CancelledError:
            self.best = self.best if self.best["stable"] else previous
            await self.log("Großer Durchlauf abgebrochen.")
        finally:
            self.floor = {}
            self.tour, self.tour_text, self.restarts, self.finished = None, "", 0, False
            self.restart()
            self.save_state()
            await self.send({"t": "best", "item": self.public(self.best)})
            await self.send({"t": "saved", "names": sorted(p.stem for p in self.saved.glob("*.json"))})
            await self.send(self.status())

    def store(self, name, item, weights, proof=None):
        data = {"name": name, "params": item["params"], "score": round(item["score"], 2), "weights": weights,
                "metrics": {k: round(v, 3) for k, v in item["metrics"].items()}}
        if proof:
            data["proof"] = proof
        (self.saved / f"{name}.json").write_text(json.dumps(data, indent=2, ensure_ascii=False) + "\n", "utf-8")

    async def prepare(self):
        self.today = await self.judge(None)
        start = DEFAULT
        if self.state_file.exists():
            state = json.loads(self.state_file.read_text("utf-8"))
            start = clean(state["best"])
            self.weights.update({k: float(v) for k, v in state["weights"].items() if k in self.weights})
            self.locked = {k: float(v) for k, v in state.get("locked", {}).items() if k in PARAMS}
            self.rate(self.today)
        self.best = await self.judge(start)
        self.restart()
        await self.broadcast_all()

    def save_state(self):
        self.state_file.write_text(json.dumps({"best": self.best["params"], "weights": self.weights, "locked": self.locked}), "utf-8")

    # ---- Verbindung ----
    async def send(self, message):
        raw = json.dumps(message, ensure_ascii=False)
        for ws in list(self.clients):
            try:
                await asyncio.wait_for(ws.send(raw), 5)
            except (ConnectionClosed, asyncio.TimeoutError):
                self.clients.discard(ws)

    async def log(self, text):
        await self.send({"t": "log", "text": text})

    @staticmethod
    def public(item, clip=True):
        out = {k: item[k] for k in ("params", "score", "goals", "metrics", "stable")}
        if clip:
            out["frames"] = item["frames"]
        return out

    def status(self):
        return {"t": "status", "running": self.running, "finished": self.finished, "tour": self.tour_text, "weights": self.weights, "locked": self.locked}

    def everything(self):
        out = [{"t": "hello", "params": {k: list(v) for k, v in PARAMS.items()}, "goals": opt.GOALS, "course": lab.COURSE,
                "history": self.history[-600:], "n": self.generation, "runs": self.runs, "chat": self.chat,
                "saved": sorted(p.stem for p in self.saved.glob("*.json"))}, self.status()]
        for name in ("today", "best", "manual"):
            if getattr(self, name):
                out.append({"t": name, "item": self.public(getattr(self, name))})
        return out

    async def broadcast_all(self):
        for message in self.everything():
            await self.send(message)

    async def reweigh(self):
        for item in [self.today, self.best, self.manual, *self.archive]:
            if item:
                self.rate(item)
        champion = max([self.best, *(a for a in self.archive if a["stable"])], key=lambda a: a["score"])
        changed, self.best = champion is not self.best, champion
        self.history.clear()
        self.restarts, self.finished = 0, False
        self.restart()
        self.save_state()
        await self.send(self.status())
        await self.send({"t": "rescored", "history": self.history})
        for name in ("today", "best", "manual"):
            if getattr(self, name):
                await self.send({"t": name, "item": self.public(getattr(self, name), clip=name == "best" and changed)})

    async def say(self, who, text):
        entry = {"who": who, "text": text[:4000], "at": time.strftime("%H:%M")}
        if who == "du" and self.best:   # Kontext für die KI, die nur diese Datei liest
            entry["context"] = {"best": self.best["params"], "score": round(self.best["score"], 1), "weights": self.weights, "running": self.running}
        self.chat.append(entry)
        with self.chat_file.open("a", encoding="utf-8") as f:
            f.write(json.dumps(entry, ensure_ascii=False) + "\n")
        await self.send({"t": "chat", "entry": entry})

    async def new_duel(self):
        """Zwei gute, aber möglichst verschiedene Gangarten."""
        good = [a for a in self.archive if a["stable"] and a["score"] > self.best["score"] - 15]
        extra = []
        for _ in range(6):
            x = np.clip(opt.to_unit(self.best["params"]) + self.rng.normal(0, 0.22, len(opt.NAMES)), 0, 1)
            extra.append({**opt.to_params(x), **self.locked})
        good += [i for i in await asyncio.gather(*map(self.judge, extra)) if i["stable"] and i["score"] > self.best["score"] - 20]
        rival = max(good, key=lambda a: sum(abs(a["goals"][g] - self.best["goals"][g]) for g in opt.GOALS) + self.rng.random() * 0.1, default=None)
        if rival is None or rival is self.best:
            return await self.log("Noch kein passender Gegner, versuch es gleich noch einmal.")
        self.duel = [self.best, rival] if self.rng.random() < 0.5 else [rival, self.best]
        await self.send({"t": "duel", "items": [self.public(i) for i in self.duel]})

    async def decide(self, index):
        if not self.duel or index not in (0, 1):
            return
        win, lose = self.duel[index], self.duel[1 - index]
        self.duel = None
        if win not in self.archive:
            self.archive.append(win)
        for g in opt.GOALS:     # was am Gewinner besser war, zählt künftig mehr
            self.weights[g] = round(ref.clamp(max(0.05, self.weights[g]) * math.exp(3 * (win["goals"][g] - lose["goals"][g])), 0.05, 3), 3)
        await self.reweigh()
        await self.new_duel()

    async def command(self, d, ws, is_ai):
        c = d.get("c")
        if c == "chat":
            await self.say("ki" if is_ai else "du", str(d["text"]).strip())
        elif c == "drive":
            self.drive_input(ws, d)
        elif c == "leave":
            self.drivers.pop(ws, None)
        elif self.best is None or self.cma is None:
            await self.log("Einen Moment, die Simulation startet noch.")
        elif c == "tour":
            if self.tour:
                self.tour.cancel()
            else:
                self.tour_text = "Startet"
                self.tour = asyncio.create_task(self.grand_tour(ref.clamp(float(d.get("scale", 1)), 0.01, 10), BLENDS.get(d.get("blend"))))
        elif self.tour and c in ("run", "weights", "lock", "adopt", "reset", "duel", "decide"):
            await self.log("Das geht erst wieder, wenn der große Durchlauf fertig oder abgebrochen ist.")
            await self.send(self.status())
        elif c == "run":
            self.running = bool(d["on"])
            if self.running and self.finished:
                self.finished, self.restarts = False, 0
                self.restart(fresh=True)
            await self.send(self.status())
        elif c == "weights":
            for g, v in d["v"].items():
                if g in self.weights and math.isfinite(float(v)):
                    self.weights[g] = ref.clamp(float(v), 0, 3)
            await self.reweigh()
        elif c == "manual":
            params = clean({**(self.manual or self.best)["params"], **d.get("v", {})})
            self.manual = await self.judge(params)
            await self.send({"t": "manual", "item": self.public(self.manual)})
        elif c == "lock":
            name = d["name"]
            if name in PARAMS:
                if d.get("value") is None:
                    self.locked.pop(name, None)
                else:
                    self.locked[name] = clean({name: d["value"]})[name]
                self.finished, self.restarts = False, 0
                if self.locked:     # der Beste muss die Vorgabe auch einhalten
                    self.archive.clear()
                    self.best = await self.judge({**self.best["params"], **self.locked})
                    await self.send({"t": "best", "item": self.public(self.best)})
                self.restart()
                self.save_state()
                await self.send(self.status())
        elif c == "adopt" and self.manual:
            if self.manual["stable"]:
                self.best = self.manual
                self.locked = {k: self.best["params"][k] for k in self.locked}
                self.finished, self.restarts = False, 0
                self.restart()
                self.save_state()
                await self.send({"t": "best", "item": self.public(self.best)})
                await self.send(self.status())
            else:
                await self.log("Diese Einstellung kippt in einer der Prüfwelten um, sie wird nicht übernommen.")
        elif c == "reset":
            self.locked, self.archive, self.history = {}, [], []
            self.weights = {g: 1.0 for g in opt.GOALS}
            self.generation, self.restarts, self.finished = 0, 0, False
            self.best = await self.judge(dict(DEFAULT))
            self.rate(self.today)
            self.restart()
            self.save_state()
            await self.broadcast_all()
        elif c == "duel":
            await self.new_duel()
        elif c == "decide":
            await self.decide(d["i"])
        elif c == "save":
            name = re.sub(r"[^\wäöüÄÖÜß -]", "", str(d["name"])).strip()[:40]
            item = self.manual if d.get("which") == "manual" and self.manual else self.best
            if name:
                self.store(name, item, self.weights)
                await self.send({"t": "saved", "names": sorted(p.stem for p in self.saved.glob("*.json"))})
                await self.log(f"Gespeichert: studio/gaits/{name}.json")
        elif c == "load":
            path = self.saved / f"{d['name']}.json"
            if path in self.saved.glob("*.json"):
                self.manual = await self.judge(clean(json.loads(path.read_text("utf-8"))["params"]))
                await self.send({"t": "manual", "item": self.public(self.manual), "show": True})

    # ---- Selbst fahren ----
    def drive_input(self, ws, d):
        which = d.get("which", "best")
        mood = d.get("mood") if d.get("mood") in MOODS else "off"
        session = self.drivers.get(ws)
        if session is None or session["which"] != which or d.get("restart"):
            item = getattr(self, which) if which in ("best", "manual") else None
            params = None if which == "today" else (item or self.best or {"params": DEFAULT})["params"]
            gait = lab.OldGait() if params is None else Performer(Walker(params), mood)
            session = self.drivers[ws] = {"which": which, "gait": gait, "sim": lab.LiveDrive(gait), "v": 0.0, "w": 0.0}
        if which != "today":
            session["gait"].mood = mood
        session["v"], session["w"] = (ref.clamp(float(d.get(k, 0)), -1, 1) for k in ("v", "w"))
        session["at"] = time.monotonic()

    async def drive_loop(self):
        due = time.monotonic()
        while True:
            due = max(due + 0.02, time.monotonic() - 0.1)
            await asyncio.sleep(max(0, due - time.monotonic()))
            for ws, s in list(self.drivers.items()):
                live = time.monotonic() - s["at"] < 0.4         # Totmann wie am echten BOB
                frame, speed = s["sim"].step(s["v"] if live else 0, s["w"] if live else 0)
                try:
                    await asyncio.wait_for(ws.send(json.dumps({"t": "live", "f": frame, "speed": round(speed, 1)})), 1)
                except (ConnectionClosed, asyncio.TimeoutError):
                    self.drivers.pop(ws, None)

    async def client(self, ws):
        is_ai = ws.request.headers.get("Origin") is None        # Browser schicken immer einen Origin, say.py nie
        if not is_ai:
            for message in self.everything() if self.best else []:
                await ws.send(json.dumps(message, ensure_ascii=False))
            self.clients.add(ws)
        try:
            async for raw in ws:
                try:
                    d = json.loads(raw)
                    if is_ai and d.get("c") == "peek":
                        await ws.send(json.dumps({**self.status(), "generation": self.generation, "history": self.history[-5:],
                                                  **{n: self.public(getattr(self, n), False) for n in ("today", "best", "manual") if getattr(self, n)}}))
                        continue
                    await self.command(d, ws, is_ai)
                except (KeyError, TypeError, ValueError, AttributeError) as e:
                    print("Ungültige Nachricht:", repr(e), flush=True)
                if is_ai:
                    await ws.send('{"ok":true}')
        except ConnectionClosed:
            pass
        finally:
            self.clients.discard(ws)
            self.drivers.pop(ws, None)


def http(connection, request):
    host = request.headers.get("Host", "").rsplit(":", 1)[0]
    if host not in ("localhost", "127.0.0.1"):
        return connection.respond(HTTPStatus.FORBIDDEN, "Nur lokal\n")
    if request.path == "/ws":
        return None
    found = FILES.get(request.path.split("?")[0].lstrip("/"))
    if not found:
        return connection.respond(HTTPStatus.NOT_FOUND, "Nicht gefunden\n")
    data = (ROOT / found[0]).read_bytes()
    return Response(200, "OK", Headers({"Content-Type": found[1], "Content-Length": str(len(data)), "Cache-Control": "no-store", "Connection": "close"}), data)


async def run(port, workers, studio=None):
    studio = studio or Studio(workers)
    origins = [f"http://localhost:{port}", f"http://127.0.0.1:{port}", None]
    async with serve(studio.client, "127.0.0.1", port, process_request=http, origins=origins, max_size=2 ** 18):
        print(f"BOB Bewegungsstudio: http://localhost:{port}", flush=True)
        await asyncio.gather(studio.search(), studio.drive_loop())


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--port", type=int, default=8090)
    parser.add_argument("--workers", type=int, default=max(2, (os.cpu_count() or 4) - 6))
    args = parser.parse_args()
    try:
        asyncio.run(run(args.port, args.workers))
    except KeyboardInterrupt:
        pass
