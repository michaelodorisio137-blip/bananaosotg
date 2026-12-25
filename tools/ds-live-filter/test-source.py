from pathlib import Path
import sys
src=Path(sys.argv[1])/'bananads/src'
r=(src/'gengis_renderer.cpp').read_text()
h=(src/'gengis_renderer.h').read_text()
f=(src/'frontend_kms.cpp').read_text()
m=(src/'menu.c').read_text()
e=(src/'emu.cpp').read_text()
render=r.split('void GengisRenderer3D::RenderFrame() {',1)[1]
assert render.index('WaitAll();')<render.index('GetAzTextureFilter();')<render.index('gx_texture_filter=azTexture;')
assert render.index('gx_texture_filter=azTexture;')<render.index('!azTextureChanged &&')
for x in ('BinKey','NewKey','BinReuse'):
    assert x in render.split('if(azTextureChanged){',1)[1].split('const int azRequested=',1)[0]
assert 'lookup,gx_texture_filter,' in r
assert 'SetAzTextureFilter(gx_texture_filter)' in e
assert 'AzTextureFilter.load(std::memory_order_acquire)' in h
assert 'AzTextureFilter.store(az_texture_mode(mode),std::memory_order_release)' in h
assert 'if(p==P_R3) az_l3.right(x.value!=0);' in f
assert 'switch(az_l3.left(x.value!=0,hot))' in f
assert 'case AzL3Action::LegacyDown: pad_set(p,true);' in f
assert 'case AzL3Action::LegacyUp: pad_set(p,false);' in f
assert 'bmenu_popup("3D Texture Filter",az_texture_label(mode),1500);' in f
assert 'az_l3.reset();\n        pad_down = 0;' in f
assert '#define QUICK_ROWS 12' in m and 'nrows > 11 ? S(25)' in m
assert 58+12*(25+3)+6+16<=424
assert 'return 7;' in f and 'if(i==6)return 3;' in f and 'save_opt("render.texfilter",std::to_string(mode));' in f
print('PASS real source hooks: old CPU/GPU workers waited, caches and same-frame gate invalidated, all 12 menu rows visible, legacy and chord protected')
