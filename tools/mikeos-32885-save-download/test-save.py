#!/usr/bin/env python3
import hashlib, pathlib, subprocess, tempfile, os, sys
exe,bundle,launcher=sys.argv[1:]
bundle=pathlib.Path(bundle).resolve()
sha=lambda b:hashlib.sha256(b).hexdigest()
with tempfile.TemporaryDirectory() as tmp:
 r=pathlib.Path(tmp); card=r/'card'; card.mkdir(); (card/'banana').mkdir()
 ordinary=card/'ordinary.sav'; ordinary.write_bytes(b'my live save')
 catalog=r/'missing'
 entries=(bundle/'manifest.tsv').read_text().splitlines()
 assert len(entries)==17
 for entry in entries:
  rom,digest,size,name=entry.split()
  system='gb' if name.startswith(('sml','smbdx','wl1-','wl2-','wl3-','wlre-')) else 'gba'
  subprocess.run([exe,rom,system,str(catalog),str(bundle),str(card)],check=True)
  out=card/'banana/viewport-test/downloaded-saves'/rom/('complete-'+digest+'.sav')
  assert out.read_bytes()==(bundle/name).read_bytes(); assert sha(out.read_bytes())==digest
 print('PASS all 17 pinned seed identities, byte lengths and digests')
 rom=sha(b'new synthetic ROM'); data=b'new synthetic battery'; digest=sha(data); size=str(len(data))
 b=r/'bundle'; b.mkdir(); (b/'new.sav').write_bytes(data)
 catalog.write_text(f'{rom}\t{digest}\t{size}\tgba\tnew.sav\t-\n')
 args=[exe,rom,'gba',str(catalog),str(b),str(card)]
 subprocess.run(args,check=True); subprocess.run(args,check=True)
 out=card/'banana/viewport-test/downloaded-saves'/rom/('complete-'+digest+'.sav')
 assert out.read_bytes()==data
 helper=r/'helper'; helper.write_text(pathlib.Path(launcher).read_text().replace('/data/banana',str(card/'banana')))
 helper.chmod(0o700)
 env=dict(os.environ,MIKEOS_DOWNLOADED_SAVE='1',MIKEOS_SAVE_ROM_SHA=rom,MIKEOS_SAVE_SEED_SHA=digest,MIKEOS_SAVE_SEED_SIZE=size)
 proc=subprocess.run([str(helper),'gba',rom],env=env,text=True,capture_output=True,check=True)
 scratch=pathlib.Path(proc.stdout.strip()); assert scratch.read_bytes()==data and '.download-' in str(scratch)
 scratch.write_bytes(b'my isolated progress')
 proc=subprocess.run([str(helper),'gba',rom],env=env,text=True,capture_output=True,check=True)
 assert pathlib.Path(proc.stdout.strip()).read_bytes()==b'my isolated progress'
 assert subprocess.run([str(helper),'gba',sha(b'wrong')],env=env).returncode!=0
 out.write_bytes(b'bad seed'); assert subprocess.run(args).returncode!=0; assert out.read_bytes()==b'bad seed'
 assert subprocess.run([str(helper),'gba',rom],env=env).returncode!=0
 out.unlink(); out.symlink_to(ordinary)
 assert subprocess.run(args).returncode!=0
 out.unlink(); row=catalog.read_text();catalog.write_text(row+row)
 assert subprocess.run(args).returncode!=0
 assert subprocess.run([exe,sha(b'unknown'),'gba',str(catalog),str(b),str(card)]).returncode!=0
 assert ordinary.read_bytes()==b'my live save'
 print('PASS synthetic catalog additions, exact launch scratch and resume, wrong digest, mismatched ROM, symlink, duplicate, unknown, ordinary save intact')
