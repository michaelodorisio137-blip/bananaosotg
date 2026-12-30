#!/usr/bin/env python3
# Reproduce the new immutable test pack from the verified existing pack and
# two signed-by-content semantic metadata profiles. Never embeds ROM/art.
import copy,hashlib,json,re,struct,sys,zipfile
from pathlib import Path
def sha(b):return hashlib.sha256(b).hexdigest()
def fnv(b):
 h=14695981039346656037
 for x in b:h=((h^x)*1099511628211)&((1<<64)-1)
 return h
def verify_profile(b,expected_fnv):
 assert b[:8]==b'MKWCP001'
 h,n,version,fingerprint=struct.unpack_from('<QIIQ',b,8)
 assert h==expected_fnv and version==1 and n>0 and len(b)==32+n*72
 assert fnv(b[32:])==fingerprint
 rows=[struct.unpack_from('<Q',b,i)[0] for i in range(32,len(b),72)]
 assert rows==sorted(set(rows))
 assert all((p&15)<=7 and p>>4<=7 for i in range(32,len(b),72) for p in b[i+8:i+72])
 return n
if len(sys.argv)!=8:
 raise SystemExit('Usage: make-color-pack.py old.zip wl2.wcp wl3.wcp version new.zip ui-src generated-header')
old,wl2,wl3,ver,new,ui,header=sys.argv[1:]
old,new,ui,header=map(Path,(old,new,ui,header))
assert re.fullmatch(r'28\.\d+',ver)
assert sha(old.read_bytes())=='59fe3447410cc5cd66a8599d1a74b83c5092b6da5b32fcbabda40c01068274b5'
b2,b3=Path(wl2).read_bytes(),Path(wl3).read_bytes()
print('validated profile entries',verify_profile(b2,0xb9061e3d490f9893),verify_profile(b3,0x71961216a10dbd25))
versions={}
with zipfile.ZipFile(old) as z:
 assert z.testzip() is None
 doc=json.loads(z.read('VISUAL-PACK-MANIFEST.json'))
 patches={}
 for row,b in zip(doc['profiles'],[b2,b3]):
  path=row['path'];orig=z.read(path)
  assert path.endswith('.wcp') and sha(orig)==row['sha256']
  if orig!=b:versions[path]=(len(orig),sha(orig),len(b),sha(b))
  row['size']=len(b);row['sha256']=sha(b);patches[path]=b
 meta=(json.dumps(doc,sort_keys=True,indent=2)+'\n').encode()
 versions['VISUAL-PACK-MANIFEST.json']=(len(z.read('VISUAL-PACK-MANIFEST.json')),sha(z.read('VISUAL-PACK-MANIFEST.json')),len(meta),sha(meta))
 patches['VISUAL-PACK-MANIFEST.json']=meta
 with zipfile.ZipFile(new,'w',zipfile.ZIP_DEFLATED,compresslevel=9) as out:
  for i in z.infolist():out.writestr(copy.copy(i),patches.get(i.filename,z.read(i)))
 with zipfile.ZipFile(new) as n:
  assert n.testzip() is None and n.namelist()==z.namelist()
  assert set(i for i in z.namelist() if z.read(i)!=n.read(i))=={k for k,v in versions.items() if v[1]!=v[3]}
# Reproduce the compiled fallback exactly from the same validated bytes.
lines=['/* ROM fingerprints and semantic labels; no ROM graphics or audio bytes. */',
 '#define WC_ROM2 UINT64_C(0xb9061e3d490f9893)','#define WC_ROM3 UINT64_C(0x71961216a10dbd25)',
 'struct wc_tile { uint64_t hash; uint8_t material[64]; };']
for k,b in [(2,b2),(3,b3)]:
 lines.append('static const struct wc_tile wc_tiles%d[]={'%k)
 for i in range(32,len(b),72):
  h=struct.unpack_from('<Q',b,i)[0];lines.append('{UINT64_C(0x%016x),{'%h+','.join('0x%02x'%x for x in b[i+8:i+72])+'}},')
 lines.append('};')
header.write_text('\n'.join(lines)+'\n')
# Exact SHA-pinned UI; upgrade only known profile hashes (including 28.75).
m=ui/'src/test-data-manifest.h';s=m.read_text();s=s.replace('PackBytes = 497755','PackBytes = %d'%new.stat().st_size).replace('59fe3447410cc5cd66a8599d1a74b83c5092b6da5b32fcbabda40c01068274b5',sha(new.read_bytes()))
for path,(oldsize,oldsha,size,h) in versions.items():
 if oldsha==h:continue
 pat=r'\{"'+re.escape(path)+r'",'+str(oldsize)+r',"'+oldsha+r'",(true|false),"([^"]*)"\}'
 match=re.search(pat,s);assert match,path
 prior='|'.join(dict.fromkeys([oldsha]+([match[2]] if match[2] else []))) if match[1]=='true' else ''
 s=re.sub(pat,lambda _: '{"%s",%d,"%s",%s,"%s"}'%(path,size,h,match[1],prior),s,count=1)
m.write_text(s)
for path in [ui/'src/test-data-pack.h',ui/'src/settings_files.cpp']:
 s=path.read_text().replace('v3.0.28.77/MikeOS-28.77-test-data-pack.zip',f'v3.0.{ver}/MikeOS-{ver}-test-data-pack.zip').replace('MikeOS-28.77-test-data-pack.zip',f'MikeOS-{ver}-test-data-pack.zip')
 if path.name=='test-data-pack.h':
  oldcond='if(!missing&&(!*v.m->prior||current!=v.m->prior))'
  assert s.count(oldcond)==1
  s=s.replace(oldcond,'if(!missing&&!knownPriorProfile(*v.m,current))')
  s=s.replace('struct Planned{', '''inline bool knownPriorProfile(const Member&m,const std::string&current){
 if(current.size()!=64||!*m.prior)return false;
 const std::string path=m.path;
 if(path.rfind("banana/visual-packs/v1/gb/",0)!=0)return false;
 std::string prior=m.prior;
 size_t pos=0;
 while(pos<=prior.size()){
  size_t end=prior.find('|',pos);
  if(prior.substr(pos,end-pos)==current)return true;
  if(end==std::string::npos)break;
  pos=end+1;
 }
 return false;
}
struct Planned{''')
 path.write_text(s)
print('Pack',new.stat().st_size,sha(new.read_bytes()),'members changed',list(versions))
