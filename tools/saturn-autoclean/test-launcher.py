from pathlib import Path
import sys,tempfile,subprocess
s=Path(sys.argv[1]).read_text()
assert s.count('saturn:yabasanshiro_libretro.so:l3 ]; then j=game; fi')==1
assert 'AZ_SAT_FILTER=$(setting rgds_saturn_texfilter)' in s
a=s.index('    az_sat_filter_opt() {')
b=s.index('    az_sat_perf_opt "$AZ_SATOPT',a)
fn=s[a:b]
with tempfile.TemporaryDirectory() as d:
 f=Path(d)/'game.opt'
 f.write_text('yabasanshiro_polygon_mode = "perspective_correction"\nyabasanshiro_texture_filter = "point"\nyabasanshiro_resolution_mode = "480p"\n')
 subprocess.run(['sh','-c',fn+'\nAZ_SAT_FILTER=bilinear; az_sat_filter_opt "$1"','sh',str(f)],check=True)
 assert f.read_text()=='yabasanshiro_polygon_mode = "perspective_correction"\nyabasanshiro_resolution_mode = "480p"\nyabasanshiro_texture_filter = "bilinear"\n'
 before=f.read_bytes()
 subprocess.run(['sh','-c',fn+'\nAZ_SAT_FILTER=; az_sat_filter_opt "$1"','sh',str(f)],check=True)
 assert f.read_bytes()==before
 print('PASS actual launch option mapping retains per-game resolution and polygon mode; absent pref retained')
