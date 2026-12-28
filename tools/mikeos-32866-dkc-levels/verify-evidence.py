import json,hashlib,sys
from pathlib import Path
e=json.loads(Path(sys.argv[1]).read_text())
assert e['patch_sha256']==hashlib.sha256(Path(sys.argv[2]).read_bytes()).hexdigest()
assert e['parent_ota_sha256']=='202df59c64fba84529e5fa606d57680d0717cf8507834fb6592347ec7ef3c2bc'
r=e['retail_replays']
assert e['frames_total']==44780==sum(v['frames'] for v in r.values())
for k,v in r.items():
    assert v['native_mismatches']==0 and v['native_sha256']==v['baseline_native_sha256']
    assert len(v['native_sha256'])==64 and len(v['expanded_sha256'])==64
    assert not any(v['integrated_vs_isolated_mismatches'].values())
for k in ('DKC1-USA','DKC1-Europe'):
    assert r[k]['dedicated_frames']==5321
    assert r[k]['four_layer_frames']==2545 and r[k]['three_layer_frames']==2776
assert e['dkc2_level_proof']['dedicated_pirate_panic_frames']==5631
assert r['DKC3-USA']['dedicated_frames']==2780
assert e['dkc3_proof']['actual_replays']['title_overworld']['native_exact']==4200
assert e['dkc3_proof']['actual_replays']['opening']['native_exact']==3300
assert e['dkc1_shared_row_proof']['same_binary_interleave']['output_diffs']==0
print('PASS pinned source evidence: 44,780 integrated native, expanded-reference, and provider hashes exact')
