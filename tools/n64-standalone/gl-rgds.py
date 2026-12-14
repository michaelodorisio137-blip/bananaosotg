"""Apply the opt-in RG DS GLideN64 candidate to the pinned plugin."""
from pathlib import Path
import sys

source = Path(sys.argv[1]) / "src"

def replace(name, old, new):
    p = source / name
    s = p.read_text()
    if s.count(old) != 1:
        raise SystemExit(f"{name}: unexpected source for {old!r}")
    p.write_text(s.replace(old, new))

replace("Performance.cpp", '#include "Performance.h"', '#include "Performance.h"\n#include "AzeezEdge.h"\n#include <cstdio>')
replace("Performance.cpp", "\tif (m_enabled)\n",
        '\tm_enabled = m_enabled || edge::optIn("AZEEZ_N64_FRAME_STATS");\n\tif (m_enabled)\n')
replace("Performance.cpp", "\tif (elapsed < 0.5)\n",
        '\tconst bool log = edge::optIn("AZEEZ_N64_FRAME_STATS");\n\tif (elapsed < (log ? 5.0 : 0.5))\n')
replace("Performance.cpp", "\tm_fps = (f32)(m_frames / elapsed);",
        '\tm_fps = (f32)(m_frames / elapsed);\n\tif (log)\n\t\tstd::fprintf(stderr, "AZN64 OpenGL: %.1f VI/s; %.1f VI-origin changes/s\\n", m_vis, m_fps);')
