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

# Route physical sensor tile output directly to the emulated cart's image RAM.
p = Path(sys.argv[1]) / "Core/camera.c"
s = p.read_text()
anchor = "uint8_t GB_camera_read_image(GB_gameboy_t *gb, uint16_t addr)\n{"
if s.count(anchor) != 1:
    raise SystemExit("SameBoy camera hook mismatch")
s = s.replace(anchor, "extern bool azgb_camera_tile(GB_gameboy_t *, uint16_t, uint8_t *);\n"+anchor+"\n    uint8_t physical;\n    if (azgb_camera_tile(gb, addr, &physical)) return physical;", 1)
p.write_text(s)
