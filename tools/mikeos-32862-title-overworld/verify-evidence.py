from pathlib import Path
import hashlib,json,sys
e=json.loads(Path(sys.argv[1]).read_text());p=Path(sys.argv[2])
assert len(e['patches'])==3
assert set(e['patches'])=={x.name for x in p.glob('*.patch')}
for f,h in e['patches'].items(): assert hashlib.sha256((p/f).read_bytes()).hexdigest()==h, f
w=e['wario']
assert w['frames_per_rom']==4500 and w['original_title_frames']==w['re_title_frames']==185
assert w['native_title_pixels_each']==185*160*144 and w['authored_water_exterior_pixels_each']>0
assert w['original_island_frames']==1423 and w['original_island_native_pixels']==1423*160*144
assert w['original_moving_island_frames']==407 and w['re_island_frames']==731 and w['re_gameplay_expanded_frames']==1713
assert w['original_gameplay_frame_hashes_exact']==1722 and w['re_gameplay_frame_hashes_exact']==1732 and w['re_map_hashes_exact']==1367
assert w['host_original_map_ms_after']<w['host_original_map_ms_before']
l=e['land2_detail'];n=e['land2_navigation']
assert l['patch_sha256']==n['patch_sha256']==e['patches']['02-land2-panel.patch']
for rom in ('dx','dmg'):
 d=l[rom];v=n[rom]
 assert d['frames']==d['candidate_frames']==1700 and d['all_raw_native_hashes_equal'] and d['all_mode4_expanded_hashes_equal']
 assert d['raw_native_baseline_hashlist_sha256']==d['raw_native_candidate_hashlist_sha256']
 assert d['gameplay_expanded_baseline_hashlist_sha256']==d['gameplay_expanded_candidate_hashlist_sha256']
 assert d['island_frames']==d['hud_exact_relocated_frames'] and d['native_world_mismatches']==0
 assert v['frames']==v['candidate_frames']==3600 and v['native_mismatches']==v['mode4_expanded_mismatches']==0
 assert v['native_hashlist_baseline']==v['native_hashlist_candidate'] and v['gameplay_hashlist_baseline']==v['gameplay_hashlist_candidate']
 assert v['island_frames']==v['hud_moved_frames'] and v['native_panel_mismatches']==0
 for m in ('title','island'): assert d['host_cpu_median_ms'][m]['candidate']<d['host_cpu_median_ms'][m]['baseline']
assert sum(l[r]['mode4_gameplay_frames']+n[r]['gameplay_frames'] for r in ('dx','dmg'))==5313
s=e['smbdx'];assert s['patch_sha256']==e['patches']['03-smbdx-panel.patch']
assert s['actual_replay_frames']==4200 and s['actual_native_candidate_sha256']==s['actual_native_baseline_sha256']
assert s['gameplay_pause_frames']==1906 and s['gameplay_expanded_candidate_sha256']==s['gameplay_expanded_baseline_sha256']
assert s['qualified_frames']==sum(s[x+'_frames'] for x in ('title','menu','file','world'))==1727
assert s['qualified_native_pixels_exact']==1727*160*144 and s['world_frames']==628
for m in ('title','menu','file','world'): assert s['cpu_ms_'+m]['candidate_mean_ms']<s['cpu_ms_'+m]['base_mean_ms']
assert not e['device_fps_verified']
print('PASS exact patch-tied Wario, SML2/DX, SMBDX production replay gates; handheld FPS pending')
