#!/usr/bin/env python3
"""Change only the two Sega 8-bit stock routes and their real layer ABI.
Apply to exact 28.9 staged files; preserve legacy profiles and other cores."""
from pathlib import Path
import re,sys,subprocess
root=Path(sys.argv[1])
def edit(path,a,b,n=1):
 p=root/path;s=p.read_text()
 if s.count(a)!=n:raise SystemExit(f'{path}: anchor count {s.count(a)} != {n}: {a!r}')
 p.write_text(s.replace(a,b))
p=root/'etc/banana/systems.conf';s=p.read_text()
for kind in ('mastersystem','gamegear'):
 pattern=r'(?ms)(^\['+kind+r'\]\n.*?^run = /usr/libexec/banana/run-retroarch )picodrive( %ROM%$)'
 s,n=re.subn(pattern,r'\1genesis_plus_gx_wide\2',s)
 assert n==1,(kind,n)
p.write_text(s)
for n in ('run-retroarch','run-bananafront'):
 path='usr/libexec/banana/'+n
 edit(path,'    mastersystem:picodrive_libretro.so|gamegear:picodrive_libretro.so) AZ_CLASSIC_CORE=picodrive ;;',
 '''    mastersystem:picodrive_libretro.so|mastersystem:genesis_plus_gx_wide_libretro.so|gamegear:picodrive_libretro.so|gamegear:genesis_plus_gx_wide_libretro.so) AZ_CLASSIC_CORE=genesis_plus_gx_wide ;;''')
 # Old 28.8 default was PicoDrive, so stale stock selection migrates to
 # GX Wide for the two systems. Never mutate user settings or external core paths.
 edit(path,'AZ_SELECTED=$(setting "core.$BANANA_SYSTEM")','''AZ_SELECTED=$(setting "core.$BANANA_SYSTEM")
case "$BANANA_SYSTEM:$AZ_SELECTED" in
    mastersystem:picodrive|gamegear:picodrive) AZ_SELECTED=genesis_plus_gx_wide ;;
esac''')
 subprocess.run(['sh','-n',str(root/path)],check=True)
p='usr/bin/retroarch'
edit(p,'mastersystem:/usr/lib/libretro/picodrive_libretro.so|gamegear:/usr/lib/libretro/picodrive_libretro.so|',
       'mastersystem:/usr/lib/libretro/genesis_plus_gx_wide_libretro.so|gamegear:/usr/lib/libretro/genesis_plus_gx_wide_libretro.so|')
subprocess.run(['sh','-n',str(root/p)],check=True)
p='usr/libexec/banana/classic-layer-session'
edit(p," (4,'picodrive_libretro.so'):(2,0x3,0xa),",''' (4,'genesis_plus_gx_wide_libretro.so'):(2,0x3,0xa), # genuine Mode 4 side data
 (4,'picodrive_libretro.so'):(2,0x3,0xa),''')
edit(p," (5,'picodrive_libretro.so'):(2,0x3,0xa),",''' (5,'genesis_plus_gx_wide_libretro.so'):(2,0x3,0xa), # genuine LCD backing raster and VDP side data
 (5,'picodrive_libretro.so'):(2,0x3,0xa),''')
print('Master System/Game Gear -> GX Wide; preserved every other route, native integer policy, existing profile identities.')
