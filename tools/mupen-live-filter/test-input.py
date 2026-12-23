#!/usr/bin/env python3
"""Compile and exercise the exact modified input functions from pinned source."""
from pathlib import Path
import tempfile, subprocess, sys
root=Path(sys.argv[1]).resolve()
p=root/'custom/mupen64plus-core/plugin/emulate_game_controller_via_libretro.c'
s=p.read_text()
def function(start):
    i=s.index(start); b=s.index('{',i); depth=1;j=b+1
    while depth:
        depth+=(s[j]=='{')-(s[j]=='}');j+=1
    return s[i:j]
original=s[s.index('#define ASTICK_MAX'):s.index('static void inputGetKeys_reuse',s.index('#define ASTICK_MAX'))]
body=r'''
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <math.h>
#include <libretro.h>
#include "api/m64p_plugin.h"
#define ROUND(x) floor((x)+0.5)
static bool libretro_supports_bitmasks=true, mike_swap_left=false, alternate_mapping=false;
static int astick_deadzone=0, astick_sensitivity=100;
static int r_cbutton=RETRO_DEVICE_ID_JOYPAD_A,l_cbutton=RETRO_DEVICE_ID_JOYPAD_Y,d_cbutton=RETRO_DEVICE_ID_JOYPAD_B,u_cbutton=RETRO_DEVICE_ID_JOYPAD_X;
static int16_t mask, lx,ly,rx,ry;
static int16_t callback(unsigned port,unsigned dev,unsigned idx,unsigned id) {
    (void)port;
    if (dev==RETRO_DEVICE_JOYPAD) return id==RETRO_DEVICE_ID_JOYPAD_MASK ? mask : !!(mask&(1<<id));
    if (dev==RETRO_DEVICE_ANALOG) return idx==RETRO_DEVICE_INDEX_ANALOG_LEFT ? (id==RETRO_DEVICE_ID_ANALOG_X?lx:ly):(id==RETRO_DEVICE_ID_ANALOG_X?rx:ry);
    return 0;
}
static retro_input_state_t input_cb=callback;
'''+original+function('static void inputGetKeys_reuse(int16_t analogX, int16_t analogY, int Control, BUTTONS* Keys)\n{')+'\n'+function('void inputGetKeys_default( int Control, BUTTONS *Keys )\n{')+r'''
int main(void) {
    int bits=(1<<RETRO_DEVICE_ID_JOYPAD_START)|(1<<RETRO_DEVICE_ID_JOYPAD_L2)|(1<<RETRO_DEVICE_ID_JOYPAD_B)|(1<<RETRO_DEVICE_ID_JOYPAD_R);
    mask=bits | (1<<RETRO_DEVICE_ID_JOYPAD_RIGHT) | (1<<RETRO_DEVICE_ID_JOYPAD_UP);
    lx=-20000;ly=20000;rx=20000;ry=-20000;
    BUTTONS normal,swap,p2;
    inputGetKeys_default(0,&normal);
    assert(normal.R_DPAD&&normal.U_DPAD&&!normal.L_DPAD&&!normal.D_DPAD&&normal.X_AXIS<0&&normal.Y_AXIS<0);
    mike_swap_left=true;
    inputGetKeys_default(0,&swap);inputGetKeys_default(1,&p2);
    assert(p2.Value==normal.Value);
    assert(!swap.R_DPAD&&!swap.U_DPAD&&swap.L_DPAD&&swap.D_DPAD);
    assert(swap.X_AXIS==80&&swap.Y_AXIS==80);
    assert((normal.Value&0xfff0)==(swap.Value&0xfff0));
    for(int mode=0;mode<2;mode++){
        libretro_supports_bitmasks=mode;
        for(int n=0;n<16;n++){
            mask=(n&1?1<<RETRO_DEVICE_ID_JOYPAD_RIGHT:0)|(n&2?1<<RETRO_DEVICE_ID_JOYPAD_LEFT:0)|(n&4?1<<RETRO_DEVICE_ID_JOYPAD_DOWN:0)|(n&8?1<<RETRO_DEVICE_ID_JOYPAD_UP:0);
            lx=ly=0;inputGetKeys_default(0,&swap);
            assert(swap.X_AXIS==80*((!!(n&1))-(!!(n&2))));
            assert(swap.Y_AXIS==80*((!!(n&8))-(!!(n&4))));
            assert(!(swap.Value&0xf));
        }
        mask=0;
        for(int v=-16385;v<=16385;v+=1){
            if(v>-16383&&v<16383&&v!=0)continue;
            lx=ly=v;inputGetKeys_default(0,&swap);
            assert(swap.L_DPAD==(v<-16384)&&swap.R_DPAD==(v>16384));
            assert(swap.U_DPAD==(v<-16384)&&swap.D_DPAD==(v>16384));
            assert(swap.X_AXIS==0&&swap.Y_AXIS==0);
        }
    }
    mike_swap_left=false;
    mask=bits | (1<<RETRO_DEVICE_ID_JOYPAD_RIGHT) | (1<<RETRO_DEVICE_ID_JOYPAD_UP);
    lx=-20000;ly=20000;inputGetKeys_default(0,&p2);
    assert(p2.Value==normal.Value);
    puts("PASS actual P1 hook: all D-pad combinations, thresholds, untouched right stick/C buttons, P2 and disabled behavior");
}
'''
with tempfile.TemporaryDirectory() as d:
    c=Path(d)/'test.c';exe=Path(d)/'test';c.write_text(body)
    subprocess.run(['cc','-O2','-I'+str(root/'libretro-common/include'),'-I'+str(root/'mupen64plus-core/src'),str(c),'-lm','-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
