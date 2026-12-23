#!/usr/bin/env python3
from pathlib import Path
from tempfile import TemporaryDirectory
import importlib.machinery, importlib.util, sys
loader=importlib.machinery.SourceFileLoader('mike_dd',sys.argv[1])
spec=importlib.util.spec_from_loader(loader.name,loader)
m=importlib.util.module_from_spec(spec);loader.exec_module(m)
with TemporaryDirectory() as tmp:
    p=Path(tmp); data=p/'data'; bios=data/'bios'; bios.mkdir(parents=True)
    core=p/'mupen64plus_next_libretro.so'; core.touch()
    cart=p/'game.z64'; cart.touch(); disk=p/'dummy.ndd'; disk.touch()
    cfg=p/'game.cfg'; cfg.write_text('system_directory = "'+str(bios)+'"\n')
    ipl=bios/'IPL.n64'; ipl.write_bytes(bytes.fromhex('80270740')+bytes(m.IPL_SIZE-4))
    m.valid_disk=lambda path:path==disk
    args=['--config',str(cfg),'-L',str(core),str(cart)]
    calls=[]
    def run(a,e):
        calls.append((a,dict(e)))
        if 'MIKE64_DD_IPL' in e:
            assert Path(e['MIKE64_DD_IPL']).read_bytes()==ipl.read_bytes()
            assert e['MIKE64_DD_SINGLE']==str(disk)
        return 37
    env={'MIKE64_DD_RESET':'stale','MIKE64_DD_RECEIPT':'stale','MIKEOS_N64_SWAP':'1'}
    def check(a=args,e=env,single=True):
        calls.clear()
        rc=m.launch(a,data=data,reset=disk,ra='retroarch',env=e,run=run,temp_root=tmp)
        assert rc==37 and len(calls)==1
        actual,actual_env=calls[0]
        assert actual==['retroarch',*a]
        assert not {'MIKE64_DD_RESET','MIKE64_DD_RECEIPT'} & actual_env.keys()
        assert ('MIKE64_DD_SINGLE' in actual_env)==single
        if single:
            assert not Path(actual_env['MIKE64_DD_IPL']).exists()
            assert actual_env['MIKEOS_N64_SWAP']=='1'
    check()
    for value in [{'AZ_CART_ACTIVE':'1'},{'AZ_TRANSFER_ROM':'yes'},{'MIKEOS_DD_DISABLE':'1'}]:
        check(e={**env,**value},single=False)
    check(a=['--host',*args],single=False)
    for suffix in ['.ndd','.gb']:
        side=Path(str(cart)+suffix);side.touch();check(single=False);side.unlink()
    ipl.unlink();check(single=False)
print('PASS one-session wrapper preserves launch args, save directory/profile and FD wrapper; all fallbacks preserved')
