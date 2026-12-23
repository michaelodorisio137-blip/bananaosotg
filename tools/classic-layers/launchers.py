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

# Native exact 320x240 raster requires the same integer scale/border policy as
# the existing classic routes; only the two new actual PicoDrive identities.
anchor='    megadrive:picodrive_libretro.so|megadrive:genesis_plus_gx_wide_libretro.so) AZ_CLASSIC_CORE=genesis_plus_gx_wide ;;'
extra='    mastersystem:picodrive_libretro.so|gamegear:picodrive_libretro.so) AZ_CLASSIC_CORE=picodrive ;;'
for name in ('run-bananafront','run-retroarch'):
 p=root/name;s=p.read_text()
 if s.count(anchor)!=1:raise RuntimeError('missing exact native expanded route policy: '+name)
 p.write_text(s.replace(anchor,anchor+'\n'+extra,1))
 subprocess.run(['sh','-n',str(p)],check=True)
# Explicit RetroArch preference retains the shared reflection backend too.
p=root.parent.parent/'bin/retroarch';s=p.read_text()
anchor='megadrive:/usr/lib/libretro/picodrive_libretro.so|'
extra='mastersystem:/usr/lib/libretro/picodrive_libretro.so|gamegear:/usr/lib/libretro/picodrive_libretro.so|'
if s.count(anchor)!=1:raise RuntimeError('missing existing reflected PicoDrive route')
p.write_text(s.replace(anchor,anchor+extra,1))
subprocess.run(['sh','-n',str(p)],check=True)
