"""Baut und prüft alles:  .tools/venv/Scripts/python tools/ci.py

Die Schritte sind unabhängig und laufen gleichzeitig. Protokolle liegen in .tmp/ci-<name>.log.
"""
import os
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PY = sys.executable
JOBS = str(max(1, (os.cpu_count() or 4) - 2))

STEPS = {
    "tokens": [PY, "tools/gen_tokens.py", "--check"],
    "gestures": [PY, "tools/gen_gestures.py", "--check"],
    "gaits": [PY, "tools/gen_gaits.py", "--check"],
    "sim": [PY, "sim/run.py"],
    "web": [PY, "tools/build_web.py"],
    "web-ui": [PY, "web/dev-server/test_ui.py"],
    "studio": [PY, "studio/test_studio.py"],
    "native": [PY, "tools/ci.py", "--native-then-replay"],
    "firmware": [PY, "tools/ci.py", "--firmware"],
}


def native_then_replay():
    """Die Simulation braucht die Bewegung, die test_brain aufzeichnet."""
    code = subprocess.call([PY, "tools/pio.py", "test", "-e", "native"], cwd=ROOT)
    return code or subprocess.call([PY, "sim/replay.py"], cwd=ROOT)


def firmware():
    """Nacheinander: gleichzeitige Builds stören sich an pioarduino-build.py in .tools/arduino-libs."""
    codes = [subprocess.call([PY, "tools/pio.py", "run", "-e", env, "-j", JOBS], cwd=ROOT) for env in ("bob_v11", "bob_v10")]
    return max(map(abs, codes))


def main():
    if "--native-then-replay" in sys.argv:
        return native_then_replay()
    if "--firmware" in sys.argv:
        return firmware()
    (ROOT / ".tmp").mkdir(exist_ok=True)
    env = dict(os.environ, PYTHONUTF8="1", PYTHONDONTWRITEBYTECODE="1")
    start = time.time()
    running = {}
    for name, cmd in STEPS.items():
        log = open(ROOT / f".tmp/ci-{name}.log", "w", encoding="utf-8")
        running[name] = (subprocess.Popen(cmd, cwd=ROOT, env=env, stdout=log, stderr=subprocess.STDOUT), log)
    failed = []
    while running:
        for name, (proc, log) in list(running.items()):
            if proc.poll() is None:
                continue
            log.close()
            del running[name]
            print(f"{'OK    ' if proc.returncode == 0 else 'FEHLER'} {name} ({time.time() - start:.0f} s)", flush=True)
            if proc.returncode:
                failed.append(name)
        time.sleep(0.2)
    for name in failed:
        print(f"\n--- {name} ---\n" + "\n".join((ROOT / f".tmp/ci-{name}.log").read_text("utf-8", "replace").splitlines()[-40:]))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
