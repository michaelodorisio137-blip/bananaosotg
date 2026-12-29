#!/usr/bin/env python3
# This CI uses only generated toy data; the private retail QA pack is never uploaded.
from pathlib import Path
import zipfile,hashlib,subprocess,tempfile,os,shutil,sys
src=Path(sys.argv[1]).resolve()
harness=Path(sys.argv[2]).resolve()
def sha(b): return hashlib.sha256(b).hexdigest()
with tempfile.TemporaryDirectory() as t:
 d=Path(t); inc=d/'include';inc.mkdir()
 for name in ('test-data-pack.h','settings_curl.h','zipdir.h','zipdir.cpp'): shutil.copy(src/name,inc/name)
 entries={
 'banana/viewport-test/complete-saves/demo-complete.sav':b'fixture save',
 'banana/viewport-test/complete-saves/manifest.tsv':b'fixture manifest v2',
 'banana/viewport-test/complete-saves/provenance.json':b'{}',
 'banana/scene-precache/gb/demo.l1pc':b'fixture cache',
 'reference-only-unverified/README.txt':b'never install this',
 }
 pack=d/'fixture.zip'
 with zipfile.ZipFile(pack,'w',zipfile.ZIP_DEFLATED) as z:
  for p,b in entries.items():z.writestr(p,b)
 rows=[]
 for p,b in entries.items():
  prior=sha(b'fixture manifest v1') if p.endswith('manifest.tsv') else ''
  rows.append('{"%s",%d,"%s",%s,"%s"}'%(p,len(b),sha(b),str(p.startswith('banana/')).lower(),prior))
 (inc/'test-data-manifest.h').write_text('''#pragma once
 namespace banana { namespace testpack {
 struct Member { const char*path;unsigned size;const char*sha;bool install;const char*prior; };
 static constexpr unsigned PackBytes=%d;
 static constexpr char PackSHA[]="%s";
 static constexpr Member Members[]={%s};
 }}
 '''%(pack.stat().st_size,sha(pack.read_bytes()),','.join(rows)))
 bin=d/'test-installer'
 subprocess.run(['g++','-std=c++17','-O2','-Wall','-Wextra','-Werror','-I'+str(inc),str(harness),str(inc/'zipdir.cpp'),'-ldl','-lz','-pthread','-o',str(bin)],check=True)
 def fresh(name):r=d/name;r.mkdir();return r
 def run(p,r,mode='',success=True):
  q=subprocess.run([str(bin),str(p),str(r)]+([mode]if mode else []),capture_output=True,text=True)
  assert (q.returncode==0)==success,(q.returncode,q.stdout,q.stderr)
  print(r.name,mode,q.stdout.strip())
 def installed(r):
  for n,b in entries.items():
   if n.startswith('banana/'):assert (r/n).read_bytes()==b
   else:assert not (r/n).exists()
 r=fresh('fresh');(r/'saves').mkdir();(r/'saves/normal.sav').write_bytes(b'untouched')
 run(pack,r);installed(r);before={n:(r/n).stat().st_mtime_ns for n in entries if n.startswith('banana/')}
 run(pack,r);assert all((r/n).stat().st_mtime_ns==before[n] for n in before)
 assert (r/'saves/normal.sav').read_bytes()==b'untouched'
 r=fresh('old');n='banana/viewport-test/complete-saves/manifest.tsv';(r/n).parent.mkdir(parents=True);(r/n).write_bytes(b'fixture manifest v1');run(pack,r);installed(r)
 r=fresh('conflict');n='banana/viewport-test/complete-saves/demo-complete.sav';(r/n).parent.mkdir(parents=True);(r/n).write_bytes(b'custom')
 run(pack,r,success=False);assert (r/n).read_bytes()==b'custom';assert not (r/'banana/scene-precache/gb/demo.l1pc').exists()
 r=fresh('symlink-folder');outside=fresh('outside');os.symlink(outside,r/'banana');run(pack,r,success=False);assert not list(outside.iterdir())
 r=fresh('symlink-file');(r/n).parent.mkdir(parents=True);f=outside/'safe';f.write_bytes(b'untouched');os.symlink(f,r/n);run(pack,r,success=False);assert f.read_bytes()==b'untouched'
 bad=d/'tamper.zip';b=bytearray(pack.read_bytes());b[35]^=1;bad.write_bytes(b)
 r=fresh('bad');run(bad,r,success=False);assert not (r/'banana').exists()
 bad=d/'short.zip';bad.write_bytes(pack.read_bytes()[:-1]);r=fresh('short');run(bad,r,success=False);assert not (r/'banana').exists()
 for mode in ('cancel','wrongdev','physical'):
  r=fresh(mode);run(pack,r,mode,False);assert not (r/'banana').exists()
 print('PASS synthetic exact manifest installer fixtures (no private data).')
