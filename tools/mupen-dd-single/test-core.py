#!/usr/bin/env python3
"""Compile the actual extracted reset integration routines against controlled fixtures."""
from pathlib import Path
import re, subprocess, sys, tempfile
root=Path(sys.argv[1])
def fn(path, name):
    s=(root/path).read_text()
    m=re.search(r'^(?:static )?(?:void|int) '+name+r'\([^;]*?\)\n\{',s,re.M)
    assert m,name
    at=m.end(); level=1
    while level:
        if s[at]=='{':level+=1
        elif s[at]=='}':level-=1
        at+=1
    return s[m.start():at]
plugin=fn('mupen64plus-core/src/plugin/plugin.c','mike_reconnect_rsp')
validate=fn('mupen64plus-core/src/main/savestates.c','mike_validate_savestate_header')
restore=fn('mupen64plus-core/src/main/main.c','mike_restore_cart_storage')
src=r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stddef.h>
#define HAVE_LLE 1
#define HAVE_PARALLEL_RSP 1
#define GAME_CONTROLLERS_COUNT 4
#define MEMPAK_SIZE 8
enum rsp_plugin_type { RSP_PLUGIN_NONE, RSP_PLUGIN_HLE, RSP_PLUGIN_CXD4, RSP_PLUGIN_PARALLEL };
enum rsp_plugin_type current_rsp_type;
typedef struct { void(*romClosed)(void); int id; } rsp_t;
static int closes, starts;
static void close_rsp(void) { closes++; }
static rsp_t rsp, rsp_hle={close_rsp,1}, rsp_cxd4={close_rsp,2},rsp_parallelRSP={close_rsp,3};
static void plugin_connect_rsp_api(enum rsp_plugin_type x) {current_rsp_type=x;}
static void plugin_start_rsp(void) {starts++;}
static const char* savestate_magic="M64+SAVE";
static const int savestate_latest_version=0x00010900;
static struct {char MD5[32];} ROM_SETTINGS;
typedef struct { unsigned char eeprom[8],flashram[8],sram[8],mempack[32]; } save_memory_data;
struct file_storage {unsigned char* data;};
static save_memory_data mike_boot_saves,saved_memory;
static struct file_storage *mike_eep,*mike_fla,*mike_sra,*mike_mpk,*mike_mpks;
'''+plugin+'\n'+validate+'\n'+restore+r'''
int main(void) {
    rsp=rsp_cxd4; current_rsp_type=RSP_PLUGIN_CXD4;
    mike_reconnect_rsp(RSP_PLUGIN_HLE);
    assert(rsp.id==1 && closes==1 && starts==1);
    mike_reconnect_rsp(RSP_PLUGIN_HLE);
    assert(closes==1 && starts==1);
    mike_reconnect_rsp(RSP_PLUGIN_PARALLEL);
    assert(rsp.id==3 && closes==2 && starts==2);
    mike_reconnect_rsp(RSP_PLUGIN_CXD4);
    assert(rsp.id==2 && closes==3 && starts==3);
    unsigned char state[44]={0}; memcpy(state,"M64+SAVE",8); state[9]=1; state[10]=9;
    memset(ROM_SETTINGS.MD5,'a',32); memcpy(state+12,ROM_SETTINGS.MD5,32);
    assert(mike_validate_savestate_header(state,44));
    assert(!mike_validate_savestate_header(state,43));
    state[12]='b'; assert(!mike_validate_savestate_header(state,44)); state[12]='a';
    state[9]=2; assert(!mike_validate_savestate_header(state,44)); state[9]=1;
    state[0]='X';assert(!mike_validate_savestate_header(state,44));
    memset(&saved_memory,0x5a,sizeof saved_memory); memset(&mike_boot_saves,0x33,sizeof mike_boot_saves);
    struct file_storage eep={mike_boot_saves.eeprom},fla={mike_boot_saves.flashram},sra={mike_boot_saves.sram},mpk={mike_boot_saves.mempack},mpks[4]={{0}};
    mpks[0].data=mike_boot_saves.mempack; mpks[3].data=mike_boot_saves.mempack+3*MEMPAK_SIZE;
    mike_eep=&eep; mike_fla=&fla;mike_sra=&sra;mike_mpk=&mpk;mike_mpks=mpks;
    eep.data[0]=99; mpks[0].data[0]=99; assert(saved_memory.eeprom[0]==0x5a && saved_memory.mempack[0]==0x5a);
    mike_restore_cart_storage();
    assert(eep.data==saved_memory.eeprom && fla.data==saved_memory.flashram && sra.data==saved_memory.sram && mpk.data==saved_memory.mempack);
    assert(mpks[0].data==saved_memory.mempack && !mpks[1].data && mpks[3].data==saved_memory.mempack+3*MEMPAK_SIZE);
    assert(!mike_eep && !mike_fla && !mike_sra && !mike_mpk && !mike_mpks);
    mike_restore_cart_storage(); puts("PASS HLE/CXD4/ParaLLEl reconnect, ROM state header/revision, IPL save shadow");
}
'''
with tempfile.TemporaryDirectory() as d:
    p=Path(d)/"test.c";p.write_text(src);exe=p.with_suffix("")
    subprocess.run(["cc","-std=c11","-Wall","-Wextra","-Werror",str(p),"-o",str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
