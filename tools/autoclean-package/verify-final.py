import json,runpy
from pathlib import Path
manifest=runpy.run_path('tools/gb-top-screen/overlay.py')['manifest']
a,b=manifest(Path('before')),manifest(Path('verified'))
expected=set(json.loads(Path('expected-change-list.json').read_text()))
changed={p for p in a.keys()|b.keys() if a.get(p)!=b.get(p)}
assert changed==expected,(changed,expected)
assert set(a)==set(b)
for p in expected:assert a[p][:3]==b[p][:3],p
print('PASS re-extracted final rootfs exactly matches authorized paths, all unrelated files and metadata preserved')
