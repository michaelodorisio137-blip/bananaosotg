#!/usr/bin/env python3
"""Add shared static rainbow menu glyphs only at native UI text-cache misses."""
from pathlib import Path
import shutil,sys
ui=Path(sys.argv[1])
here=Path(__file__).resolve().parent
shutil.copyfile(here/"global-menu-text.h",ui/"src/global-menu-text.h")
shutil.copyfile(here/"mirror-hud.h",ui/"src/mirror-hud.h")
def edit(path,pairs,include):
    p=ui/path
    s=p.read_text()
    for a,b in pairs:
        if s.count(a)!=1:raise RuntimeError(f"{path}: expected exactly one {a!r}")
        s=s.replace(a,b,1)
    p.write_text('#include "'+include+'"\n'+s)
edit("rnds/RndsUI.cpp",[
 ("TextBitmap tb = renderLine(l, tstyle(t), s, baseline(t, lh), qx / 8.0f, qy / 8.0f);","TextBitmap tb = mikeos_menu_text::render(l, tstyle(t), s, baseline(t, lh), qx / 8.0f, qy / 8.0f);"),
 ("Color tint(c.r, c.g, c.b, c.a * (xf ? xf->alpha : 1));","Color tint=mikeos_menu_text::tint(Color(c.r, c.g, c.b, c.a * (xf ? xf->alpha : 1)));")
], "../src/global-menu-text.h")
edit("src/settings.cpp",[
 ("rnds::TextBitmap tb = rnds::renderLine(l, st, s, asc + std::floor((lh - (asc + desc)) / 2));","rnds::TextBitmap tb = mikeos_menu_text::render(l, st, s, asc + std::floor((lh - (asc + desc)) / 2));"),
 ("(float)cc.tex->w, (float)cc.tex->h, c);\n\t\treturn cc.w;","(float)cc.tex->w, (float)cc.tex->h, mikeos_menu_text::tint(c));\n\t\treturn cc.w;")
],"global-menu-text.h")
edit("src/layout.cpp",[
 ("rnds::TextBitmap tb = rnds::renderLine(l, st, s, asc);","rnds::TextBitmap tb = mikeos_menu_text::render(l, st, s, asc);"),
 ("(float)tt.tex->w, (float)tt.tex->h, col);","(float)tt.tex->w, (float)tt.tex->h, mikeos_menu_text::tint(col));")
],"global-menu-text.h")
edit("src/carts.cpp",[
 ("rnds::TextBitmap tb = rnds::renderLine(l, st, s, asc);","rnds::TextBitmap tb = mikeos_menu_text::render(l, st, s, asc);"),
 ("(float)tt.tex->w, (float)tt.tex->h, rnds::Color::hex(rgb, alpha));","(float)tt.tex->w, (float)tt.tex->h, mikeos_menu_text::tint(rnds::Color::hex(rgb, alpha)));")
],"global-menu-text.h")
p=ui/"rnds/RndsRaster.cpp"
src=p.read_text()
a='FILE* f = fopen(path.c_str(), "rb");'
start=src.index('std::shared_ptr<Font> Font::load(const std::string& path)')
end=src.index('Font::~Font()',start)
body=src[start:end]
assert body.count(a)==1
body=body.replace(a,'''FILE* f = nullptr;
        if (path.find("PixelifySans-Regular.ttf") != std::string::npos ||
            path.find("PixelifySans-Medium.ttf") != std::string::npos)
            f = fopen("/usr/share/banana/banana/fonts/Inter-Medium.ttf", "rb");
        if (!f) f = fopen(path.c_str(), "rb");''',1)
p.write_text(src[:start]+body+src[end:])
print("MikeOS: static native rainbow text for Pixel, layout, cart library and Settings; existing cache and glyph fallback.")
