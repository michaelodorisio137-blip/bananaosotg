import os, re, sys, subprocess, tempfile
from pathlib import Path
s=Path(sys.argv[1]).read_text()
a=s.index('# MikeOS: N64 performance invariants')
b=s.index('/usr/bin/banana-perf performance',a)
block=s[a:b]
keys={'mupen64plus-cpucore':'dynamic_recompiler','mupen64plus-EnableNativeResFactor':'1','mupen64plus-ThreadedRenderer':'True'}
bad='''# retain comments
mupen64plus-cpucore = "cached_interpreter"
mupen64plus-cpucore = "dynamic_recompiler"
    mupen64plus-EnableNativeResFactor = "4"
mupen64plus-ThreadedRenderer = "False"
mupen64plus-ThreadedRenderer = "True"
mupen64plus-rsp-plugin = "cxd4"
mupen64plus-EnableCopyColorToRDRAM = "Sync"
mupen64plus-CountPerOp = "3"
other_core_option = "untouched"
'''
nonperf=lambda text: [line for line in text.splitlines() if not any(re.match(r'\s*'+re.escape(k)+r'\s*=',line) for k in keys)]
with tempfile.TemporaryDirectory() as t:
    root=Path(t)
    d=root/'data/retroarch'
    scoped=d/'config/Mupen64Plus-Next'
    scoped.mkdir(parents=True)
    g=d/'retroarch-core-options.cfg'
    alternate=d/'custom global options.cfg'
    cfg=d/'retroarch.cfg'
    profiles=[scoped/'Mupen64Plus-Next.opt',scoped/'Game With Spaces.opt',scoped/'N64 Folder.opt',g,alternate]
    for p in profiles: p.write_text(bad); p.chmod(0o640)
    other=d/'config'/'Other Core'/'other.opt'
    other.parent.mkdir()
    other.write_text(bad)
    cfg.write_text(f'core_options_path = "{alternate}"\n')
    def launch(system, core):
        code=block.replace('/data/retroarch',str(d))
        proc=subprocess.run(['sh','-ec',code],env={**os.environ,'CFG':str(cfg),'BANANA_SYSTEM':system,'CORE':'/usr/lib/libretro/'+core+'_libretro.so'},check=True,capture_output=True,text=True)
        return proc.stderr
    launch('nes','fceumm')
    assert all(p.read_text()==bad for p in profiles)
    launch('n64','parallel_n64')
    assert all(p.read_text()==bad for p in profiles)
    launch('n64','mupen64plus_next')
    for p in profiles[:3]+[alternate]:
        actual=p.read_text()
        assert nonperf(actual)==nonperf(bad),(p,actual)
        for k,v in keys.items(): assert re.findall(r'(?m)^\s*'+re.escape(k)+r'\s*=\s*"([^"]*)"\s*$',actual)==[v],(p,k)
        assert p.stat().st_mode&0o777==0o640
    assert g.read_text()==bad and other.read_text()==bad
    old={p:p.stat().st_mtime_ns for p in profiles}
    launch('n64','mupen64plus_next')
    assert old=={p:p.stat().st_mtime_ns for p in profiles}
    cfg.write_text('# default fallback\n')
    launch('n64','mupen64plus_next')
    for k,v in keys.items(): assert f'{k} = "{v}"' in g.read_text()
    scoped.joinpath('Mupen64Plus-Next.opt').unlink()
    launch('n64','mupen64plus_next')
    assert all(f'{k} = "{v}"' in scoped.joinpath('Mupen64Plus-Next.opt').read_text() for k,v in keys.items())
    assert not list(root.rglob('*.mikeos.*'))
print('PASS: shipped launcher block: stale duplicate core/folder/game/global options, default and custom globals, idempotence, mode and unrelated option preservation, and unrelated cores.')
