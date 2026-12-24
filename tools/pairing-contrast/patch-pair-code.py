from pathlib import Path
import sys
root=Path(sys.argv[1])
p=root/'settings.cpp'
s=p.read_text()
anchor='#include "settings.h"'
assert s.count(anchor)==1
s=s.replace(anchor,anchor+'\n#include "mikeos-pair-code.h"',1)
anchor='std::string help = helpOf(sel);\n\t\tif (cur.key == "scrape" && scraping())'
assert s.count(anchor)==1
s=s.replace(anchor,'''std::string help = helpOf(sel);
        const auto pairCode = cur.section=="Remote assistance" ? readLine("/run/banana/mikeos-assist/transport-code") : std::string();
        if (mikeos_pairing::paint(pairCode,44,208,[&](int x,int y,int w,int h,bool ink) {
            be->fill(std::round(X(x)),std::round(X(y)),std::round(X(w)),std::round(X(h)),Color::hex(ink?0xffffff:0x000000));
        })) {
            helpText("Private pairing code. Send to Dawnie only.", 274, HELP_BOTTOM, p.muted);
        }
        else if (cur.key == "scrape" && scraping())''',1)
p.write_text(s)
(root/'mikeos-pair-code.h').write_text(Path(__file__).with_name('pair-code.h').read_text())
# Open the actual private assistance page in headless CI only.
p=root/'main.cpp'
s=p.read_text();anchor='else if (op == "setup")';assert s.count(anchor)==1
s=s.replace(anchor,'''else if (op == "assistpairtest" && getenv("MIKEOS_ASSIST_PAIR_TEST"))
        {
            settings.openSection("Remote assistance");
            settings.press(Key::DOWN);
        }
        else if (op == "setup")''',1)
p.write_text(s)
