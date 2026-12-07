#!/usr/bin/env python3
"""Apply only DSPro-specific native pixel primitives to pinned NooDS."""
from pathlib import Path
import shutil,sys
root=Path(sys.argv[1])
here=Path(__file__).resolve().parent
p=root/"src/core/gpu/gpu.cpp"
s=p.read_text()
def rep(a,b):
    global s
    if s.count(a)!=1: raise SystemExit("NooDS anchor mismatch: "+repr(a))
    s=s.replace(a,b,1)
rep('#include "../core.h"','#include "../core.h"\n#include "dspro_pixels.h"')
rep('                for (int x = 0; x < 240; x++)\n                    line[x * 2] = line[x * 2 + 1] = rgb5ToRgb8(buffers.framebuffer[y * 256 + x]);',
    '                dspro::row<true,true>(line, &buffers.framebuffer[y * 256], 240);')
rep('            for (int y = 0; y < 160; y++)\n                for (int x = 0; x < 240; x++)\n                    out[y * 240 + x] = rgb5ToRgb8(buffers.framebuffer[y * 256 + x]);',
    '            for (int y = 0; y < 160; y++)\n                dspro::row<true>(&out[y * 240], &buffers.framebuffer[y * 256], 240);')
rep('                    for (int x = 0; x < 256; x++)\n                        line[x * 2] = line[x * 2 + 1] = rgb6ToRgb8(buffers.framebuffer[y * 256 + x]);',
    '                    dspro::row<false,true>(line, &buffers.framebuffer[y * 256], 256);')
rep('            for (int i = 0; i < 256 * 192 * 2; i++)\n                out[i] = rgb6ToRgb8(buffers.framebuffer[i]);',
    '            dspro::row<false>(out, buffers.framebuffer, 256 * 192 * 2);')
p.write_text(s)
shutil.copyfile(here/"pixels.h",p.parent/"dspro_pixels.h")
print("DSPro shared NEON scanout integrated")

# NooDS normally relies on whole-program LTO to materialize these
# private template functions. Explicitly instantiate all bus widths.
p=root/"src/core/memory/memory.cpp"
s=p.read_text()
s+="\n// DSPro standalone linkage: all guest bus widths.\n"
for t in ("uint8_t","uint16_t","uint32_t"):
    s+=f"template {t} Memory::readFallback<{t}>(bool, uint32_t);\n"
    s+=f"template void Memory::writeFallback<{t}>(bool, uint32_t, {t});\n"
p.write_text(s)

# DS/GBA never open DSi NAND or SD. Upstream destructor calls fclose(NULL).
# Preserve normal DSi shutdown and handle absent files / partial construction.
p=root/"src/core/memory/sd_mmc.cpp"
s=p.read_text()
rep("    fclose(nand);\n    fclose(sd);","    if (nand) fclose(nand);\n    if (sd) fclose(sd);")
p.write_text(s)
print("DSPro optional SD/NAND handles guarded")
