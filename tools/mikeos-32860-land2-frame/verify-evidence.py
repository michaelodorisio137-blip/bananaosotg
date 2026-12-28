#!/usr/bin/env python3
"""Require the reviewed aggregate replay evidence for this exact OTA patch.
The ROMs, states, gameplay screenshots and music never enter public CI.
ARM64 CI additionally runs the independent synthetic render tests.
"""
import sys,json,hashlib
from pathlib import Path
def sha(p):return hashlib.sha256(Path(p).read_bytes()).hexdigest()
r=json.loads(Path(sys.argv[1]).read_text())
assert r["parent_source_sha256"]=="6ea6c0ce8fdd2d946c4bbaa602f6c470504e4d54378f1b008eeb74f0403af486"
assert r["patch_sha256"]==sha(sys.argv[2])
assert r["catalog_sha256"]==sha(sys.argv[3])
for name,frames in [("sml2_dx",3000),("sml2_dmg",3000),("wl1",6500),("wl3",4799)]:
 t=r["replays"][name];assert t["frames"]==frames and t["native_changed"]==0,name
assert r["replays"]["sml2_dx"]["completed"]==r["replays"]["sml2_dx"]["qualified"]>=2100
assert r["replays"]["wl1"]["map_changed"]==0 and r["replays"]["wl1"]["moving_map_frames"]>=407
assert r["replays"]["wl1"]["non_hud_changed_sample_frames"]==0
assert r["replays"]["wl3"]["expanded_changed"]==0
for name in ["sml2_dx","wl1_map","wl1_gameplay"]:
 t=r["host_cpu_ms"][name]
 assert 0<t["candidate_median"]<t["baseline_median"]*.90,name
 assert 0<t["candidate_p95"]<=t["baseline_p95"]*1.10,name
assert r["physical_device_speed"]=="unverified"
print("PASS exact candidate patch and catalog bound to retail replay evidence; physical speed still unverified.")
