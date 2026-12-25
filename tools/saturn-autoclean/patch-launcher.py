#!/usr/bin/env python3
"""Apply after other components' run-retroarch edits; anchored Saturn section only."""
from pathlib import Path
import sys
p=Path(sys.argv[1]);s=p.read_text()
def replace(a,b):
 global s
 assert s.count(a)==1,(a,s.count(a))
 s=s.replace(a,b,1)
replace('        j=$(setting "ra_btn_$b.$BANANA_SYSTEM")\n', '''        j=$(setting "ra_btn_$b.$BANANA_SYSTEM")
        # Saturn's requested L3 filtering belongs to the actual core; keep
        # other user button assignments (including R3) intact.
        if [ "$BANANA_SYSTEM:${CORE##*/}:$b" = saturn:yabasanshiro_libretro.so:l3 ]; then j=game; fi
''')
replace('    AZ_SAT_COMPUTE=enabled\n', '''    AZ_SAT_COMPUTE=enabled
    # Shared preference at launch; L3 toggles the core live for this session.
    AZ_SAT_FILTER=$(setting rgds_saturn_texfilter)
    case "$AZ_SAT_FILTER" in point|bilinear) ;; *) AZ_SAT_FILTER= ;; esac
''')
anchor='    az_sat_perf_opt "$AZ_SATOPT/YabaSanshiro.opt"'
# Preserve every other option. Keep existing core preference if the new UI
# is absent (the default core option remains Point).
replace(anchor,'''    az_sat_filter_opt() {
        [ -n "$AZ_SAT_FILTER" ] || return 0
        [ -f "$1" ] || touch "$1"
        sed -i '/^[[:space:]]*yabasanshiro_texture_filter[[:space:]]*=/d' "$1"
        printf '%s\\n' "yabasanshiro_texture_filter = \\"$AZ_SAT_FILTER\\"" >> "$1"
    }
'''+anchor+'''
    az_sat_filter_opt "$AZ_SATOPT/YabaSanshiro.opt"
    find "$AZ_SATOPT" -type f -name '*.opt' | while IFS= read -r az_opt; do az_sat_filter_opt "$az_opt"; done''')
p.write_text(s)
