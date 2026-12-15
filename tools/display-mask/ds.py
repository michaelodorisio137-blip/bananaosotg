#!/usr/bin/env python3
from pathlib import Path
import shutil,sys
root=Path(sys.argv[1])/"bananads/src"
shutil.copyfile(Path(__file__).with_name("az-display-mask.h"),root/"az-display-mask.h")
def rep(file,a,b):
    p=root/file
    s=p.read_text()
    assert s.count(a)==1,(file,a,s.count(a))
    p.write_text(s.replace(a,b,1))

# Blend in the existing cached row staging before the one write to scanout.
rep("emu.cpp",'#include "emu.h"','#include "emu.h"\n#include "az-display-mask.h"')
rep("emu.cpp","    const bool staged=dest && stageRows;","    const auto az_display=azmask::active();\n    const bool staged=dest && (stageRows || az_display!=azmask::Clean);")
rep("emu.cpp","        if(staged) {\n            memcpy(target,rowA,sizeof(rowA));",'''        if(az_display!=azmask::Clean) {
            azmask::row(a,y*2,az_display);
            azmask::row(b,y*2+1,az_display);
        }
        if(staged) {
            memcpy(target,rowA,sizeof(rowA));''')
rep("frontend_kms.cpp",'#include "cheats.h"','#include "cheats.h"\n#include "az-display-mask.h"')
rep("frontend_kms.cpp","    void show_menu(int panel, int k) { commit_now(panel, 0, &mbuf[panel][k], nullptr); }",'''    void show_menu(int panel, int k) {
        auto& b=mbuf[panel][k];
        azmask::canvas(b.map,b.pitch,b.w,b.h,azmask::active());
        commit_now(panel, 0, &b, nullptr);
    }''')
# The former per-emulator selector doesn't control the system-owned style.
rep("frontend_kms.cpp",'"Shader", "3D effects", "FPS counter", "Fast-forward", "Polygon AA (restart)", "3D Renderer"',
    '"Display style (System Settings)", "3D effects", "FPS counter", "Fast-forward", "Polygon AA (restart)", "3D Renderer"')
rep("frontend_kms.cpp",'i == 0 ? (int)g_opts.shaders.size()', 'i == 0 ? 1')
rep("frontend_kms.cpp",'    if (i == 0) return v >= 0 && v < (int)g_opts.shaders.size() ? shader_label(g_opts.shaders[v]) : "?";',
    '''    if (i == 0) {
        const auto m=azmask::active();
        return m==azmask::Grid?"LCD Grid":m==azmask::Scanlines?"Scanlines":"Clean";
    }''')
rep("frontend_kms.cpp",'return i == 0 ? g_opts.shader : g_opts.fps;', 'return i == 0 ? 0 : g_opts.fps;')
p=root/"frontend_kms.cpp"
s=p.read_text()
a='''    MenuHost* h = (MenuHost*)c;
    if (i == 0) {
        if (v < 0 || v >= (int)g_opts.shaders.size()) return;'''
b='''    } else if (i == 2) {
        g_opts.fps'''
assert s.count(a)==1
first=s.index(a)
last=s.index(b,first)
p.write_text(s[:first]+'''    (void)c;
    if (i == 0) return;  // The system setting is the only source of truth.
    if (i == 2) {
        g_opts.fps'''+s[last+len(b):])
