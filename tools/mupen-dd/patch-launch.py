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
