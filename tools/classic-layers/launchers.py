#!/usr/bin/env python3
"""Apply after all existing core selection and mod isolation patches."""
from pathlib import Path
import sys,subprocess
root=Path(sys.argv[1])
def add(fn,anchor,rom):
 p=root/fn;s=p.read_text()
 if s.count(anchor)!=1:raise RuntimeError(f'actual launcher anchor mismatch: {fn}')
 block='''# Classic layer session: final core + actual loaded content only.
unset MIKEOS_LAYER_CONTROL
if [ -n "$MIKEOS_LAYER_SESSION_DIR" ] && [ -x /usr/libexec/banana/classic-layer-session ]; then
    if MIKEOS_LAYER_CONTROL=$(/usr/libexec/banana/classic-layer-session "$BANANA_SYSTEM" "$CORE" "'''+rom+'''"); then
        export MIKEOS_LAYER_CONTROL
    else
        unset MIKEOS_LAYER_CONTROL
    fi
fi
'''
 p.write_text(s.replace(anchor,block+anchor,1))
 subprocess.run(['sh','-n',str(p)],check=True)
add('run-bananafront','# the panel without a lease:', '$ROM')
add('run-retroarch','export HOME=/data/retroarch XDG_CONFIG_HOME=/data/retroarch','$2')

p=root/'run-retroarch';s=p.read_text()
import re
pat=r'(?m)^BF_SYSTEMS="([^"]+)"'
m=re.search(pat,s)
if not m:raise RuntimeError('missing native default routing allowlist')
if not all(x in m.group(1).split() for x in ('mastersystem','gamegear')):
 s=s[:m.end(1)]+' mastersystem gamegear'+s[m.end(1):]
 p.write_text(s)
subprocess.run(['sh','-n',str(p)],check=True)
