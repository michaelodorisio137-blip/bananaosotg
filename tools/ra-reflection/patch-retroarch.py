#!/usr/bin/env python3
"""Inject one optional producer into the pinned KMS/GLES path only."""
from pathlib import Path
import shutil,sys
root=Path(sys.argv[1])
here=Path(__file__).parent
drm=root/'gfx/drivers_context/drm_ctx.c'
mk=root/'Makefile.common'
s=drm.read_text()
def one(a,b):
    global s
    if s.count(a)!=1: raise SystemExit('unexpected drm_ctx anchor '+a)
    s=s.replace(a,b,1)
one('#include <gbm.h>','#include <gbm.h>\n#include "ra-reflection.h"')
one('   struct gbm_bo *next_bo;','   struct gbm_bo *next_bo;\n   struct ra_reflection *mirror;')
one('   egl_swap_buffers(&drm->egl);','   ra_reflection_capture(&drm->mirror, drm->gbm_dev, drm->fb_width, drm->fb_height);\n   egl_swap_buffers(&drm->egl);')
one('   /* Make sure we acknowledge all page-flips. */','   ra_reflection_destroy(&drm->mirror);\n\n   /* Make sure we acknowledge all page-flips. */')
# On surface/context recreation stop the mirror; never reissue serial IDs
# during the same socket session. Disable subsequent capture for that run.
one('      RARCH_DBG("[KMS] modeswitch detected, doing GBM and EGL stuff.\\n");','      RARCH_DBG("[KMS] modeswitch detected, doing GBM and EGL stuff.\\n");\n      ra_reflection_destroy(&drm->mirror);\n      unsetenv("BANANA_REFLECTION_FD");')
m=mk.read_text()
anchor='   OBJ += gfx/drivers_context/drm_ctx.o '
if m.count(anchor)!=1:raise SystemExit('unexpected KMS build anchor')
m=m.replace(anchor,'   OBJ += gfx/drivers_context/ra-reflection.o\n'+anchor,1)
for f in ['ra-reflection.h','ra-reflection.c']:
    shutil.copyfile(here/f,drm.parent/f)
shutil.copyfile(here.parent/'common-reflection/frame-transport.h',drm.parent/'frame-transport.h')
drm.write_text(s);mk.write_text(m)
