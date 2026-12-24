#!/usr/bin/env python3
from pathlib import Path
import sys
root=Path(sys.argv[1])
p=root/'water.h'
s=p.read_text()
a=' w->shown=true;w->last_activity=water_ms();return true;'
b=' water_start_hidden(w,water_ms());return true;'
assert s.count(a)==1
n='static bool water_visible('
assert s.count(n)==1
s=s.replace(n, 'static void water_start_hidden(struct water_ctx*w,uint64_t now){w->shown=false;w->last_activity=now;w->tapped=false;w->last_tap=0;}\n'+n)
s=s.replace(a,b)
assert s.count('water_start_hidden(w,water_ms());')==1
p.write_text(s)
p=root/'water_test.c'
s=p.read_text()
a='SDL_AtomicSet(&w.running,1);w.shown=false;water_publish(&w,240,0,layers);'
b='SDL_AtomicSet(&w.running,1);w.shown=true;w.tapped=true;w.last_tap=25;water_start_hidden(&w,100);assert(!water_visible(&w,100)&&!w.tapped&&w.last_activity==100);water_publish(&w,240,0,layers);assert(w.slots[0].overlay==0);'
assert s.count(a)==1
p.write_text(s.replace(a,b))
print('PASS exact GameMan initializer and startup fixture changed; double-tap, timeout and pixel fixtures unchanged')
