from pathlib import Path
import shlex,subprocess,tempfile,sys
s=Path(sys.argv[1]).read_text()
start=s.index('    n=30\n    for b in l2 r2 l3 r3; do')
end=s.index('    # Other systems > Buttons > the system > Swap A/B',start)
loop=s[start:end]
settings='''setting() {
 case "$1" in
 ra_btn_l2.*) echo save ;;
 ra_btn_r2.*) echo ff ;;
 ra_btn_l3.*) echo menu ;;
 ra_btn_r3.*) echo screenshot ;;
 esac
}
'''
with tempfile.TemporaryDirectory() as tmp:
 d=Path(tmp)
 for system,core,mode in [('n64','mupen64plus_next_libretro.so','n64'),('psx','pcsx_rearmed_libretro.so','psx'),('saturn','yabasanshiro_libretro.so','saturn'),('n64','mikeos_mupen_dd_libretro.so','original'),('psx','swanstation_libretro.so','original'),('saturn','mednafen_saturn_libretro.so','original'),('nes','fceumm_libretro.so','original')]:
  rbf=d/'rbf';cfg=d/'cfg'
  for p in (rbf,cfg):p.unlink(missing_ok=True)
  setup=f'BANANA_SYSTEM={system}; CORE=/usr/lib/libretro/{core}; RBF={shlex.quote(str(rbf))}; RBCFG={shlex.quote(str(cfg))}\n'
  subprocess.run(['sh','-ec',setup+settings+loop],check=True)
  lines=rbf.read_text().splitlines();binds=cfg.read_text().splitlines()
  assert 'l2 SAVE_STATE' in lines and 'r2 FAST_FORWARD' in lines and 'r3 SCREENSHOT' in lines
  assert 'input_player1_l2_btn = "30"' in binds and 'input_player1_r2_btn = "31"' in binds
  assert ('input_player1_r3_btn = "nul"' in binds)==(mode=='n64')
  assert ('input_player1_r3_btn = "33"' in binds)==(mode!='n64')
  assert ('l3 MENU_TOGGLE' in lines)==(mode=='original')
  assert ('input_player1_l3_btn = "32"' in binds)==(mode=='original')
  assert ('input_player1_l3_btn = "nul"' in binds)==(mode=='n64')
print('PASS merged shared button routes: exact named cores own L3; alternate cores and L2/R2/R3 daemon actions preserved')
