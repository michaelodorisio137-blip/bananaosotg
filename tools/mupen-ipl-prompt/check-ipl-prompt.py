#!/usr/bin/env python3
"""Test exact-match guard, guest-memory footprint, alpha code integrity, and lifecycle.

CI uses synthetic input plus the actual md5 library, and a generated digest
stand-in to exercise accepted writes. Local optional --real uses authorized
IPL/RAM cache and never changes or outputs them.
"""
from pathlib import Path
import re, subprocess, sys, tempfile
root=Path(sys.argv[1]); inc=root/'mupen64plus-core/src/main'; md=root/'mupen64plus-core/subprojects/md5'
main=(inc/'main.c').read_text()
assert 'if (mike_ipl && *mike_ipl && g_rom_size != 0 && mike_dd_boot_active())' in main
assert 'mike_ipl_prompt_pending = mike_ipl_prompt_matches(rom, *rom_size, order);' in main
assert 'mike_ipl_prompt_pending && state->seen_empty && mike_ipl_prompt_attempts++<240' in main
assert main.index('} else if (!state->inserted) {') < main.index('mike_ipl_prompt_patch_ram(') < main.index('mike_reset_scanout(state')
assert 'invalidate_r4300_cached_code(&g_dev.r4300,0x80000000u+page,0x1000);' in main
assert 'invalidate_r4300_cached_code(&g_dev.r4300,0xa0000000u+page,0x1000);' in main
assert 'if(mike_ipl_prompt_attempts>=240) mike_ipl_prompt_pending=false;' in main
hdr=(inc/'mike_ipl_prompt.h').read_text()
rows=re.findall(r'^    "([0-9a-f]{90})",$',hdr,re.M); assert len(rows)==16
assert sum(c!='0' for row in rows for c in row)>300
src=r'''
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "mike_ipl_prompt.h"
static unsigned char* from(const char* path,size_t size)
{
    FILE*f=fopen(path,"rb");assert(f);unsigned char*b=malloc(size);assert(b);
    assert(fread(b,1,size,f)==size);assert(fgetc(f)==EOF);fclose(f);return b;
}
static void trans(unsigned char *d,const unsigned char*s,size_t n,unsigned order)
{
    for(size_t i=0;i<n;i++)d[i^order]=s[i];
}
static void check_changed(const unsigned char *before,const unsigned char *after,size_t size,unsigned order)
{
    unsigned modified=0;
    for(size_t i=0;i<size;i++)if(before[i^order]!=after[i^order]){
        assert((i>=MIKE_PROMPT_RAM_HI&&i<MIKE_PROMPT_RAM_HI+4)||
               (i>=MIKE_PROMPT_RAM_LO&&i<MIKE_PROMPT_RAM_LO+4)||
               (i>=MIKE_PROMPT_RAM_TEXTURE&&i<MIKE_PROMPT_RAM_TEXTURE+MIKE_PROMPT_TEXTURE_BYTES));++modified;
    }
    assert(modified>100);
    assert(after[(MIKE_PROMPT_RAM_HI+2)^order]==0xd0 && after[(MIKE_PROMPT_RAM_HI+3)^order]==0x10);
    assert(after[(MIKE_PROMPT_RAM_LO+2)^order]==0x20 && after[(MIKE_PROMPT_RAM_LO+3)^order]==0);
}
int main(int argc,char**argv)
{
    const size_t rs=0x400000,ms=0x800000;
    unsigned char* rom=calloc(1,rs),*ram=calloc(1,ms),*copy=malloc(ms),*orig=malloc(ms);
    assert(rom&&ram&&copy&&orig);
    for(unsigned order=0;order<=3;order++){assert(!mike_ipl_prompt_matches(rom,rs,order));}
    assert(!mike_ipl_prompt_matches(rom,rs-1,0));
    assert(!mike_ipl_prompt_patch_ram(ram,ms,0));
    assert(!mike_ipl_prompt_patch_ram(ram,ms,3));
    assert(!mike_ipl_prompt_patch_ram(ram,0x100,0));
    assert(!mike_ipl_prompt_patch_ram(ram,ms,1));
    assert(!mike_ipl_prompt_patch_ram(NULL,ms,0));
    free(rom);free(ram);
    if(argc==3){
        rom=from(argv[1],rs);ram=from(argv[2],ms);
        for(unsigned order=0;order<=3;order++)if(order!=2){
            trans(copy,rom,rs,order);
            assert(mike_ipl_prompt_matches(copy,rs,order));
            copy[0x100^order]^=1;
            assert(!mike_ipl_prompt_matches(copy,rs,order));
        }
        for(unsigned order=0;order<=3;order+=3){
            trans(orig,ram,ms,order);memcpy(copy,orig,ms);
            assert(mike_ipl_prompt_patch_ram(copy,ms,order));
            check_changed(orig,copy,ms,order);
            assert(!mike_ipl_prompt_patch_ram(copy,ms,order));
            memcpy(copy,orig,ms);copy[(MIKE_PROMPT_RAM_TEXTURE+2)^order]^=1;
            assert(!mike_ipl_prompt_patch_ram(copy,ms,order));
            memcpy(copy,orig,ms);copy[(MIKE_PROMPT_RAM_HI-4)^order]^=1;
            assert(!mike_ipl_prompt_patch_ram(copy,ms,order));
        }
        free(rom);free(ram);puts("PASS exact authorized canonical/V64/N64 digest; guarded live RAM writes and rejection, no input change");
    }else puts("PASS unknown ROM/RAM formats and malformed bounds fail closed");
    free(copy);free(orig);return 0;
}
'''
with tempfile.TemporaryDirectory() as d:
    p=Path(d)/'fixture.c';p.write_text(src); e=p.with_suffix('')
    subprocess.run(['cc','-std=c11','-O2','-Wall','-Wextra','-Werror','-I'+str(inc),'-I'+str(md),str(p),str(md/'md5.c'),'-o',str(e)],check=True)
    subprocess.run([str(e),*sys.argv[2:]],check=True)
