#!/usr/bin/env python3
"""Build the exact P1-derived L3 event/renderer/frontend ownership code."""
from pathlib import Path
import sys, tempfile, subprocess
root=Path(sys.argv[1]).resolve()
lib=(root/'libretro/libretro.c').read_text()
controller=(root/'custom/mupen64plus-core/plugin/emulate_game_controller_via_libretro.c').read_text()
start=lib.index('enum {MIKE_L3_IDLE=')
end=lib.index('static void update_variables(',start)
actual=lib[start:end]
assert controller.count('if(Control==0) mike_n64_filter_l3(!!(ret & (1<<RETRO_DEVICE_ID_JOYPAD_L3)),')==1
assert '!!(ret & (1<<RETRO_DEVICE_ID_JOYPAD_R3)));' in controller
assert lib.index('update_variables(false);',lib.index('void retro_run (void)'))<lib.index('mike_filter_l3_apply();',lib.index('void retro_run (void)'))<lib.index('co_switch(game_thread);',lib.index('void retro_run (void)'))
assert lib.index('mike_filter_l3_reset();',lib.index('bool retro_load_game('))<lib.index('update_variables(true);',lib.index('bool retro_load_game('))
body=r'''
#include <stdbool.h>
#include <stdint.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "libretro.h"
#define CORE_NAME "mupen64plus"
#define RDP_PLUGIN_GLIDEN64 1
static unsigned current_rdp_type=1,bilinearMode=0,mike_transition=0;
static retro_time_t stamp=1000000;
static retro_time_t now(void){return stamp;}
static struct retro_perf_callback perf_cb={.get_time_usec=now};
static bool boot=false,initializing=false,supported=true;
static bool mike_dd_boot_active(void){ return boot; }
static unsigned menu_calls=0, renderer_calls=0, last_mode=0;
static const char* last_value="3point";
static bool env(unsigned cmd,void* data) {
    assert(cmd==RETRO_ENVIRONMENT_SET_VARIABLE);
    struct retro_variable* var=data;
    assert(!strcmp(var->key,"mupen64plus-BilinearMode"));
    ++menu_calls;
    if(!supported) return false;
    last_value=var->value;
    assert(!strcmp(last_value,"nearest") || !strcmp(last_value,"standard") || !strcmp(last_value,"3point"));
    return true;
}
static retro_environment_t environ_cb=env;
static void gln64RequestTextureMode(unsigned mode){++renderer_calls;last_mode=mode;}
'''+actual+r'''
static void sample(bool l3,bool r3) { mike_n64_filter_l3(l3,r3); }
static void press(void){sample(false,false);sample(true,false);stamp+=50000;sample(false,false);}
static void expect(unsigned mode,const char* text,unsigned n) {
    assert(bilinearMode==mode);
    assert(last_mode==mode);
    assert(!strcmp(last_value,text));
    assert(renderer_calls==n);
}
int main(void) {
    mike_filter_l3_reset();
    for(unsigned i=0;i<300;++i){sample(true,false);mike_filter_l3_apply();}
    assert(renderer_calls==0 && menu_calls==0); // held at startup
    sample(false,false);sample(true,false);mike_filter_l3_apply();
    assert(renderer_calls==0); // wait for release so R3 may join
    for(unsigned i=0;i<300;++i){sample(true,false);mike_filter_l3_apply();}
    assert(renderer_calls==0); // hold never repeats
    stamp+=55000;sample(false,false);mike_filter_l3_apply();expect(4,"nearest",1);
    press(); mike_filter_l3_apply(); expect(1,"standard",2);
    press(); mike_filter_l3_apply(); expect(0,"3point",3);
    press(); press(); mike_filter_l3_apply(); expect(1,"standard",4);
    press();press();press();mike_filter_l3_apply();expect(1,"standard",4); // no unnecessary build

    // Diagnostic R3+L3 chord, both press/release orders and simultaneous.
    sample(true,true);sample(false,false);mike_filter_l3_apply();expect(1,"standard",4);
    sample(true,false);sample(true,true);sample(true,false);sample(false,false);
    mike_filter_l3_apply();expect(1,"standard",4);
    sample(false,true);sample(true,true);sample(false,true);sample(false,false);
    mike_filter_l3_apply();expect(1,"standard",4);
    sample(true,false);sample(false,true);sample(false,false);mike_filter_l3_apply();expect(1,"standard",4);
    // No filter change if the core paused long enough to miss an overlap.
    sample(true,false);stamp+=800000;sample(false,false);mike_filter_l3_apply();expect(1,"standard",4);
    perf_cb.get_time_usec=NULL;
    sample(true,true);sample(false,false);mike_filter_l3_apply();expect(1,"standard",4);
    perf_cb.get_time_usec=now;
 
    boot=true;sample(true,false);mike_filter_l3_apply();expect(1,"standard",4);
    boot=false;sample(true,false);sample(false,false);mike_filter_l3_apply();expect(1,"standard",4);
    mike_transition=1;sample(true,false);mike_filter_l3_apply();expect(1,"standard",4);
    mike_transition=0;sample(true,false);sample(false,false);mike_filter_l3_apply();expect(1,"standard",4);
    press();boot=true;mike_filter_l3_apply();boot=false;expect(1,"standard",4);
    initializing=true;press();mike_filter_l3_apply();initializing=false;expect(1,"standard",4);
    current_rdp_type=2;press();mike_filter_l3_apply();current_rdp_type=1;expect(1,"standard",4);
    supported=false;press();mike_filter_l3_apply();expect(1,"standard",4);
    assert(menu_calls==renderer_calls+1);supported=true;
    press();mike_filter_l3_apply();expect(0,"3point",5);
    // Main thread applied a new user menu choice before consuming L3.
    bilinearMode=4;press();mike_filter_l3_apply();expect(1,"standard",6);
    press();mike_filter_l3_reset();sample(true,false);sample(false,false);mike_filter_l3_apply();expect(1,"standard",6);
    press();mike_filter_l3_apply();expect(0,"3point",7);
    puts("PASS P1 L3: single standalone tap, diagnostic R3+L3 chord orders/long capture ignored, 3 modes, startup/reset/64DD/transition guards, unsupported frontend and alternate RDP safe");
}
'''
with tempfile.TemporaryDirectory() as d:
    p=Path(d)/'l3.c';p.write_text(body);exe=p.with_suffix('')
    subprocess.run(['cc','-std=c99','-O2','-I'+str(root/'libretro-common/include'),str(p),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
