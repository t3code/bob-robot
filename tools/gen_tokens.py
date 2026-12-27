"""Erzeugt CSS und C-Header aus design/tokens.json.  --check: nur prüfen, ob beide aktuell sind."""
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
NOTE = "Erzeugt aus design/tokens.json mit tools/gen_tokens.py. Nicht von Hand ändern."


def kebab(name):
    return re.sub(r"([A-Z])", lambda m: "-" + m[1].lower(), name)


def pascal(name):
    return name[0].upper() + name[1:]


def render(tokens):
    for name, value in tokens["color"].items():
        if not re.fullmatch(r"#[0-9A-F]{6}", value):
            raise ValueError(f"Farbe {name}: {value} ist nicht #RRGGBB")
    css = [f"/* {NOTE} */", ":root {"]
    css += [f"  --color-{kebab(k)}: {v};" for k, v in tokens["color"].items()]
    css += [f"  --size-{kebab(k)}: {v}px;" for k, v in tokens["sizePx"].items()]
    css += ["}", ""]
    hdr = [f"// {NOTE}", "#pragma once", "#include <cstdint>", "", "namespace tokens {"]
    hdr += [f"constexpr uint32_t kColor{pascal(k)}Rgb = 0x{v[1:]};" for k, v in tokens["color"].items()]
    hdr += [f"constexpr int16_t k{pascal(k)}Px = {v};" for k, v in tokens["sizePx"].items()]
    hdr += ["}  // namespace tokens", ""]
    return {
        ROOT / "web/tokens.css": "\n".join(css),
        ROOT / "firmware/include/design_tokens.h": "\n".join(hdr),
    }


def main():
    out = render(json.loads((ROOT / "design/tokens.json").read_text(encoding="utf-8")))
    if "--check" in sys.argv:
        stale = [p for p, text in out.items() if not p.exists() or p.read_text(encoding="utf-8") != text]
        for p in stale:
            print(f"veraltet: {p.relative_to(ROOT)}  ->  python tools/gen_tokens.py")
        return 1 if stale else 0
    for p, text in out.items():
        p.write_text(text, encoding="utf-8", newline="\n")
        print(p.relative_to(ROOT))
    return 0


if __name__ == "__main__":
    sys.exit(main())
