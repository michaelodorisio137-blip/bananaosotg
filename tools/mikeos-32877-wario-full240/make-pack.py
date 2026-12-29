import zipfile,json,hashlib,sys
from pathlib import Path
old=Path(sys.argv[1]);new=Path(sys.argv[2]);profile=Path(__file__).resolve().parent
manifest=json.loads((profile/'visual-profile-manifest-entry.json').read_text())
path=manifest['path']
data=(profile/Path(path).name).read_bytes()
def sha(x):return hashlib.sha256(x).hexdigest()
assert sha(old.read_bytes())=='c24fcc726ae21788e75fb2ea8f50fa1abbb3a58fcf38c6f4ad8ee78cd6b22cc7'
assert sha(data)==manifest['sha256'] and len(data)==manifest['size']
with zipfile.ZipFile(old) as z,zipfile.ZipFile(new,'w',zipfile.ZIP_DEFLATED,compresslevel=9) as n:
 assert z.testzip() is None and path in z.namelist()
 doc=json.loads(z.read('VISUAL-PACK-MANIFEST.json'));rows=doc['profiles'];r=next(x for x in rows if x['path']==path)
 assert r['sha256']=='2224dfa4e5c57d880ad7b69601498e3a41399a747df444b1002d9bd45998f4e1'
 r.update(manifest)
 for i in z.infolist():n.writestr(i,data if i.filename==path else (json.dumps(doc,sort_keys=True,indent=2)+'\n').encode() if i.filename=='VISUAL-PACK-MANIFEST.json' else z.read(i))
with zipfile.ZipFile(old) as z,zipfile.ZipFile(new) as n:
 assert n.testzip() is None;assert z.namelist()==n.namelist()
 assert [i for i in z.namelist() if z.read(i)!=n.read(i)]==[path,'VISUAL-PACK-MANIFEST.json']
 print('members unchanged except WL3 profile and manifest',len(n.namelist()),new.stat().st_size,sha(new.read_bytes()))
