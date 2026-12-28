"""Verbindung der KI zum Studio.

    python studio/say.py "Text"                       # im Chat antworten
    python studio/say.py --do '{"c":"run","on":true}' # Befehl wie aus der Oberfläche (run, weights, manual, lock, adopt, save ...)
    python studio/say.py --peek                       # Stand ansehen
    python studio/say.py --listen                     # neue Nachrichten des Nutzers ausgeben, eine je Zeile
"""
import json
import sys
import time
from pathlib import Path

from websockets.sync.client import connect

CHAT = Path(__file__).resolve().parents[1] / ".tmp/studio/chat.jsonl"


def ask(message):
    with connect("ws://127.0.0.1:8090/ws", max_size=None) as ws:
        ws.send(json.dumps(message))
        return ws.recv(timeout=60)


def listen():
    position = CHAT.stat().st_size if CHAT.exists() else 0
    while True:
        if CHAT.exists() and CHAT.stat().st_size > position:
            with CHAT.open("rb") as f:
                f.seek(position)
                data = f.read()
            data = data[:data.rfind(b"\n") + 1]
            position += len(data)
            for line in data.decode("utf-8").splitlines():
                if json.loads(line)["who"] == "du":
                    print(line, flush=True)
        time.sleep(0.5)


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")
    if sys.argv[1] == "--listen":
        listen()
    elif sys.argv[1] == "--peek":
        print(ask({"c": "peek"}))
    elif sys.argv[1] == "--do":
        print(ask(json.loads(sys.argv[2])))
    else:
        ask({"c": "chat", "text": sys.argv[1]})
