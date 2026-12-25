import hashlib,json,os,re,shutil,subprocess,sys,runpy
from pathlib import Path
config=json.loads(Path(sys.argv[1]).read_text());root=Path('rootfs');before=Path('before');ota=Path('ota')
expected={"etc/banana/version"}
def sha(p):return hashlib.file_digest(p.open('rb'),'sha256').hexdigest()
def regular(p):return p.is_file() and not p.is_symlink()
def needed(p):
 return set(re.findall(r'\(NEEDED\).*?\[(.*?)\]',subprocess.check_output(['readelf','-d',str(p)],text=True)))
def overlay(src,dest,allow=None):
 src=Path(src);dest=Path(dest)
 assert regular(src) and regular(root/dest) and regular(before/dest),(src,dest)
 assert str(dest) not in expected,f'duplicate overlay {dest}'
 expected.add(str(dest))
 if src.open('rb').read(4)==b'\x7fELF':
  ident=src.open('rb').read(20)
  assert ident[4]==2 and ident[5]==1 and int.from_bytes(ident[18:20],'little')==183,src
  old,new=needed(before/dest),needed(src)
  if allow:
   assert old-new==set(allow['removed']) and new-old==set(allow['added']),(dest,old,new)
   for lib in new-old:
    assert any((before/path/lib).exists() for path in ['lib','usr/lib']),(dest,lib)
  else:assert old==new,(dest,old,new)
 shutil.copyfile(src,root/dest);assert sha(src)==sha(root/dest)
for comp in config['components']:
 d=Path(comp['name'])
 for dest,source in comp.get('install',{}).items():overlay(d/source,dest,comp.get('needed_changes',{}).get(dest))
 for dest,source in comp.get('sources',{}).items():
  src=d/source
  assert dest.endswith('-corresponding-source.tar.gz') and regular(src)
  subprocess.run(['gzip','-t',str(src)],check=True)
  shutil.copyfile(src,ota/dest);assert sha(src)==sha(ota/dest)
launcher=root/'usr/libexec/banana/run-retroarch'
for patch in config.get('launcher_patches',[]):
 assert regular(launcher)
 if patch['type']=='diff':subprocess.run(['patch','--batch','--fuzz=0','-p1','-d',str(root),'-i',str(Path(patch['path']).resolve())],check=True)
 elif patch['type']=='python':subprocess.run(['python3',patch['path'],str(launcher)],check=True)
 else:raise ValueError(patch['type'])
 expected.add('usr/libexec/banana/run-retroarch')
for test in config.get('launcher_tests',[]):subprocess.run(['python3',test,str(launcher)],check=True)
subprocess.run(['sh','-n',str(launcher)],check=True)
for path in expected:
 if path.startswith('usr/libexec/banana/') and path != 'usr/libexec/banana/classic-layer-session':
  f=root/path
  if f.open('rb').read(9)==b'#!/bin/sh':subprocess.run(['sh','-n',str(f)],check=True)
(root/'etc/banana/version').write_text(config['version']+'\n')
manifest=runpy.run_path('tools/gb-top-screen/overlay.py')['manifest']
a,b=manifest(before),manifest(root)
changed={p for p in a.keys()|b.keys() if a.get(p)!=b.get(p)}
assert changed==expected,(changed^expected,changed)
assert set(a)==set(b)
for p in expected:assert a[p][:3]==b[p][:3],p
Path('expected-change-list.json').write_text(json.dumps(sorted(expected)))
print('PASS exact authorized overlay changes, paths, permissions/owners; no unrequested additions or deletions.')
