#!/usr/bin/env python3
"""Verify rebuilt library preserves actual shipped core option keys and ELF exports."""
import re,subprocess,sys
old,new=sys.argv[1:]
def strings(p):return subprocess.check_output(['strings',p],text=True,errors='replace')
def keys(p):return set(re.findall(r'^mupen64plus-[\w-]+$',strings(p),re.M))
a,b=keys(old),keys(new)
assert a and a<=b,sorted(a-b)
for marker in ['ParaLLEl-RDP','parallel','dynamic_recompiler','nearest','mupen64plus-rsp-plugin','mupen64plus-rdp-plugin']:
    assert marker in strings(old) and marker in strings(new),marker
def exports(p):
    result=set()
    for l in subprocess.check_output(['readelf','--dyn-syms','--wide',p],text=True).splitlines():
       cols=l.split()
       if len(cols)>=8 and cols[3]=='FUNC' and cols[4]=='GLOBAL' and cols[6]!='UND':result.add(cols[7].split('@')[0])
    return result
x,y=exports(old),exports(new)
assert x and x<=y, sorted(x-y)
print('PASS: all',len(a),'live core options,',len(x),'exported APIs, both ParaLLEl and existing nearest/dynarec features retained')
