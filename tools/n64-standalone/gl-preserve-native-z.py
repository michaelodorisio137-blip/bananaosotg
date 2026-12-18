#!/usr/bin/env python3
"""Keep expanded-only primitives out of the original software Z buffer."""
import sys
from pathlib import Path
p=Path(sys.argv[1]) / "src/SoftwareRender.cpp"
s=p.read_text()
def replace(old,new):
    global s
    assert s.count(old)==1, old
    s=s.replace(old,new)
replace("\t\tu32 orbits = 0;\n\t\tu32 modify = 0;",
        "\t\tu32 orbits = 0;\n\t\tu32 nativeCommon = ~0u;\n\t\tu32 modify = 0;")
replace("\t\t\torbits |= vsrc[j]->clip;\n\t\t\tmodify |=",
        "\t\t\torbits |= vsrc[j]->clip;\n\t\t\tnativeCommon &= vsrc[j]->clip;\n\t\t\tmodify |=")
replace("\t\t\tif (splitDepth) {\n\t\t\t\tnativeDepthVertices.clear();",
        """\t\t\t// The stock triangle gate rejects shared native clip bits.
\t\t\t// The native software clipper can retain those triangles due to
\t\t\t// its wider guard band. Keep their new color, not their depth.
\t\t\tif (splitDepth && nativeCommon == 0) {
\t\t\t\tnativeDepthVertices.clear();""")
p.write_text(s)
