#!/usr/bin/env python3
import sys,shutil
from pathlib import Path
root=Path(sys.argv[1]);pkg=Path(__file__).resolve().parent
p=root/'src/gba/renderers/video-software.c';s=p.read_text()
a='static void GBAVideoSoftwareRendererDrawScanline(struct GBAVideoRenderer* renderer, int y) {'
b='static void GBAVideoSoftwareRendererFinishFrame(struct GBAVideoRenderer* renderer) {'
cast='\n\tstruct GBAVideoSoftwareRenderer* softwareRenderer = (struct GBAVideoSoftwareRenderer*) renderer;'
assert s.count(a+cast)==1 and s.count(b+cast)==1
s=s.replace(a+cast,'#include "gba-hook.h"\n'+a+cast+'\n\tazCapture(softwareRenderer,y);')
s=s.replace(b+cast,b+cast+'\n\tazFinish(softwareRenderer);')
p.write_text(s)
for name in ('gba-hook.h','gba-dispatch.cpp','compute.h','gba-spv.h'):
    shutil.copyfile(pkg/name,p.parent/name)
p=root/'CMakeLists.txt'
with p.open('a') as f:f.write('\nif(TARGET ${BINARY_NAME})\n target_sources(${BINARY_NAME} PRIVATE src/gba/renderers/gba-dispatch.cpp)\n target_link_libraries(${BINARY_NAME} vulkan)\n set_property(TARGET ${BINARY_NAME} PROPERTY CXX_STANDARD 17)\nendif()\n')
