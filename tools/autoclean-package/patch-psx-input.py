from pathlib import Path
import sys
p=Path(sys.argv[1]);s=p.read_text()
a='        j=$(setting "ra_btn_$b.$BANANA_SYSTEM")\n'
assert s.count(a)==1
s=s.replace(a,a+'''        # MichaelStation's live texture shortcut belongs to the built-in core.
        if [ "$BANANA_SYSTEM:${CORE##*/}:$b" = psx:pcsx_rearmed_libretro.so:l3 ] && [ "$CORE" = /usr/lib/libretro/pcsx_rearmed_libretro.so ]; then j=game; fi
''',1)
p.write_text(s)
