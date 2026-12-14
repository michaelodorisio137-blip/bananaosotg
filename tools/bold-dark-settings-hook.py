#!/usr/bin/env python3
"""Add an optional Settings foreground override to the matched Banana UI source."""
import argparse
from pathlib import Path

OLD = '\t\t\t{ "onPick", &SPal::onPick }, { "onPickAccent", &SPal::onPickAccent },\n'
NEW = OLD + '\t\t\t{ "settingsAccentInk", &SPal::accent }, // optional; palettes without the key retain native behavior\n'

def patch(tree):
    palette = tree / "ui/src/settings_pal.cpp"
    source = palette.read_text(encoding="utf-8")
    if NEW in source:
        return
    if source.count(OLD) != 1:
        raise SystemExit(f"Unexpected Settings renderer source: {palette}")
    palette.write_text(source.replace(OLD, NEW, 1), encoding="utf-8")

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("bananalinux", type=Path)
    patch(parser.parse_args().bananalinux)
