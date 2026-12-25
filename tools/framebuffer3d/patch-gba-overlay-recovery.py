#!/usr/bin/env python3
"""Upgrade exact 28.29 core's private renderer probe to v2 (no guest modifications)."""
from pathlib import Path
import shutil,sys
root=Path(sys.argv[1])
shutil.copyfile(Path(__file__).with_name("gba-render-probe-recovery.h"),root/"gba-render-probe.h")
p=root/"t2mgba.c";s=p.read_text()
def rep(a,b):
    global s
    assert s.count(a)==1,(a,s.count(a))
    s=s.replace(a,b,1)
rep("static int mp_fixture_test(const char* path,const char* output){","static int mp_fixture_test(const char* path,const char* output,bool late){")
rep("    mp_start(c,output);","    if(late)c->runFrame(c);\n    mp_start(c,output);")
rep('if(argc==4&&!strcmp(argv[1],"--render-probe-selftest"))return mp_fixture_test(argv[2],argv[3]);',
'''if(argc==4&&!strcmp(argv[1],"--render-probe-selftest"))return mp_fixture_test(argv[2],argv[3],false);
    if(argc==4&&!strcmp(argv[1],"--render-probe-recovery-selftest"))return mp_fixture_test(argv[2],argv[3],true);''')
p.write_text(s)
