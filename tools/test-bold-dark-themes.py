#!/usr/bin/env python3
"""Verify all opt-in palettes install, stay dark, and preserve text contrast."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "tools/install-bold-dark-themes.py"
COLORS = ("red", "blue", "yellow", "green", "purple", "orange", "teal", "pink")

def luminance(color):
    values = [int(color[x:x + 2], 16) / 255 for x in (1, 3, 5)]
    linear = [v / 12.92 if v <= .04045 else ((v + .055) / 1.055) ** 2.4 for v in values]
    return sum(x * y for x, y in zip(linear, (.2126, .7152, .0722)))

def walk(x):
    if isinstance(x, dict):
        yield x
        for value in x.values():
            yield from walk(value)
    elif isinstance(x, list):
        for value in x:
            yield from walk(value)

def ratio(a, b):
    a, b = sorted((luminance(a), luminance(b)))
    return (b + .05) / (a + .05)

def check():
    with tempfile.TemporaryDirectory() as temp:
        root = Path(temp)
        theme_dir = root / "usr/share/banana/themes"
        theme_dir.mkdir(parents=True)
        old = [theme_dir / f for f in ("rgds-stack-dark.json", "rgds-ds-classic.json", "dungeon-word.png")]
        for p in old:
            p.write_text(p.name)
        baseline = {p: hashlib.sha256(p.read_bytes()).digest() for p in old}
        settings = root / "data/banana/settings.conf"
        settings.parent.mkdir(parents=True)
        settings.write_text("theme = user:rgds-stack-dark\n")
        subprocess.run([sys.executable, str(SCRIPT), str(root)], check=True)
        for p in old:
            assert hashlib.sha256(p.read_bytes()).digest() == baseline[p], p
        assert settings.read_text() == "theme = user:rgds-stack-dark\n"
        assert len(list(theme_dir.glob("azeezos-arcade-*.json"))) == len(COLORS)
        assert (theme_dir / "bold-dark/OFL.txt").is_file()
        accents = set()
        for name in COLORS:
            d = json.loads((theme_dir / f"azeezos-arcade-{name}.json").read_text())
            assert d["name"] == f"Arcade {name.title()}"
            for font in d["fonts"].values():
                assert (theme_dir / font).read_bytes()[:4] == b"\x00\x01\x00\x00"
            assert len(d["screens"]["home"]["top"]) > 2 and len(d["screens"]["library"]["bottom"]) > 2
            assert all(t["color"] == "#ffffff" and t["font"] == "arcade"
                       for t in walk(d) if t.get("type") == "text")
            for role in ("ink", "muted", "onPick", "onPickAccent", "settingsAccentInk", "favInk"):
                assert d["colors"][role] == "#ffffff"
            for bg in ("bg", "card", "selected"):
                assert ratio("#ffffff", d["vars"][bg]) >= 7.0
            assert ratio(d["vars"]["hi"], d["vars"]["bg"]) >= 4.5
            accents.add(d["vars"]["hi"])
            assert next(t for t in walk(d) if t.get("text") == "{item.title}")["maxLines"] == 2
        assert len(accents) == len(COLORS)
    print("PASS: eight installable arcade presets; white text, seven-to-one contrast, unchanged legacy assets/settings and long-title wrapping")

if __name__ == "__main__":
    check()
