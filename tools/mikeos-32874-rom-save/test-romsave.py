from pathlib import Path
import hashlib, subprocess, tempfile, sys, zipfile, os
src=Path(sys.argv[1]).resolve(); harness=Path(sys.argv[2]).resolve(); pack=Path(sys.argv[3]).resolve()
with tempfile.TemporaryDirectory() as tmp:
 p=Path(tmp); exe=p/'test'
 subprocess.run(['g++','-std=c++17','-O2','-Wall','-Wextra','-Werror','-I'+str(src),str(harness),str(src/'zipdir.cpp'),'-ldl','-lz','-pthread','-o',str(exe)],check=True)
 def run(*args,ok=True):
  q=subprocess.run([str(exe),*map(str,args)],capture_output=True,text=True)
  assert (q.returncode==0)==ok,(args,q.returncode,q.stdout,q.stderr)
  return q.stdout.strip()
 raw=p/'rom.gba'; b=b'fixture ROM'+bytes(range(256))*123; raw.write_bytes(b); digest=hashlib.sha256(b).hexdigest()
 assert run('identify',raw)==digest
 z=p/'rom.zip'
 with zipfile.ZipFile(z,'w',zipfile.ZIP_DEFLATED) as f:f.writestr('folder/test.gba',b);f.writestr('README.txt','demo')
 assert run('identify',z)==digest
 with zipfile.ZipFile(z,'a') as f:f.writestr('another.gbc',b)
 run('identify',z,ok=False)
 run('match',digest,ok=False)
 symlink=p/'link.gba'; symlink.symlink_to(raw);run('identify',symlink,ok=False)
 with zipfile.ZipFile(pack) as f:
  pre='banana/viewport-test/complete-saves/'
  manifest=f.read(pre+'manifest.tsv')
  rows=[line.split('\t') for line in manifest.decode().splitlines()]
  assert len(rows)==17
  for i,(rom,h,size,name) in enumerate(rows):
   assert run('match',rom)==name
   root=p/f'card{i}'; (root/'saves').mkdir(parents=True); ordinary=root/'saves/normal.sav';ordinary.write_bytes(b'normal')
   assert 'selected test save' in run(pack,root,name)
   installed={str(x.relative_to(root)) for x in (root/'banana').rglob('*') if x.is_file() and x.name!='.test-data-pack.lock'}
   assert installed=={pre+name,pre+'manifest.tsv',pre+'provenance.json'},installed
   for path in installed:assert (root/path).read_bytes()==f.read(path)
   assert ordinary.read_bytes()==b'normal'
   assert 'already installed' in run(pack,root,name)
   (root/pre/name).write_bytes(b'modified')
   run(pack,root,name,ok=False);assert (root/pre/name).read_bytes()==b'modified'
  root=p/'absent';root.mkdir();run(pack,root,'missing.sav',ok=False);assert not list(root.iterdir())
  root=p/'incremental';root.mkdir()
  run(pack,root,rows[0][3]);run(pack,root,rows[1][3]);assert (root/pre/rows[0][3]).exists() and (root/pre/rows[1][3]).exists()
 print('PASS 17 exact ROM hashes and selective seeds, raw and ZIP hashing, ambiguous and symlink rejection, existing saves protected, incremental install.')
