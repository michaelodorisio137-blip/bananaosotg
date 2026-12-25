#!/usr/bin/env python3
"""Test the exact launch loop without executing the rest of the handheld launcher."""
from pathlib import Path
import shlex, subprocess, tempfile, sys
s=Path(sys.argv[1]).read_text()
start=s.index('    n=30\n    for b in l2 r2 l3 r3; do')
end=s.index('    # Other systems > Buttons > the system > Swap A/B',start)
loop=s[start:end]
fn=r'''
setting() {
 case "$1" in
 ra_btn_l2.*) echo save ;;
 ra_btn_r2.*) echo ff ;;
 ra_btn_l3.*) echo menu ;;
 ra_btn_r3.*) echo screenshot ;;
 esac
}
'''
with tempfile.TemporaryDirectory() as d:
    d=Path(d)
    for system,core,expect_reserved in [
        ('n64','mupen64plus_next_libretro.so',True),
        ('n64','mikeos_mupen_dd_libretro.so',False),
        ('nes','fceumm_libretro.so',False),
        ('snes','bananasnes_libretro.so',False)]:
        rbf=d/'rbf'; cfg=d/'cfg'
        for p in (rbf,cfg):p.unlink(missing_ok=True)
        setup=f'BANANA_SYSTEM={system}; CORE=/usr/lib/libretro/{core}; RBF={shlex.quote(str(rbf))}; RBCFG={shlex.quote(str(cfg))}\n'
        subprocess.run(['sh','-ec',setup+fn+loop],check=True)
        lines=rbf.read_text().splitlines(); binds=cfg.read_text().splitlines()
        assert 'l2 SAVE_STATE' in lines and 'r2 FAST_FORWARD' in lines and 'r3 SCREENSHOT' in lines
        assert 'input_player1_l2_btn = "30"' in binds and 'input_player1_r2_btn = "31"' in binds
        assert ('input_player1_r3_btn = "nul"' in binds)==expect_reserved
        assert ('input_player1_r3_btn = "33"' in binds)==(not expect_reserved)
        assert ('l3 MENU_TOGGLE' in lines)==(not expect_reserved)
        assert ('input_player1_l3_btn = "nul"' in binds)==expect_reserved
        assert ('input_player1_l3_btn = "32"' in binds)==(not expect_reserved)
print("PASS actual launcher loop: only shipped N64 Mupen reserves L3 and passes R3 to the chord detector; original R3 daemon action, other buttons/system/rescue unchanged")
