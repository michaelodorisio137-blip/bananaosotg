#!/usr/bin/env python3
from pathlib import Path
import re, subprocess, sys, tempfile
src=Path(sys.argv[1])/"bananads/src"
r=(src/"gengis_renderer.cpp").read_text()
f=(src/"frontend_kms.cpp").read_text()
h=(src/"gengis_renderer.h").read_text()
body=re.search(r'static void SetAzTextureFilter.*?(?=    int Scale)',h,re.S).group()
anchor=r.index('void GengisRenderer3D::RenderFrame()')
frame=r[anchor:]
assert frame.index('WaitAll();') < frame.index('const int azTexture=') < frame.index('gx_texture_filter=azTexture;')
assert frame.index('for(auto& key:BinKey)key.clear();') < frame.index('!azTextureChanged &&')
assert 'lookup,gx_texture_filter,' in r
assert '{"l3", BTN_THUMBL, 0, PAD_TEXFILTER}' in f
assert 'if(down){\n                    const int filter=GengisRenderer3D::CycleAzTextureFilter();' in f
assert 'bmenu_popup("3D Texture Filter"' in f
with tempfile.TemporaryDirectory() as d:
    p=Path(d)/'check.cpp'
    p.write_text('#include <atomic>\n#include <cassert>\nstruct Receiver { static inline std::atomic<int> AzTextureFilter{0};\n'+body+'''};
int main(){
    Receiver::SetAzTextureFilter(0);
    assert(Receiver::CycleAzTextureFilter()==1);
    assert(Receiver::CycleAzTextureFilter()==3);
    assert(Receiver::CycleAzTextureFilter()==0);
    Receiver::SetAzTextureFilter(3);
    assert(Receiver::CycleAzTextureFilter()==0);
}
''')
    exe=p.with_suffix('')
    subprocess.run(['c++','-std=c++17','-Wall','-Wextra','-Werror',str(p),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
print('PASS: production atomic cycle, L3 edge and toast, frame handoff and CPU/GPU invalidation anchors')
