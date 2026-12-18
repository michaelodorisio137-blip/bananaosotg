#!/usr/bin/env python3
from pathlib import Path
import tempfile, subprocess
s=Path(__file__).with_name("pause-menu-input.inc").read_text()
s=s[s.index("static atomic_int mike_filter;"):s.index("static const unsigned key_codes")]
preamble=r"""
#include <assert.h>
#include <stdatomic.h>
#include <stdint.h>
#include <string.h>
static uint32_t v,*pixels=&v;
static const char *last;
static void rect(unsigned a,unsigned b,unsigned c,unsigned d,uint32_t e) { assert(a+c<=640 && b+d<=480 && e); }
static void label(unsigned a,unsigned b,const char*s,unsigned z,uint32_t c) { assert(a+8*z*strlen(s)<=640 && b+8*z<=480 && c);last=s; }
"""
main=r"""
int main(){
  assert(michael64_texture_filter()==0 && !last);
  mike_filter_press(0,0); mike_filter_press(2,0); mike_filter_press(1,1);
  assert(michael64_texture_filter()==0 && !last);
  mike_filter_press(1,0); assert(michael64_texture_filter()==1 && !strcmp(last,"POINT"));
  mike_filter_press(1,0); assert(michael64_texture_filter()==2 && !strcmp(last,"BILINEAR"));
  mike_filter_press(1,0); assert(michael64_texture_filter()==3 && !strcmp(last,"THREE-POINT"));
  mike_filter_press(1,0); assert(michael64_texture_filter()==1 && !strcmp(last,"POINT"));
}
"""
with tempfile.TemporaryDirectory() as d:
    p=Path(d)/"fixture.c"
    p.write_text(preamble+s+main)
    subprocess.run(["cc","-std=c11","-Wall","-Wextra","-Werror",str(p),"-o",d+"/test"],check=True)
    subprocess.run([d+"/test"],check=True)
print("Physical L3 event action cycles three named modes; release/repeat/paused ignored")
