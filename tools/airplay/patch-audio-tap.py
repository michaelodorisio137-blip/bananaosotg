#!/usr/bin/env python3
"""Apply to the exact published 28.21 UI source's existing speaker ALSA extplug.
This does not modify route configuration or game executables."""
import pathlib, sys
p=pathlib.Path(sys.argv[1])
s=p.read_text()
def replace(a,b):
    global s
    if s.count(a)!=1: raise SystemExit('unexpected source anchor: '+repr(a))
    s=s.replace(a,b)
replace('#include "eq.h"', '#include "eq.h"\n#include "audio-tap.h"')
replace('snd_pcm_extplug_t ext;', 'snd_pcm_extplug_t ext;\n\tstruct mikeos_airplay_tap tap;')
replace('eq->since += size;', 'mikeos_airplay_pcm(&eq->tap, src, src_off, size, ext->rate, ext->channels);\n\teq->since += size;')
replace('free(eq->z);\n\tfree(eq);', 'mikeos_airplay_close(&eq->tap);\n\tfree(eq->z);\n\tfree(eq);')
replace('if (!eq) return -ENOMEM;', 'if (!eq) return -ENOMEM;\n\tmikeos_airplay_init(&eq->tap);')
p.write_text(s)
