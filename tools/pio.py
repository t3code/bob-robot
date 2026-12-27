"""PlatformIO mit allen Werkzeugen und Caches im Projektordner.

    .tools/venv/Scripts/python tools/pio.py run -e bob_v11
    .tools/venv/Scripts/python tools/pio.py run -e bob_v11 -t upload
    .tools/venv/Scripts/python tools/pio.py device monitor
"""
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
from board_port import find_port  # noqa: E402

MSYS_GCC = Path("C:/msys64/ucrt64/bin")  # nur für die Umgebung "native"


def local_env():
    t = ROOT / ".tools"
    tmp = ROOT / ".tmp"
    tmp.mkdir(exist_ok=True)
    env = dict(
        os.environ,
        PLATFORMIO_CORE_DIR=str(t / "pio"),
        PIP_CACHE_DIR=str(t / "cache/pip"),
        UV_CACHE_DIR=str(t / "cache/uv"),
        IDF_TOOLS_PATH=str(t / "espressif"),
        PLATFORMIO_SETTING_ENABLE_TELEMETRY="no",
        PYTHONDONTWRITEBYTECODE="1",
        PYTHONUTF8="1",
        TMP=str(tmp),
        TEMP=str(tmp),
    )
    env.pop("MSYSTEM", None)  # idf_tools.py verweigert sonst den Start aus der Git-Bash
    if MSYS_GCC.exists():
        env["PATH"] = env["PATH"] + os.pathsep + str(MSYS_GCC)
    return env


def build_env(args):
    """Eigener Build-Ordner je Umgebung, damit parallele Builds sich nicht gegenseitig löschen."""
    env = local_env()
    names = [args[i + 1] for i, a in enumerate(args[:-1]) if a in ("-e", "--environment")]
    if len(names) == 1:
        env["PLATFORMIO_BUILD_DIR"] = str(ROOT / "firmware/.pio" / f"build-{names[0]}")
        env["PLATFORMIO_BUILD_CACHE_DIR"] = str(ROOT / ".tools/cache" / f"build-{names[0]}")
    return env


def main():
    args = sys.argv[1:]
    if args[:2] == ["device", "monitor"] and not {"-p", "--port"} & set(args):
        port = find_port(ROOT)
        if not port:
            sys.exit("BOB-Board nicht gefunden (Seriennummer in board.local prüfen).")
        args += ["-p", port]
    return subprocess.call([sys.executable, "-m", "platformio", *args], cwd=ROOT / "firmware", env=build_env(args))


if __name__ == "__main__":
    sys.exit(main())
