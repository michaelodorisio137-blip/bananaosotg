#!/usr/bin/env python3
from pathlib import Path
import zipfile,hashlib,shutil,sys,os
r=Path(__file__).resolve().parent
out=Path(sys.argv[1]).resolve()
ov=out/'root-overlay'
d=ov/'usr/libexec/banana/assist'
d.mkdir(parents=True,exist_ok=True)
(ov/'usr/bin').mkdir(parents=True,exist_ok=True)
shutil.copy2(r/'mikeos-assist-arm64',ov/'usr/bin/mikeos-assist')
for f in ('headless-fowld.py','fowlbridge.py'):shutil.copy2(r/f,d/f)
shutil.copy2(r/'mikeos-assist-control',d.parent/'mikeos-assist-control')
(d.parent/'mikeos-assist-control').chmod(0o755)
for w in sorted((r/'fowl-arm-wheels').glob('*.whl')):
 if w.name.startswith(('magic_wormhole_mailbox_server','magic_wormhole_transit_relay')):continue
 with zipfile.ZipFile(w) as z:z.extractall(d/'site')
for f in ('patch-ui.py','patch-share.py','README.md','requirements-arm64.lock'):shutil.copy2(r/f,out/f)
with (out/'SHA256SUMS').open('w') as f:
 for p in sorted(ov.rglob('*')):
  if p.is_file():f.write(f"{hashlib.sha256(p.read_bytes()).hexdigest()}  {p.relative_to(out)}\n")
