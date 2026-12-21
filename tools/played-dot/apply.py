#!/usr/bin/env python3
"""Use the existing per-game play history; do not change launch or save behavior."""
from pathlib import Path
import sys

ui = Path(sys.argv[1]) / "ui"

def add(path, anchor, replacement):
    p = ui / path
    s = p.read_text()
    assert s.count(anchor) == 1, (path, anchor, s.count(anchor))
    p.write_text(s.replace(anchor, replacement, 1))

add("rnds/RndsUI.h", "\t\tstd::string last;\n",
    "\t\tint playedJewel = 0; // 0: non-game item, 1: unplayed, 2: played\n\t\tstd::string last;\n")
add("src/library.cpp", "\t\tr.plays = std::to_string(g.plays);",
    "\t\tr.plays = std::to_string(g.plays);\n"
    "\t\tif (!systemOf(i).exts.empty()) r.playedJewel = g.plays > 0 ? 2 : 1;")
for file, include in (("rnds/RndsUI.cpp", "PlayedJewel.h"), ("src/layout.cpp", "../rnds/PlayedJewel.h")):
    p = ui / file
    p.write_text(f'#include "{include}"\n' + p.read_text())
(ui / "rnds/PlayedJewel.h").write_text(Path(__file__).with_name("PlayedJewel.h").read_text())

add("src/layout.cpp", "\t\t\tconst int fId = gameFieldIndex(f);",
    "\t\t\tif (f == \"playedJewel\") { out = EV((double)g.playedJewel); return true; }\n"
    "\t\t\tconst int fId = gameFieldIndex(f);")
add("src/layout.cpp", "\t\t\t\tif (shadow) drawLine(l, L.st, L.asc, lx + sx, ly + sy, colorFrom(shc, f.opacity));",
    """				// Game-row title only; subtitle, system rows and headings are unchanged.
				if (i == 0 && x >= 12 * f.k && w >= 48 * f.k && align == "left")
				{
					EV status, title;
					if (c.sc->lookup("item.playedJewel", status) && status.truthy() &&
						c.sc->lookup("item.title", title) && str(c, K("text")) == title.str())
						rnds::drawPlayedJewel(*m->be, (lx - 12 * f.k) * s,
							(ly + L.st.font->normalLineHeight(L.st.size) / 2 - 5 * f.k) * s,
							f.k * s, status.n == 2, f.opacity);
				}
				if (shadow) drawLine(l, L.st, L.asc, lx + sx, ly + sy, colorFrom(shc, f.opacity));""")
add("rnds/RndsUI.cpp", "\t\t\tfloat p = pop();\n\t\t\tfor (size_t i = 0; i < g.titleLines.size(); i++)",
    """			float p = pop();
			if (v == LIBRARY && n > 0 && game(ui->mGame).playedJewel)
				drawPlayedJewel(*be, X(77), X(by + 9), X(1), game(ui->mGame).playedJewel == 2);
			for (size_t i = 0; i < g.titleLines.size(); i++)""")
