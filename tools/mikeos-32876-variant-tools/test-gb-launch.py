"""CI launcher route smoke with synthetic bytes; no proprietary title required."""
import hashlib, os, pathlib, subprocess,tempfile,shutil,sys
P=pathlib.Path(__file__).resolve().parent
base=pathlib.Path(sys.argv[1]) # unpacked exact rootfs
with tempfile.TemporaryDirectory() as d:
 r=pathlib.Path(d);data=r/'data';lib=r/'usr/libexec/banana';bin=r/'usr/bin';share=r/'usr/share'
 for item in (data/'roms/gb',data/'roms/gbc',data/'saves/gameman',data/'banana/rom-mods/saves',data/'banana/launch-logs',lib,bin,share):
  item.mkdir(parents=True,exist_ok=True)
 def file(p,s):p.write_text(s);p.chmod(0o755)
 file(bin/'banana-perf','#!/bin/sh\nexit 0\n')
 file(bin/'gameman','#!/bin/sh\nprintf "%s\\n%s\\n" "$4" "$MIKEOS_GB_ROM_NAME" > "$TRACE"\n')
 file(lib/'run-retroarch','#!/bin/sh\nexit 42\n')
 file(lib/'viewport-test-save','#!/bin/sh\nexit 1\n')
 for n in ('run-gameman','mod-save-compat.py'):
  s=(P/'rootfs-overlay/usr/libexec/banana'/n).read_text().replace('/data',str(data)).replace('/usr/libexec/banana',str(lib)).replace('/usr/bin',str(bin)).replace('#!'+str(bin)+'/env python3','#!/usr/bin/env python3')
  file(lib/n,s)
 shutil.copy(base/'usr/libexec/banana/color_hacks.py',lib)
 # test actual compatibility helper with synthetic certified identity locally;
 # the production allowlist is not altered.
 sys.path.insert(0,str(lib))
 import importlib.util
 spec=importlib.util.spec_from_file_location("compat",lib/'mod-save-compat.py');mod=importlib.util.module_from_spec(spec);spec.loader.exec_module(mod)
 original=data/'roms/gb/base.gb';original.write_bytes(b"B"*524288)
 variant=data/'roms/gbc/test (Color Hack sample).gbc';variant.write_bytes(b"V"*524288)
 h=hashlib.sha256(variant.read_bytes()).hexdigest()
 normal=mod.normal_battery(data,original)
 payload=bytes(range(256))*32;normal.write_bytes(payload)
 import zlib
 mod.PROVEN[h]=(hashlib.sha256(original.read_bytes()).hexdigest(),8192,524288,f"{zlib.crc32(original.read_bytes()):08x}")
 check=data/'saves/gameman/fixture.sav'
 assert mod.inherit(h,check,data,original) and check.read_bytes()==payload
 check.write_bytes(b"existing");assert not mod.inherit(h,check,data,original) and check.read_bytes()==b"existing"
 check.unlink();assert not mod.inherit("0"*64,check,data,original)
 trace=r/'trace';e={**os.environ,"TRACE":str(trace)}
 def launch(p,*args,**kwargs):
  subprocess.run([str(lib/'run-gameman'),'gambatte',str(p),*args],env={**e,**kwargs},check=True,stdout=subprocess.PIPE,stderr=subprocess.PIPE)
  return trace.read_text().splitlines()
 a=launch(original);assert a[0]==str(normal) and a[1]==str(original)
 a=launch(variant);assert a[0].endswith('variant-'+h+'.sav') and a[1]=='mikeos-variant-'+h+'.gb'
 # Synthetic unknowns must not inherit via production allowlist.
 assert not pathlib.Path(a[0]).exists()
 iso=data/'banana/rom-mods/saves'/('a'*64);iso.mkdir()
 a=launch(variant,'--isolated-mod-saves',str(iso));assert a[0]==str(iso/'game.sav')
 (iso/'game.sav').write_bytes(b'played')
 a=launch(variant,'--isolated-mod-saves',str(iso));assert (iso/'game.sav').read_bytes()==b'played'
 a=launch(variant,MIKEOS_VIEWPORT_TEST='1');assert a[0].endswith('/viewport-test/scratch-battery/gb/'+h+'.sav')
 assert normal.read_bytes()==payload
 print('GB native launcher routes + compatibility guard + scratch isolation PASS')
