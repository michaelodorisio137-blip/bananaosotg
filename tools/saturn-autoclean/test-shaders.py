#!/usr/bin/env python3
from pathlib import Path
import sys,re
base,patch,dst=map(Path,sys.argv[1:4])
def shader(s,name):
 a=s.index('const GLchar '+name+'[]'); b=s.index('\n";',a) if False else None
 # C strings span lines and end at semicolon following final string.
 m=re.search(r'^.*"\s*;\s*$',s[a:],re.M);assert m
 return s[a:a+m.end()].strip()
def decl(src,name,target):
 t=shader(src,name)
 return t.replace(name,target,1)
a=base.read_text();b=patch.read_text()
p=b[b.index('static int blit_prg = -1;'):b.index('static int blit_to_fb_prg = -1;')]
result='\n'.join([decl(a,'Yglprg_normal_f','rgb_old'),decl(a,'Yglprg_normal_cram_f','cram_old'),
 decl(b,'Yglprg_normal_f','rgb_new'),decl(b,'Yglprg_normal_cram_f','cram_new'),p])
dst.write_text(result)
