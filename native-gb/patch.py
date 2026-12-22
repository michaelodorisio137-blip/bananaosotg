#!/usr/bin/env python3
from pathlib import Path
import sys
p = Path(sys.argv[1]) / "Core/display.c"
s = p.read_text()
anchor = "        mode_3_start:\n"
if s.count(anchor) != 1:
    raise SystemExit("SameBoy PPU hook mismatch")
s = "/* AzeezOS read-only render observer */\n#include \"gb.h\"\nextern void azgb_capture_line(GB_gameboy_t *, unsigned);\n" + s.replace(anchor, anchor + "            azgb_capture_line(gb, gb->current_line);\n", 1)
p.write_text(s)
