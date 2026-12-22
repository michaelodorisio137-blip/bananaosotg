import os, subprocess, tempfile
from pathlib import Path
import sys
root,stage=map(Path,sys.argv[1:])
with tempfile.TemporaryDirectory() as td:
    d=Path(td)
    # Exercise real production launch-script fixed block for both native and RA.
    # The actual rest of the wrappers is byte-identical except the audited
    # default alias, integer gates and the extra exact allowed core.
    for rel in ('usr/libexec/banana/run-bananafront','usr/libexec/banana/run-retroarch'):
        text=(stage/rel).read_text()
        fixed=text[text.index('# MikeOS NES: extension belongs'):text.index('CFG=/data/retroarch/retroarch.cfg')]
        assert fixed.count('AZ_NES_FIXED=1')==1
        fce=d/'fceumm_libretro.so'; fce.touch()
        fixed=fixed.replace('/usr/lib/libretro/fceumm_libretro.so',str(fce))
        def route(system, core, arg):
            env=dict(os.environ,BANANA_SYSTEM=system,CORE=core)
            return subprocess.check_output(['sh','-c',fixed+'\nprintf "%s|%s|%s" "$CORE" "$AZ_NES_FIXED" "${AZEEZ_EXPANDED_VIEWPORT:-}"','test',arg],env=env,text=True)
        assert route('nes','/usr/lib/libretro/banananes_libretro.so','banananes')==str(fce)+'|1|1'
        assert route('nes','/usr/lib/libretro/fceumm_libretro.so','fceumm')==str(fce)+'|1|1'
        assert route('genesis','/usr/lib/libretro/picodrive_libretro.so','picodrive')=='/usr/lib/libretro/picodrive_libretro.so|0|'
        assert route('nes','/custom/fceumm_libretro.so','/custom/fceumm_libretro.so')=='/custom/fceumm_libretro.so|0|'
        assert route('nes','/custom/other.so','other')=='/custom/other.so|0|'
    # Actual exact wrapper execution (fake binaries only); argv remains intact.
    source=(stage/'usr/bin/retroarch').read_text()
    stock=d/'stock'; stock.touch()
    candidate=d/'reflection'; candidate.touch();candidate.chmod(0o755)
    vulkan=d/'vulkan';vulkan.write_text('#!/bin/sh\nprintf "%s\\n" "$@"\n');vulkan.chmod(0o755)
    text=source.replace('/usr/bin/azeez-vulkan',str(vulkan)).replace('/usr/libexec/banana/retroarch-vulkan-bin',str(stock)).replace('/usr/libexec/banana/retroarch-reflection-bin',str(candidate))
    wrapper=d/'wrapper';wrapper.write_text(text)
    for system,core,wanted in [('nes','fceumm',candidate),('nes','banananes',candidate),('nes','picodrive',stock),('megadrive','picodrive',candidate),('gba','fceumm',stock)]:
        argv=['-L','/usr/lib/libretro/'+core+'_libretro.so','rom file','--save','save file','--savestate','state file']
        env=dict(os.environ,BANANA_SYSTEM=system,MIKEOS_EXPERIMENTAL_WATER='1',BANANA_REFLECTION_FD='7',BANANA_DRM_LEASE_FD='8')
        assert subprocess.check_output(['sh',str(wrapper),*argv],env=env,text=True).splitlines()==['run',str(wanted),*argv]
print('PASS: exact production NES-only selection block and actual reflection wrapper; unchanged save paths and alternate systems')
