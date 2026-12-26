from pathlib import Path
import sys,shutil
r=Path(sys.argv[1]);p=r/'t2mgba.c';s=p.read_text()
def rep(a,b):
 global s
 assert s.count(a)==1,(a,s.count(a));s=s.replace(a,b,1)
shutil.copy(Path(__file__).with_name("speed-probe.h"),r/"speed-probe.h")
rep('#include "az-polygon-trace.h"','#include "az-polygon-trace.h"\n#include "speed-probe.h"')
rep('int previous_ff=fast_forward,was_rewinding=0;','int previous_ff=fast_forward,was_rewinding=0;\n    struct speed_probe speed={0};')
rep('        double a=now();int advance=rewind_mem?rewind_step(c):1;','        double sp0=sp_begin(&speed),spRun=sp0;\n        double a=now();int advance=rewind_mem?rewind_step(c):1;')
rep('if(advance){c->runFrame(c);azDkcCapture(c);azTraceTick();mp_tick(c);}double b=now();','if(advance){c->runFrame(c);spRun=sp_stamp(&speed);azDkcCapture(c);azTraceTick();mp_tick(c);}double b=now();double sp1=sp_stamp(&speed);')
rep('        present(tex,w,scanout_vao,0);','        double spCompose=sp_stamp(&speed);\n        present(tex,w,scanout_vao,0);')
rep('        double z=now();','        double z=now();double sp2=sp_stamp(&speed);')
rep('        run+=b-a;draw+=z-b;sound+=now()-z;','        run+=b-a;draw+=z-b;sound+=now()-z;\n        double sp3=sp_stamp(&speed);')
rep('if(t-deadline>period*3)deadline=t;','if(t-deadline>period*3)deadline=t;\n        if(speed.enabled){double end=sp_stamp(&speed);sp_finish(&speed,"speed-gba.json",raster_scale==1?240:480,advance?1:0,(fast_forward?2.:1.)/period,sp1-sp0,advance?sp1-spRun:0,spCompose-sp1,sp2-spCompose,sp3-sp2,end-sp3,end-sp0,end);}')
p.write_text(s)
