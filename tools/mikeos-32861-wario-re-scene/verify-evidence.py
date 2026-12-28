import hashlib, json, pathlib, sys
e=json.loads(pathlib.Path(sys.argv[1]).read_text())
assert hashlib.sha256(pathlib.Path(sys.argv[2]).read_bytes()).hexdigest()==e['patch_sha256']
assert e['frames']==4500 and e['native_baseline_hash']==e['native_candidate_hash']=='232a0d6bf3a60b6c'
assert e['expanded_gameplay_frames']==e['hud_moved_frames']==1713
assert e['gameplay_frames']==1732 and e['expanded_gameplay_frames']/e['gameplay_frames']>0.98
assert e['native_world_pixels_exact']==1713*160*136
assert e['island_frames']==731 and e['island_native_pixels_exact']==731*160*144
assert e['island_water_pixels']>0 and e['qualified_moving_map_frames']>=200
assert e['host_cpu_ms_gameplay_candidate']<e['host_cpu_ms_gameplay_baseline']
assert hashlib.sha256(pathlib.Path(sys.argv[3]).read_bytes()).hexdigest()==e['test_sha256']
assert e['production_initialized_frames_matched']==4491 and e['production_qualified_frame_differences']==0
assert e['production_gameplay_cpu_ms']<e['host_cpu_ms_gameplay_baseline']
assert e['pause_replay_frames']==4500 and e['pause_expanded_gameplay_frames']==1172
assert e['pause_native_world_pixels_exact']==1172*160*136 and e['pause_safe_native_fallback']
assert e['pause_resume_expanded_by_frame']<=3510 and e['pause_raw_digest']=='4201445f9a5496bf'
assert e['device_fps_verified'] is False
print('PASS private first-course and island replay evidence tied to exact patch; physical FPS pending')
