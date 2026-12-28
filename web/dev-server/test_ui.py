"""Bedient die Oberfläche in einem unsichtbaren Edge gegen den simulierten BOB. Bilder landen in .tmp/ui-*.png"""
import asyncio
import base64
import json
import shutil
import subprocess
import sys
from pathlib import Path

import websockets

import server

ROOT = server.ROOT
PORT = 8123
EDGE = next((p for p in (Path(r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe"),
                         Path(r"C:\Program Files\Microsoft\Edge\Application\msedge.exe")) if p.exists()), None)
failures = []


def check(name, ok, detail=""):
    print(f"{'OK    ' if ok else 'FEHLER'} {name} {detail}", flush=True)
    if not ok:
        failures.append(name)


class Page:
    def __init__(self, ws):
        self.ws, self.next, self.waiting, self.errors = ws, 0, {}, []

    async def listen(self):
        async for raw in self.ws:
            d = json.loads(raw)
            if "id" in d:
                self.waiting.pop(d["id"]).set_result(d)
            elif d["method"] == "Runtime.exceptionThrown":
                self.errors.append(d["params"]["exceptionDetails"].get("exception", {}).get("description", "?"))
            elif d["method"] == "Log.entryAdded" and d["params"]["entry"]["level"] == "error":
                self.errors.append(d["params"]["entry"]["text"])

    async def call(self, method, **params):
        self.next += 1
        future = self.waiting[self.next] = asyncio.get_running_loop().create_future()
        await self.ws.send(json.dumps({"id": self.next, "method": method, "params": params}))
        d = await asyncio.wait_for(future, 20)
        if "error" in d:
            raise RuntimeError(f"{method}: {d['error']}")
        return d["result"]

    async def js(self, code):
        r = await self.call("Runtime.evaluate", expression=code, returnByValue=True, awaitPromise=True)
        if "exceptionDetails" in r:
            raise RuntimeError(r["exceptionDetails"])
        return r["result"].get("value")

    async def center(self, selector):
        return await self.js(f"(()=>{{const e=document.querySelector({selector!r});e.scrollIntoView({{block:'nearest'}});"
                             "const r=e.getBoundingClientRect();return [r.x+r.width/2,r.y+r.height/2]})()")

    async def touch(self, kind, *points):
        await self.call("Input.dispatchTouchEvent", type=kind, touchPoints=[{"x": x, "y": y, "id": i} for i, x, y in points])

    async def tap(self, selector, pause=0.3):
        x, y = await self.center(selector)
        await self.touch("touchStart", (0, x, y))
        await self.touch("touchEnd")
        await asyncio.sleep(pause)

    async def size(self, w, h):
        await self.call("Emulation.setDeviceMetricsOverride", width=w, height=h, deviceScaleFactor=2, mobile=True)
        await asyncio.sleep(0.4)

    async def shot(self, name):
        data = await self.call("Page.captureScreenshot", format="png")
        (ROOT / f".tmp/ui-{name}.png").write_bytes(base64.b64decode(data["data"]))

    async def layout(self, name):
        """Nichts ragt aus dem Bild, nichts überlappt, alle Tasten sind groß genug, NOT-HALT ist oben auf."""
        problems = await self.js("""(()=>{const out=[],W=innerWidth,H=innerHeight;
          const vis=[...document.querySelectorAll('nav button,header button,footer button,#take,.page button,.page select')].filter(e=>e.offsetParent);
          for(const e of vis){const r=e.getBoundingClientRect(),n=e.id||e.textContent;if(r.height<44||r.width<44)out.push('klein '+n);
            if(!e.closest('.page')&&(r.left<0||r.right>W+.5||r.top<0||r.bottom>H+.5))out.push('ragt raus '+n);
            if(e.scrollWidth>e.clientWidth+1)out.push('Text abgeschnitten '+n);}
          const main=[...document.querySelectorAll('header>*,footer>*')].filter(e=>e.offsetParent&&e.textContent.trim());
          for(const a of main)for(const b of main)if(a!==b){const p=a.getBoundingClientRect(),q=b.getBoundingClientRect();
            if(p.left<q.right-1&&q.left<p.right-1&&p.top<q.bottom-1&&q.top<p.bottom-1)out.push('überlappt '+(a.id||a.textContent));}
          if(document.documentElement.scrollWidth>W)out.push('Seite zu breit');
          const s=document.querySelector('#stop').getBoundingClientRect();
          if(document.elementFromPoint(s.x+s.width/2,s.y+s.height/2)?.id!=='stop')out.push('NOT-HALT verdeckt');return out})()""")
        check(f"Aufteilung {name}", not problems, "; ".join(problems))
        await self.shot(name)


async def open_page(profile):
    ready = profile / "DevToolsActivePort"
    for _ in range(100):
        if ready.exists() and len(ready.read_text().split()) == 2:
            break
        await asyncio.sleep(0.1)
    port, path = ready.read_text().split()
    async with websockets.connect(f"ws://127.0.0.1:{port}{path}", max_size=None) as ws:
        # eigenes Fenster je Ablauf, sonst bremst der Browser die Seiten im Hintergrund
        await ws.send(json.dumps({"id": 1, "method": "Target.createTarget", "params": {"url": "about:blank", "newWindow": True}}))
        target = json.loads(await ws.recv())["result"]["targetId"]
    ws = await websockets.connect(f"ws://127.0.0.1:{port}/devtools/page/{target}", max_size=None)
    page = Page(ws)
    page.task = asyncio.create_task(page.listen())
    for domain in ("Runtime", "Log", "Page"):
        await page.call(domain + ".enable")
    await page.call("Emulation.setTouchEmulationEnabled", enabled=True, maxTouchPoints=5)
    return page


async def session(profile):
    """Schließt den Browser immer selbst: der gestartete Prozess ist nur ein Starter, terminate() träfe den falschen."""
    async def one(number, scenario, calibrated):
        robot, port = server.Robot(calibrated), PORT + number
        task = asyncio.create_task(server.run(robot, port=port))
        await asyncio.sleep(0.3)
        page = await open_page(profile)
        await page.size(844, 390)
        await page.call("Page.navigate", url=f"http://127.0.0.1:{port}/")
        await asyncio.sleep(2.5)
        await scenario(page, robot, port, task)

    try:
        await asyncio.wait_for(asyncio.gather(one(0, calibrate, False), one(1, drive, True), one(2, formats, True)), 60)
    finally:
        page = await open_page(profile)
        await page.call("Browser.close")


async def calibrate(page, robot, port, task):
    link = await page.js("$('link').textContent")
    check("verbunden mit Latenzanzeige", link.endswith(" ms"), link)
    check("3D-Modell geladen", await page.js("Horizon.hasModel()"))
    check("Schrift geladen", await page.js("[...document.fonts].some(f=>f.status==='loaded')"))
    await page.layout("ruhe")

    # Ohne Kalibrierung: Assistent
    check("unkalibriert nur Trockenlauf", await page.js("$('power').textContent") == "TROCKENLAUF")
    await page.tap("#menu")
    await page.layout("telemetrie")
    await page.tap('nav [data-page="calibration"]', 0.6)
    await page.tap("#calStart", 0.7)
    check("Kalibrierung gestartet", robot.mode == server.M_CALIBRATION)
    await page.tap("#calMid")
    check("Mittelstellung", robot.pose["RR"] == (20.0, 30.0))
    await page.tap("#joints button:nth-child(4)")
    await page.tap("#flip")
    await page.tap('[data-edit="trim"][data-by="1"]')
    await page.tap('[data-goto="max"]')
    rf = robot.calibration["joints"]["rf.lift"]
    check("Gelenk einstellen", rf["direction"] == -1 and rf["trimDeg"] == 1 and robot.pose["RF"][1] == 65, str(rf))
    for i in range(8):
        await page.tap(f"#joints button:nth-child({i + 1})", 0.1)
        await page.tap("#confirm", 0.25)
    check("alle Gelenke bestätigt", robot.calibrated())
    await page.layout("kalibrierung")
    await page.tap("#calEnd")
    await page.tap('nav [data-page="settings"]')
    await page.layout("einstellungen")
    await page.tap("#close", 0.6)
    check("kalibriert heißt AN", await page.js("$('power').textContent") == "AN")
    check("keine Skriptfehler (Kalibrierung)", not page.errors, "; ".join(page.errors))


async def drive(page, robot, port, task):
    # Aufstehen und mit zwei Daumen gleichzeitig bedienen
    await page.tap("#power", 4.0)
    check("steht", robot.state == server.ACTIVE)
    left, right = await page.center("#stickL"), await page.center("#stickR")
    await page.touch("touchStart", (1, *left))
    await page.touch("touchStart", (1, *left), (2, *right))
    await page.touch("touchMove", (1, left[0], left[1] - 62), (2, right[0] + 62, right[1]))
    before = robot.drive_count
    await asyncio.sleep(1.0)
    rate = robot.drive_count - before
    v, w, roll, pitch, *_ = robot.drive
    check("vorwärts und neigen zugleich", v > 0.95 and abs(w) < 0.05 and roll > 0.95 and abs(pitch) < 0.05, f"{robot.drive}")
    check("Steuerpakete etwa 25 Hz", 20 <= rate <= 28, f"{rate}/s")
    await page.layout("laufen")
    await page.touch("touchMove", (1, left[0] + 62, left[1]), (2, right[0], right[1] - 62))
    await asyncio.sleep(0.3)
    _, w, _, pitch, *_ = robot.drive
    check("Stick rechts dreht rechts, vor senkt die Nase", w < -0.95 and pitch < -0.95, f"{robot.drive}")
    await page.touch("touchEnd")
    await asyncio.sleep(0.3)
    await page.tap("#lookMode", 0.2)
    await page.touch("touchStart", (2, *right))
    await page.touch("touchMove", (2, right[0] - 62, right[1]))
    await asyncio.sleep(0.4)
    check("SCHAUEN dreht den Körper nach links", robot.drive[5] > 0.95 and robot.drive[2] == 0, f"{robot.drive}")
    await page.layout("schauen")
    await page.touch("touchEnd")
    await page.tap("#lookMode", 0.3)
    check("loslassen stoppt", all(abs(a) < 0.01 for a in robot.drive), f"{robot.drive}")

    # Gesten, Augen, Tempo
    await page.tap('#quick [data-gesture="wave"]', 0.4)
    check("Geste läuft und ist markiert", robot.gesture == "wave"
          and await page.js("document.querySelector('#quick [data-gesture=wave]').getAttribute('aria-pressed')") == "true")
    await page.layout("geste")
    left = await page.center("#stickL")
    await page.touch("touchStart", (1, *left))
    await page.touch("touchMove", (1, left[0], left[1] - 62))
    await asyncio.sleep(0.6)
    check("Laufen bricht Geste ab", robot.gesture is None)
    await page.touch("touchEnd")
    await page.tap("#more")
    await page.layout("gesten")
    await page.tap('#gestureGrid [data-gesture="paw"]')
    check("Geste aus dem Raster", robot.gesture == "paw")
    await page.tap('nav [data-page="eyes"]')
    await page.tap('[data-eyes="love"]')
    x, y = await page.center("#lookPad")
    await page.touch("touchStart", (0, x, y))
    await asyncio.sleep(0.15)
    await page.touch("touchMove", (0, x + 60, y - 40))
    await asyncio.sleep(0.2)
    check("Augen wählen und Blick lenken", robot.eyes == "love" and robot.look[0] > 0.2 and robot.look[1] < -0.2, f"{robot.eyes} {robot.look}")
    await page.layout("augen")
    await page.touch("touchEnd")
    await page.tap("#close")
    await page.tap("#tempo")
    check("Tempo wechselt", robot.style["speed"] == 0.5, str(robot.style))
    await page.tap("#menu")
    await page.tap('[data-gait="brisk"]')
    await page.tap('[data-mood="happy"]')
    await page.js("$('speed').value=80;$('speed').dispatchEvent(new Event('change'));$('amount').value=60;$('amount').dispatchEvent(new Event('change'))")
    await asyncio.sleep(0.3)
    check("Gangart, Charakter, Regler", robot.style == {"gait": "brisk", "mood": "happy", "amount": 0.6, "speed": 0.8}, str(robot.style))
    await page.layout("gang")
    robot.kids = True
    await asyncio.sleep(0.7)
    check("KIDS sperrt die Gangart", await page.js("document.querySelector('[data-gait=sprint]').disabled&&!document.querySelector('[data-mood=shy]').disabled"))
    robot.kids = False
    await page.tap("#close")

    # Zuschauer und Übergabe
    second = await websockets.connect(f"ws://127.0.0.1:{port}/ws")
    drain = asyncio.create_task(anext(aiter(second)))
    await second.send('{"c":"take"}')
    await asyncio.sleep(0.4)
    check("Anfrage erscheint", await page.js("$('ask').open"))
    await page.shot("anfrage")
    await page.tap("#askYes")
    check("übergeben, kein Fahren mehr", robot.owner == 2 and await page.js("$('stickL').classList.contains('off')&&!$('take').hidden"))
    await page.layout("zuschauer")
    await page.tap("#stop")
    check("NOT-HALT auch als Zuschauer", robot.mode == server.M_ESTOP)
    drain.cancel()
    await second.close()
    await asyncio.sleep(0.3)
    await page.tap("#take", 0.6)
    check("Steuerung übernommen", robot.owner == 1)
    await page.shot("nothalt")
    await page.tap("#power", 0.6)
    check("NOT-HALT freigegeben", robot.mode == server.M_OFF)
    check("keine Skriptfehler (Fahren)", not page.errors, "; ".join(page.errors))


async def formats(page, robot, port, task):
    for name, size in {"hoch": (390, 844), "klein": (667, 375), "klein-hoch": (360, 640), "tablet": (1180, 820)}.items():
        await page.size(*size)
        await page.layout(name)
    await page.tap("#menu")
    for size in ((360, 640), (667, 375)):
        await page.size(*size)
        for name in ("gait", "gestures", "eyes", "telemetry"):
            await page.tap(f'nav [data-page="{name}"]')
            await page.layout(f"{name}-{size[0]}")
    await page.tap('nav [data-page="calibration"]')
    await page.size(360, 640)
    await page.layout("kalibrierung-hoch")
    await page.tap("#close")

    # Ausfall von WebGL und Verbindung
    await page.js("$('gl').getContext('webgl').getExtension('WEBGL_lose_context').loseContext()")
    await asyncio.sleep(0.4)
    check("2D-Horizont ohne WebGL", not await page.js("Horizon.hasModel()"))
    check("keine Skriptfehler (Formate)", not page.errors, "; ".join(page.errors))
    task.cancel()
    await asyncio.sleep(2.2)
    check("Verbindungsverlust sichtbar", await page.js("$('link').textContent") == "VERBINDE")
    task = asyncio.create_task(server.run(robot, port=port))
    await asyncio.sleep(4)
    check("verbindet sich neu", await page.js("online()"))
    task.cancel()


def main():
    if not EDGE:
        print("Edge fehlt, UI-Test übersprungen")
        return 0
    (ROOT / ".tmp").mkdir(exist_ok=True)
    profile = ROOT / ".tmp/edge-profile"
    shutil.rmtree(profile, ignore_errors=True)
    edge = subprocess.Popen([str(EDGE), "--headless=new", "--mute-audio", "--remote-debugging-port=0", f"--user-data-dir={profile}", "--no-first-run",
                             "--disable-background-networking", "--disable-sync", "--enable-unsafe-swiftshader", "about:blank"],
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        asyncio.run(session(profile))
    finally:
        edge.wait(15)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
