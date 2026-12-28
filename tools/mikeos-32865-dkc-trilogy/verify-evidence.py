import json,hashlib,sys
from pathlib import Path
e=json.loads(Path(sys.argv[1]).read_text())
assert e['patch_sha256']==hashlib.sha256(Path(sys.argv[2]).read_bytes()).hexdigest()
assert e['parent_ota_sha256']=='66a27b90fb9640da9d86de74432400224d60e54ac19f2439a8fafeaca388c5a1'
r=e['retail_replays']
assert e['frames_total']==34000==sum(x['frames'] for x in r.values())
for k,x in r.items():
 assert x['native_mismatches']==0 and len(x['native_sha256'])==64
 if 'dedicated_expanded_mismatches' in x: assert x['dedicated_expanded_mismatches']==0
 else: assert x['expanded_mismatches']==0
assert [r['DKC1-'+k]['dedicated_frames'] for k in ('us','eu')]==[3857,3857]
assert r['DKC2-USA']['dedicated_frames']==8972 and r['DKC2-USA']['interactive_map_frames']==1556
assert r['DKC3-USA-menu-map']['map_active_frames']==1505
assert r['DKC3-USA-menu-map']['map_water_proof']['nearest_exterior_water_pixel_exact']==320
print('PASS pinned host replay evidence, 34,000 native frame hashes exact, dedicated exterior outputs unchanged in integration')
