"""Bedient das Studio in einem unsichtbaren Edge, mit eigenem Speicherort. Bilder landen in .tmp/studio-*.png"""
import asyncio
import base64
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(Path(__file__).parent))
import server  # noqa: E402
sys.modules["studio_server"] = sys.modules.pop("server")
sys.path.insert(0, str(ROOT / "web/dev-server"))
import test_ui as ui  # noqa: E402

PORT, WORK = 8191, ROOT / ".tmp/studio-test"


async def scenario(profile):
    studio = server.Studio(8, WORK, WORK / "gaits")
    task = asyncio.create_task(server.run(PORT, 8, studio))
    page = await ui.open_page(profile)
    await page.call("Emulation.setTouchEmulationEnabled", enabled=False)

    async def size(w, h):
        await page.call("Emulation.setDeviceMetricsOverride", width=w, height=h, deviceScaleFactor=1, mobile=False)
        await asyncio.sleep(0.5)

    async def shot(name):
        data = await page.call("Page.captureScreenshot", format="png")
        (ROOT / f".tmp/studio-{name}.png").write_bytes(base64.b64decode(data["data"]))

    async def until(what, code, seconds=30):
        for _ in range(seconds * 5):
            if await page.js(code):
                return ui.check(what, True)
            await asyncio.sleep(0.2)
        ui.check(what, False)

    try:
        await size(1440, 900)
        await page.call("Page.navigate", url=f"http://localhost:{PORT}/")
        await asyncio.sleep(1.5)
        await until("beide Gangarten geladen", "!!(S.items.best?.frames&&S.items.today?.frames)")
        ui.check("3D ohne Fehler", not await page.js("Scene.error()"), str(await page.js("Scene.error()")))
        first = studio.best["score"]
        await page.js("$('#run').click()")
        await until("Suche läuft", "S.n>=12", 60)
        ui.check("Suche verbessert", studio.best["score"] > first, f"{first:.1f} -> {studio.best['score']:.1f}")
        await page.js("S.t=2.5")
        await asyncio.sleep(1)
        await shot("vergleich")
        await page.js("view('drive')")
        await page.call("Input.dispatchKeyEvent", type="rawKeyDown", key="ArrowUp", code="ArrowUp", windowsVirtualKeyCode=38)
        await asyncio.sleep(3)
        ui.check("selbst fahren", await page.js("S.live.at(-1)[0]") > 0.04 and studio.running, str(await page.js("S.live.at(-1)?.[0]")))
        await shot("fahren")
        await page.call("Input.dispatchKeyEvent", type="keyUp", key="ArrowUp", code="ArrowUp", windowsVirtualKeyCode=38)
        await page.js("$('#run').click();view('duel')")
        await until("Duell", "!!S.duel")
        await page.js("S.t=3")
        await asyncio.sleep(0.5)
        await shot("duell")
        before = dict(studio.weights)
        await page.js("$('#overlay button').click()")
        await asyncio.sleep(2)
        ui.check("Duell ändert die Ziele", studio.weights != before, str(studio.weights))
        await page.js("const i=$('#p-raise');i.value=14;i.dispatchEvent(new Event('change'))")
        await until("von Hand", "S.view==='manual'&&Math.abs(S.items.manual.params.raise-14)<.2")
        await page.js("$('#l-raise').click()")
        await asyncio.sleep(1.5)
        ui.check("Wert festgehalten", abs(studio.locked.get("raise", 0) - 14) < 0.2 and studio.best["params"]["raise"] == studio.locked["raise"], str(studio.locked))
        await page.js("$('#name').value='../Test';$('#save').click();$('textarea').value='Hallo <b>';$('form').requestSubmit()")
        await asyncio.sleep(1)
        ui.check("speichern bleibt im Ordner", (WORK / "gaits/Test.json").exists())
        ui.check("Chat", studio.chat[-1]["who"] == "du" and await page.js("$('#talk').textContent.includes('<b>')"))
        await page.js("$('details').open=true")
        await shot("hand")
        await page.js("$('#l-raise').click();send({c:'tour',scale:.02})")
        await until("großer Durchlauf", "S.saved?.includes('Elegant')&&!S.tour", 90)
        ui.check("drei Stile gespeichert", all((WORK / f"gaits/{n}.json").exists() for n in server.STYLES))
        for w, h in ((1100, 700), (420, 860)):
            await size(w, h)
            ui.check(f"passt in {w}", await page.js("document.documentElement.scrollWidth<=innerWidth"))
            await shot(str(w))
        ui.check("keine Skriptfehler", not page.errors, "; ".join(page.errors))
    finally:
        task.cancel()
        studio.pool.shutdown(cancel_futures=True)
        await page.call("Browser.close")


def main():
    if not ui.EDGE:
        print("Edge fehlt, Studio-Test übersprungen")
        return 0
    shutil.rmtree(WORK, ignore_errors=True)
    profile = ROOT / ".tmp/edge-studio"
    shutil.rmtree(profile, ignore_errors=True)
    edge = subprocess.Popen([str(ui.EDGE), "--headless=new", "--mute-audio", "--remote-debugging-port=0", f"--user-data-dir={profile}", "--no-first-run",
                             "--disable-background-networking", "--disable-sync", "--enable-unsafe-swiftshader", "about:blank"],
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        asyncio.run(asyncio.wait_for(scenario(profile), 240))
    finally:
        edge.wait(15)
    return 1 if ui.failures else 0


if __name__ == "__main__":
    sys.exit(main())
