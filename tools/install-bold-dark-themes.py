#!/usr/bin/env python3
"""Install optional white-on-black arcade palettes into the existing RG DS UI."""
from __future__ import annotations

import argparse
import json
import re
import shutil
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FONT = "bold-dark/PressStart2P-Regular.ttf"
THEMES = {
    "red": ("#ff4e66", "#9c2435", "#40131e"),
    "blue": ("#4aa6ff", "#1d5b9d", "#102e4a"),
    "yellow": ("#ffdf36", "#8d711a", "#3b3010"),
    "green": ("#7af044", "#477b25", "#203914"),
    "purple": ("#bc7aff", "#69429d", "#2d1c49"),
    "orange": ("#ff902b", "#a35314", "#422411"),
    "teal": ("#24ead0", "#176d66", "#0b3835"),
    "pink": ("#ff63bb", "#9e3670", "#431939"),
}
BG, PANEL, INSET, WHITE = "#08090b", "#121419", "#191b22", "#ffffff"

# Translate only the new variant's drawings; never touch existing layouts,
# boot settings or artwork. Text colors are handled separately from surfaces.
def transform(node, accent, border, selected):
    if isinstance(node, list):
        return [transform(child, accent, border, selected) for child in node]
    if not isinstance(node, dict):
        return node
    if node.get("type") == "image" and re.search(r"/stack-grid-(top|bottom)\.png$", node.get("src", "")):
        return {k: node[k] for k in ("x", "y", "w", "h")} | {
            "type": "rect", "fill": BG
        }

    out = {k: transform(v, accent, border, selected) for k, v in node.items()}
    if node.get("type") == "text":
        out["font"] = "arcade"
        out["color"] = WHITE
        # 8 px and 16 px are integer multiples of the font's 8-pixel design.
        # Prefer the larger grid; the calendar/day metadata fit the smaller.
        if node.get("size", 16) <= 13:
            out["size"] = 8
        else:
            out["size"] = 16
        text = node.get("text")
        if text == "{item.title}":
            out.update(y=5, h=32, wrap=True, maxLines=2, lineHeight=16)
        elif text == "{clock}" and node.get("w") == 72:
            out.update(x=42, w=144)
        elif text == "{calendar.label}":
            out["size"] = 8
        elif text == "{item.sub}":
            out.update(y=39, h=10)
        elif text in ("{game.title}", "Starting {game.title}") and node.get("w") == 332:
            out.update(h=32, wrap=True, maxLines=2, lineHeight=16)
        return out

    tint = {
        "#303c32": BG, "#40503d": PANEL, "#53634a": INSET,
        "#879977": border, "#9cac8e": border, "#b6c5a1": accent,
        "#e2e9ca": accent, "#d2dbc0": border, "#687c5e": selected,
        "#393939": INSET, "#bcc6a7": border, "#c4d0ae": border,
    }
    for key in ("fill", "borderColor", "color", "tint"):
        val = node.get(key)
        if not isinstance(val, str):
            continue
        if val == "=sel ? hi : card":
            out[key] = "=sel ? selected : card"
            # Theme lists keep the same item rectangle, input and spacing.
            out["border"] = 2
            out["borderColor"] = "=sel ? hi : card"
        elif key == "fill" and val == "=ink":  # controller hint capsule
            out[key] = "=selected"
            out["border"] = 1
            out["borderColor"] = "=hi"
        elif key == "borderColor" and val == "=soft":
            out[key] = "=edgeColor"
        else:
            out[key] = re.sub(r"#[0-9a-fA-F]{8}\b|#[0-9a-fA-F]{6}\b",
                              lambda m: tint.get(m[0].lower(), m[0]), val)
    return out

def presets():
    layout = json.loads((ROOT / "rgds-stack-dark.json").read_text(encoding="utf-8"))
    for name, (accent, border, selected) in THEMES.items():
        theme = transform(layout, accent, border, selected)
        theme.update(
            name=f"Arcade {name.title()}",
            author="Dungeon O / AzeezOS",
            base="dark",
            accent={"base": selected, "light": accent, "dark": selected,
                    "band": border, "low": selected},
            font="arcade",
            fonts={"arcade": FONT, "regular": FONT, "medium": FONT},
            background={"dither": False},
            colors={
                "screenBg": BG, "screenBand": PANEL, "screenFrame": border,
                "ditherA": "#00000000", "ditherB": "#00000000",
                "ink": WHITE, "muted": WHITE, "line": WHITE, "navy": WHITE,
                "red": WHITE, "edge": border, "rule": border,
                "panelBand": INSET, "panelBody": PANEL, "panelLow": BG,
                "chipBand": selected, "chipBody": PANEL, "bubbleBand": selected,
                "bubbleBody": PANEL, "bubbleLow": BG, "slotOn": selected,
                "onPick": WHITE, "onPickAccent": WHITE, "settingsAccentInk": WHITE, "kbdInk": WHITE,
                "kbdBg": PANEL, "frameBorder": border, "frameBg": BG,
                "sheetBase": BG, "sheetHi": PANEL, "sheetLo": BG,
                "favBorder": accent, "favBand": selected, "favBody": PANEL,
                "favInk": WHITE, "brandBg": BG, "meterBg": PANEL,
            },
            vars={"bg": BG, "card": PANEL, "ink": WHITE, "soft": WHITE,
                  "hi": accent, "selected": selected, "edgeColor": border},
        )
        yield f"azeezos-arcade-{name}.json", theme

def install(rootfs):
    share = rootfs / "usr/share/banana/themes"
    assets = share / "bold-dark"
    assets.mkdir(parents=True, exist_ok=True)
    for name in ("OFL.txt", "PressStart2P-Regular.ttf"):
        shutil.copyfile(ROOT / "assets/bold-dark" / name, assets / name)
    for name, theme in presets():
        (share / name).write_text(json.dumps(theme, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    # There is deliberately no write to settings.conf: the new presets are opt-in.

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("rootfs", type=Path, help="Unpacked firmware root directory")
    args = parser.parse_args()
    install(args.rootfs)
