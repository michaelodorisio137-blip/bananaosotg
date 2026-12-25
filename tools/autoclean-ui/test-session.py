import hashlib,importlib.machinery,importlib.util,os,struct,sys,tempfile,zipfile
from pathlib import Path
loader=importlib.machinery.SourceFileLoader("session",sys.argv[1])
spec=importlib.util.spec_from_loader(loader.name,loader)
mod=importlib.util.module_from_spec(spec);loader.exec_module(mod)
os.environ['AZEEZ_EXPANDED_VIEWPORT']='1'
with tempfile.TemporaryDirectory() as d:
 p=Path(d); cores=p/'cores';cores.mkdir()
 core=cores/'fceumm_libretro.so';core.touch()
 rom=p/'game.nes'; image=b'NES\x1a\x01\x01'+bytes(10+16384+8192);rom.write_bytes(image)
 sha=hashlib.sha256(image).hexdigest();profile=p/'profiles'/f'1-{sha}.profile'
 def launch(name,game=rom):
  sess=p/name;sess.mkdir(mode=0o700)
  v=mod.prepare(sess,p/'profiles','nes',str(core),str(game),cores)
  meta=(sess/'meta').read_text().split()
  assert meta[:4]==['1','2','3','11']
  return struct.unpack('<IIII',Path(v).read_bytes())[-1]
 assert launch('new')==11
 # The existing manual Extended value remains literal.
 profile.write_bytes(struct.pack('<IIII',mod.MAGIC,mod.VERSION,1,10));profile.chmod(0o600)
 assert launch('manual')==10
 renamed=p/'renamed.nes';renamed.write_bytes(image)
 assert launch('rename',renamed)==10
 z=p/'archive.zip'
 with zipfile.ZipFile(z,'w') as f:f.writestr('game.nes',image)
 assert launch('zip',z)==10
 # Auto Clean is persisted, and an unrelated game's fresh default is independent.
 profile.write_bytes(struct.pack('<IIII',mod.MAGIC,mod.VERSION,1,11))
 assert launch('auto')==11
 altered=p/'other.nes';altered.write_bytes(image[:-1]+b'\x01')
 assert launch('new-game',altered)==11
 assert mod.sanitize(15,2,3,11,1)==11
 assert mod.sanitize(3,2,3,10,4)==2
 print('PASS launch preparation: SHA256 defaults, old manual, renamed/ZIP identity, automatic reload, invalid OBJ/non-NES modes')
