"""PlatformIO-Extra-Script: flasht nur das Board aus board.local, nie ein anderes ESP32-Gerät."""
import sys
from pathlib import Path

Import("env")  # noqa: F821
root = Path(env.subst("$PROJECT_DIR")).parent  # noqa: F821
sys.path.insert(0, str(root / "tools"))
from board_port import find_port  # noqa: E402

if {"upload", "uploadfs", "erase", "uploadfsota"} & set(COMMAND_LINE_TARGETS):  # noqa: F821
    port = find_port(root)
    if not port:
        sys.stderr.write("Abbruch: BOB-Board nicht gefunden (Seriennummer in board.local prüfen).\n")
        env.Exit(1)  # noqa: F821
    print(f"BOB-Board an {port}")
    env.Replace(UPLOAD_PORT=port)  # noqa: F821
