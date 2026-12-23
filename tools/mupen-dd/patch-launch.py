#!/usr/bin/env python3
from pathlib import Path
import sys
p=Path(sys.argv[1]);s=p.read_text();anchor='MON=$(sed -n '
assert s.count(anchor)==1
s=s.replace(anchor,'''AZ_RA=retroarch
if [ "$BANANA_SYSTEM" = n64 ] && [ "${CORE##*/}" = mupen64plus_next_libretro.so ] && [ -x /usr/libexec/banana/mikeos-mupen-dd ]; then
    AZ_RA=/usr/libexec/banana/mikeos-mupen-dd
fi
'''+anchor,1)
assert s.count('retroarch --config $CFG')==3
p.write_text(s.replace('retroarch --config $CFG','"$AZ_RA" --config $CFG'))

if len(sys.argv)==3:
    p=Path(sys.argv[2]);s=p.read_text()
    anchor='n64:/usr/lib/libretro/mupen64plus_next_libretro.so|'
    assert s.count(anchor)==1
    p.write_text(s.replace(anchor,anchor+'n64:/usr/lib/libretro/mikeos_mupen_dd_libretro.so|',1))
