#!/usr/bin/env python3
"""Source-anchored unit scenarios and optional authentic host fixture regression.

Pass a path to the Mupen source. --logs expects the four local harness runs.
Never opens or exports ROM, save, IPL, or actual audio.
"""
from pathlib import Path
import re, subprocess, sys, tempfile
root = Path(sys.argv[1])
main = (root/'mupen64plus-core/src/main/main.c').read_text()
interrupt = (root/'mupen64plus-core/src/device/r4300/interrupt.c').read_text()
globals_ = main[main.index('static unsigned mike_cart_count_per_op;'):main.index('#include "api/config.h"')]
restore = main[main.index('void mike_restore_cart_cpu_timing('):main.index('m64p_error main_run(void)')]
init = main[main.index('    if (mike_reset_boot && dd_rom_size && dd_idisk && !netplay_is_init())'):main.index('    init_device(&g_dev,')]
assert main.index('mike_boot_cpu_pending = false;', main.index('m64p_error main_run(void)')) < main.index('    emumode = r4300_emumode;', main.index('m64p_error main_run(void)'))
reset = interrupt[interrupt.index('void reset_hard_handler'):interrupt.index('static void call_interrupt_handler')]
assert reset.index('mike_restore_cart_cpu_timing(dev);') < reset.index('poweron_device(dev);') < reset.index('invalidate_r4300_cached_code') < reset.index('new_dynarec_init();')
c = '''
#include <stdbool.h>
#include <stddef.h>
#include <assert.h>
#include <stdio.h>
#define DebugMessage(...) ((void)0)
struct device {struct {struct {unsigned count_per_op,count_per_op_denom_pot;} cp0;} r4300;};
static bool netplay, handoff;
static bool netplay_is_init(void) {return netplay;}
static bool mike_dd_boot_handoff(void) {return handoff;}
''' + globals_ + restore + '''
static void begin(bool mike_reset_boot,unsigned dd_rom_size,void* dd_idisk, unsigned* o,unsigned* d)
{
    mike_boot_cpu_pending=false;
    unsigned count_per_op=*o,count_per_op_denom_pot=*d;
''' + init + '''
    *o=count_per_op;*d=count_per_op_denom_pot;
}
int main(void) {
    unsigned scenarios=0;
    for (unsigned c=1;c<=4;++c) for(unsigned d=0;d<=20;++d)
    for(unsigned mask=0;mask<16;++mask) {
        bool boot=mask&1,ipl=mask&2,disk=mask&4;
        netplay=mask&8;
        bool applies=boot && ipl && disk && !netplay;
        unsigned o=c,p=d;
        begin(boot,ipl?1:0,disk?(void*)1:NULL,&o,&p);
        assert(o==(applies?2:c) && p==(applies?0:d));
        struct device dev={{{o,p}}};
        handoff=false;
        mike_restore_cart_cpu_timing(&dev); /* concealed IPL reset */
        assert(dev.r4300.cp0.count_per_op==o && dev.r4300.cp0.count_per_op_denom_pot==p);
        handoff=true;
        mike_restore_cart_cpu_timing(&dev); /* original cartridge reset */
        assert(dev.r4300.cp0.count_per_op==c && dev.r4300.cp0.count_per_op_denom_pot==d);
        dev.r4300.cp0.count_per_op=9; /* verify no stale override on later resets */
        mike_restore_cart_cpu_timing(&dev);
        assert(dev.r4300.cp0.count_per_op==9);
        ++scenarios;
    }
    printf("PASS %u actual-source phase and fallback cases; no stale override\\n",scenarios);
    return 0;
}
'''
with tempfile.TemporaryDirectory() as d:
    p=Path(d)/'check.c';p.write_text(c);e=p.with_suffix('')
    subprocess.run(['cc','-O2','-Wall','-Werror',str(p),'-o',str(e)],check=True)
    subprocess.run([str(e)],check=True)

if len(sys.argv)>2:
    logs=Path(sys.argv[2]); runs={}
    for tag in ('baseline1','baseline2','candidate1','candidate2'):
        raw=(logs/(tag+'.log')).read_text()
        result=re.search(r'^RESULT frames=(\d+) draws=(\d+) changed=\d+ nonblack=\d+ empty=(\d+) inserted=(\d+) handoff=(\d+)$',raw,re.M)
        assert result,tag
        frames,draws,empty,inserted,handoff=map(int,result.groups())
        assert frames==draws==1300 and 0<empty<inserted<handoff<frames
        records={int(i):(int(rgb_sum),int(peak),int(nonblack)) for i,rgb_sum,peak,nonblack in re.findall(r'^FRAME (\d+) sum (\d+) audiopeak (\d+) nonblack (\d+)$',raw,re.M)}
        if tag.startswith('candidate'):
            c=tag[-1]
            assert f'CPU timing isolated (2/0), pending cartridge ({c}/0)' in raw
            assert f'cartridge CPU timing restored ({c}/0)' in raw
            assert any(peak>0 for i,(rgb,peak,n) in records.items() if i<350)
            assert all(rgb==peak==n==0 for i,(rgb,peak,n) in records.items() if 650<=i<=715)
        runs[tag]=(empty,inserted,handoff,records)
    normal_boot=runs['baseline2']
    for tag in ('candidate1','candidate2'):
        empty,inserted,handoff,records=runs[tag]
        assert (empty,handoff)==(normal_boot[0],normal_boot[2])
        for vi,v in records.items():
            if vi<=329: assert (v[0],v[2])==(normal_boot[3][vi][0],normal_boot[3][vi][2]),(tag,vi)
    assert runs['baseline1'][0] != runs['baseline2'][0]
    print('PASS authentic IPL 4 x 1300 callbacks; normal IPL animation RGB sums, audible first boot, hidden second boot, effective cartridge count restored')
