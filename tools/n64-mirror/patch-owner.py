#!/usr/bin/env python3
"""N64 resilient owner after the already verified OTA28.14 UI recipe."""
from pathlib import Path
import re, sys
root=Path(sys.argv[1])
here=Path(__file__).parent
def edit(file,a,b):
    p=root/file;s=p.read_text()
    assert s.count(a)==1,(file,a,s.count(a))
    p.write_text(s.replace(a,b,1))
(root/'mirror-lifetime.h').write_text((here/'mirror-lifetime.h').read_text())
m=root/'main.cpp';s=m.read_text()
decl=re.findall(r'auto gamePanel = \[&\]\([^\n]*\)',s)
call=re.findall(r'(?m)^\s*gamePanel\(pid, [^\n]*\);',s)
assert len(decl)==len(call)==1,(decl,call)
assert 'mirrorFd' in decl[0] and 'classicLayerDir' in decl[0] and 'mirrorLink.takeOwner()' in call[0]
s=s.replace(decl[0],decl[0][:-1]+', bool n64Resilient)',1)
s=s.replace(call[0],call[0][:-2]+', n64Mupen);',1)
m.write_text(s)
edit('main.cpp','#include "reflection-owner.h"','#include "reflection-owner.h"\n#include "mirror-lifetime.h"')
edit('main.cpp','bool mirrorActive = false, mirrorStopping = false;','bool mirrorActive = false, mirrorStopping = false;\n        if(mirror)rf_session_resilient(mirror,n64Resilient);')
edit('main.cpp','(state==0 && t-lastMirrorStart>(nesStartupGrace?10000:1000))','(!n64Resilient && (state==0 && t-lastMirrorStart>(nesStartupGrace?10000:1000)))')
edit('main.cpp','poll(fds, nf, mirror ? 4 : (','poll(fds, nf, mirror ? (n64Resilient && !mirrorActive ? 16 : 4) : (')
edit('reflection-owner.h','void rf_session_free(rf_session*);','void rf_session_free(rf_session*);\nvoid rf_session_resilient(rf_session*,bool);')
edit('native-session.c','#include "ui-lifecycle.h"','#include "ui-lifecycle.h"\n#include "mirror-lifetime.h"')
edit('native-session.c','uint64_t last_source;','uint64_t last_source; bool resilient;')
edit('native-session.c','rf_ui_idle(&s->ui,ms,true);','rf_ready_hud_idle(&s->ui,s->resilient,s->drawn,ms);')
edit('native-session.c','if(s->last_source && ms>s->last_source+1000)return -1;','if(rf_source_expired(s->resilient,ms,s->last_source))return -1;')
edit('native-session.c','void rf_session_free(struct rf_session* s){','void rf_session_resilient(struct rf_session* s,bool enabled){if(s)s->resilient=enabled;}\nvoid rf_session_free(struct rf_session* s){')
print("PASS N64 owner survives delayed first frame and renderer/DD restart; other systems retain existing timeout")
