import json,hashlib,os,re,subprocess,sys,zipfile
from pathlib import Path,PurePosixPath
cfg=json.loads(Path(sys.argv[1]).read_text());repo=os.environ['GITHUB_REPOSITORY']
def gh_obj(path):
 return json.loads(subprocess.check_output(['gh','api',path]))
for c in cfg['components']:
 run=gh_obj(f'repos/{repo}/actions/runs/{c["run"]}')
 assert run['conclusion']=='success' and run['head_sha']==c['commit'],(c['name'],run.get('conclusion'),run.get('head_sha'))
 a=gh_obj(f'repos/{repo}/actions/artifacts/{c["artifact"]}')
 assert a['workflow_run']['id']==c['run'] and not a['expired'],c['name']
 f=Path(c['name']+'.zip')
 with f.open('wb') as out:subprocess.run(['gh','api',f'repos/{repo}/actions/artifacts/{c["artifact"]}/zip'],stdout=out,check=True)
 assert hashlib.file_digest(f.open('rb'),'sha256').hexdigest()==c['sha256'],c['name']
 d=Path(c['name']);d.mkdir()
 with zipfile.ZipFile(f) as z:
  for n in z.infolist():
   p=PurePosixPath(n.filename)
   assert not p.is_absolute() and '..' not in p.parts and (n.external_attr>>16&0o170000)!=0o120000,n.filename
   z.extract(n,d)
 checksum_dir=d/c.get('checksum_dir','.')
 if c.get('source_commit_required',True):
  commit=(checksum_dir/'SOURCE-COMMIT').read_text().strip()
  assert commit==c['commit'],(c['name'],commit,c['commit'])
 for line in (checksum_dir/'SHA256SUMS').read_text().splitlines():
  m=re.match(r'^([0-9a-f]{64}) [ *](.+)$',line);assert m,line
  n=PurePosixPath(m[2]);assert not n.is_absolute() and '..' not in n.parts,m[2]
 subprocess.run(['sha256sum','-c','SHA256SUMS'],cwd=checksum_dir,check=True)
 print('PASS immutable component',c['name'],c['artifact'],c['commit'])
