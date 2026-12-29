from pathlib import Path
import hashlib, json, shutil, sys, zipfile
base, dest = map(Path,sys.argv[1:3])
expected='4643b690f162076bc95f94f96c6a2429143d20b198576e8303b75b430fa68741'
sha=lambda data:hashlib.sha256(data).hexdigest()
assert sha(base.read_bytes())==expected
shutil.copyfile(base,dest)
profiles=[]
with zipfile.ZipFile(dest,'a') as z:
 for f in sorted(Path(__file__).resolve().parent.glob('*.wcp')):
  b=f.read_bytes();p='banana/visual-packs/v1/gb/'+f.name
  zi=zipfile.ZipInfo(p,(2026,12,29,22,0,0));zi.create_system=3;zi.external_attr=0o100644<<16
  z.writestr(zi,b)
  profiles.append({'path':p,'sha256':sha(b),'size':len(b),'type':'sprite-material-mask','rom_sha256':f.name.split('-')[-1].split('.')[0]})
 assert len(profiles)==2
 doc={'schema':1,'min_reader':1,'profiles':profiles}
 b=(json.dumps(doc,sort_keys=True,indent=2)+'\n').encode()
 zi=zipfile.ZipInfo('VISUAL-PACK-MANIFEST.json',(2026,12,29,22,0,0));zi.create_system=3;zi.external_attr=0o100644<<16;z.writestr(zi,b)
with zipfile.ZipFile(base) as old,zipfile.ZipFile(dest) as new:
 assert new.testzip() is None
 assert len(new.namelist())==len(old.namelist())+3
 for n in old.namelist():assert old.read(n)==new.read(n)
print(len(dest.read_bytes()),sha(dest.read_bytes()))
