import pathlib,tempfile,os,subprocess,hashlib
P=pathlib.Path(__file__).resolve().parent
with tempfile.TemporaryDirectory() as d:
 r=pathlib.Path(d);data=r/'data';lib=r/'usr/libexec/banana';bin=r/'usr/bin';share=r/'usr/share'
 for p in (data/'roms/gba',data/'banana/rom-mods/saves',data/'banana/launch-logs',data/'bios',lib/'dual-display-sdl',bin,share/'banana/gba-cheats/native'):
  p.mkdir(parents=True,exist_ok=True)
 def file(p,s):p.write_text(s);p.chmod(0o755)
 file(bin/'banana-perf','#!/bin/sh\nexit 0\n')
 file(lib/'azeez-perf-snapshot','#!/bin/sh\nexit 0\n')
 file(lib/'viewport-test-save','#!/bin/sh\nexit 1\n')
 file(bin/'t2mgba','#!/bin/sh\nprintf "%s\\n%s\\n%s\\n%s\\n" "$2" "${T2MGBA_CHEAT_FILE:-}" "${T2MGBA_CHEAT_ID_DIR:-}" "${T2MGBA_CHEAT_SEED:-${T2MGBA_CHEAT_NAME_SEED:-}}" > "$TRACE"\n')
 (lib/'dual-display-sdl/libSDL2-2.0.so.0').touch()
 s=(P/'rootfs-overlay/usr/libexec/banana/run-t2mgba').read_text().replace('/data',str(data)).replace('/usr/libexec/banana',str(lib)).replace('/usr/bin',str(bin)).replace('/usr/share',str(share))
 file(lib/'run-t2mgba',s)
 normal=data/'roms/gba'/'Game.gba';normal.write_bytes(b'ordinary')
 variant=data/'roms/gba'/'Game (Color Hack test).gba';variant.write_bytes(b'variant')
 (share/'banana/gba-cheats/native'/'Game.cht').write_text('test base cheat')
 (normal.with_suffix('.gba.azeez-profile')).write_text('save=ordinary\ncheats=ordinary\ndatabase=Game\n')
 (variant.with_suffix('.gba.azeez-profile')).write_text('save=ordinary\ncheats=ordinary\ndatabase=Game\n')
 trace=r/'trace'; env=dict(os.environ,TRACE=str(trace))
 def run(p,*args,**kw):
  subprocess.run([str(lib/'run-t2mgba'),str(p),*args],env={**env,**kw},check=True,stdout=subprocess.PIPE,stderr=subprocess.PIPE)
  return trace.read_text().splitlines()
 a=run(normal);assert a[0].endswith('/ordinary.srm') and a[1].endswith('/ordinary.cht') and a[3].endswith('/Game.cht')
 h=hashlib.sha256(variant.read_bytes()).hexdigest()
 a=run(variant);assert a[0].endswith('/variant-'+h+'.srm') and a[2].endswith('/gba-cheat-profiles') and not a[3]
 iso=data/'banana/rom-mods/saves'/('d'*64);iso.mkdir()
 a=run(normal,'--isolated-mod-saves',str(iso));assert a[0]==str(iso/'game.srm') and a[1]==str(iso/'game.cht') and not a[3]
 a=run(variant,MIKEOS_VIEWPORT_TEST='1');assert a[0].endswith('/viewport-test/scratch-battery/gba/'+h+'.srm') and a[2].endswith('/viewport-test/gba-cheat-profiles') and not a[3]
 print('GBA launcher acceptance: baseline pins untouched; managed hash battery; Plaza isolated battery+cheats; profile/DB cross-inheritance blocked; viewport scratch route PASS')
