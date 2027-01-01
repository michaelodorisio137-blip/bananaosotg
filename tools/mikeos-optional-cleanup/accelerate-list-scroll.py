#!/usr/bin/env python3
"""Speed up held game-list navigation, preserving tap and settings semantics."""
import sys, hashlib
from pathlib import Path
root=Path(sys.argv[1])
expected={'src/main.cpp': 'c07ca3396a4dc182cec7cccc7915d17f57ffef56ec1ff2ebf92c886cd24ef719', 'rnds/RndsUI.cpp': '595377323d88d557663c1689de12bc5e483a5ec9615dc38cea061bd552c2e347'}
def load(rel):
 p=root/rel; b=p.read_bytes(); assert hashlib.sha256(b).hexdigest()==expected[rel],rel
 return p,b.decode()
def replace(s,a,b):
 assert s.count(a)==1,(a[:100],s.count(a));return s.replace(a,b,1)
p,s=load("src/main.cpp")
s=replace(s,"\tdouble since = 0, last = 0;","""\tdouble since = 0, last = 0;
\tbool fastList = false;
\tdouble delay() const { return fastList ? 180 : 400; }
\tdouble gap(double held) const
\t{
\t\tif (!fastList) return held > 1500 ? 60 : 120;
\t\treturn held >= 1800 ? 25 : held >= 850 ? 38 : 70;
\t}""")
s=replace(s,"double held = now - since, gap = held > 1500 ? 60 : 120;\n\t\tif (held < 400 || now - last < gap)","double held = now - since;\n\t\tif (held < delay() || now - last < gap(held))")
s=replace(s,"if (held < 400) return (int)std::ceil(400 - held);\n\t\tdouble gap = held > 1500 ? 60 : 120;\n\t\treturn (int)std::max(0.0, std::ceil(last + gap - now));","if (held < delay()) return (int)std::ceil(delay() - held);\n\t\treturn (int)std::max(0.0, std::ceil(last + gap(held) - now));")
s=replace(s,"rep.key = ev.key; rep.since = rep.last = nowMs();","rep.key = ev.key; rep.since = rep.last = nowMs(); rep.fastList = false;")
s=replace(s,"rep.key = ev.key; rep.since = rep.last = now;","rep.key = ev.key; rep.since = rep.last = now; rep.fastList = ui->view() == rnds::UI::LIBRARY;")
s=replace(s,"else if (uiButton(rep.key, b) && ui->press(b)) { dirty = true; sound.play(\"scroll\"); }","else { ui->update(now); if (uiButton(rep.key, b) && ui->press(b)) { dirty = true; sound.play(\"scroll\"); } }")
p.write_text(s)
p,s=load("rnds/RndsUI.cpp")
# Keep full original easing on home; list transitions finish fast enough
# to follow navigation without the previous 420ms animation lag.
s=replace(s,"(now - st.t0) / 420.0","(now - st.t0) / (ui->mView == LIBRARY ? 125.0 : 420.0)")
s=replace(s,"(now - st.o0) / 240.0","(now - st.o0) / (ui->mView == LIBRARY ? 90.0 : 240.0)")
s=replace(s,"(now - st.g0) / 420.0","(now - st.g0) / (ui->mView == LIBRARY ? 125.0 : 420.0)")
# The draw pass used to stable-sort every ROM in the shelf on every
# animation frame, even fully transparent slots. Keep exact visible and
# fading/ghost slots in original z/DOM order; no invisible art loading.
s=replace(s,"\t\t\t\t\tint d = slots[i].d;\n\t\t\t\t\tint z =", """\t\t\t\t\tconst auto& st = slots[i];
\t\t\t\t\tif (v == LIBRARY && !st.ghost && st.toO == 0 &&
\t\t\t\t\t    (!st.otrans || st.fromO == 0 || now - st.o0 >= 90)) continue;
\t\t\t\t\tint d = slots[i].d;
\t\t\t\t\tint z =""")
s=replace(s,"if ((st.trans && now - st.t0 < 420) || (st.otrans && now - st.o0 < 240) || (st.ghost && now - st.g0 < 420)) return true;",
"""if ((st.trans && now - st.t0 < (mView == LIBRARY ? 125 : 420)) ||
\t\t\t    (st.otrans && now - st.o0 < (mView == LIBRARY ? 90 : 240)) ||
\t\t\t    (st.ghost && now - st.g0 < (mView == LIBRARY ? 125 : 420))) return true;""")
p.write_text(s)
print("PASS faster game-list repeat and easing; Home and settings repeat preserved")
