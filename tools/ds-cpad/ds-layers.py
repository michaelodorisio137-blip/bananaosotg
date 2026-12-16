#!/usr/bin/env python3
from pathlib import Path
import sys
root=Path(sys.argv[1])/'bananads'
def edit(path,fn):
 p=root/path;p.write_text(fn(p.read_text()))
def r(s,a,b,n=1):
 assert s.count(a)==n,(a,s.count(a),n)
 return s.replace(a,b)
edit('src/menu.h',lambda s:r(s,'    void (*cheat_set)(void* ctx, int i, int on);','    void (*cheat_set)(void* ctx, int i, int on);\n    int (*layer_get)(int i);\n    void (*layer_set)(int i, int on);'))
def menu(s):
 s=s.replace('H.cheat_count(H.ctx)','page_count()').replace('H.cheat_get(H.ctx, ','page_get(').replace('H.cheat_set(H.ctx, ','page_set(').replace('H.cheat_name(H.ctx, ','page_name(')
 a='static int sel_cheat, top_cheat;'
 s=r(s,a,a+'''
static int layer_page;
static int page_count(void) { return layer_page ? 10 : H.cheat_count(H.ctx); }
static int page_get(int i) { return layer_page ? H.layer_get(i) : H.cheat_get(H.ctx,i); }
static void page_set(int i,int on) { if (layer_page) H.layer_set(i,on); else H.cheat_set(H.ctx,i,on); }
static const char* page_name(int i) {
    static const char* names[]={"Engine A: BG0 / 3D","Engine A: BG1","Engine A: BG2","Engine A: BG3","Engine A: OBJ",
                               "Engine B: BG0","Engine B: BG1","Engine B: BG2","Engine B: BG3","Engine B: OBJ"};
    return layer_page ? names[i] : H.cheat_name(H.ctx,i);
}
''')
 s=r(s,'ROW_MIC, ROW_CHEAT, ROW_OPT','ROW_MIC, ROW_CHEAT, ROW_LAYER, ROW_OPT')
 s=r(s,'static int rows[8], nrows;','static int rows[9], nrows;')
 s=r(s,'nrows < 8;','nrows < 9;')
 s=r(s,'R_ROW[8], R_BAR[8]','R_ROW[9], R_BAR[9]')
 s=r(s,'rh = nrows > 6 ?','rh = nrows > 8 ? S(34) : nrows > 6 ?')
 s=r(s,'gap = nrows > 6 ?','gap = nrows > 8 ? S(4) : nrows > 6 ?')
 s=r(s,'    if (H.cheat_count) rows[nrows++] = ROW_CHEAT;','    if (H.cheat_count) rows[nrows++] = ROW_CHEAT;\n    if (H.layer_get && H.layer_set) rows[nrows++] = ROW_LAYER;')
 s=r(s,'id == ROW_CHEAT ? "Cheats" :','id == ROW_CHEAT ? "Cheats" : id == ROW_LAYER ? "Layers" :')
 s=r(s,'else if (id == ROW_CHEAT) {','else if (id == ROW_LAYER) { snprintf(v, sizeof v, "%s", "A / B"); lang_keep(v); }\n            else if (id == ROW_CHEAT) {')
 s=r(s,'case ROW_CHEAT: help =','case ROW_LAYER: help = "Show or hide renderer layers; visible on resume"; break;\n        case ROW_CHEAT: help =')
 s=r(s,'draw_header(c, "Cheats", sub, 1);','draw_header(c, layer_page ? "Layers" : "Cheats", sub, 1);')
 s=r(s,'rows[sel_set] == ROW_CHEAT ? "Open"','rows[sel_set] == ROW_CHEAT || rows[sel_set] == ROW_LAYER ? "Open"')
 s=r(s,'else if (rows[sel_set] == ROW_CHEAT) { scr = SC_CHEAT;','else if (rows[sel_set] == ROW_CHEAT || rows[sel_set] == ROW_LAYER) { layer_page = rows[sel_set] == ROW_LAYER; scr = SC_CHEAT;')
 s=r(s,'case SC_MIC: case SC_CHEAT: scr = SC_SET;','case SC_MIC: case SC_CHEAT: layer_page = 0; scr = SC_SET;')
 s=r(s,'else if (id == ROW_CHEAT) activate();','else if (id == ROW_CHEAT || id == ROW_LAYER) activate();')
 return r(s,'int bmenu_run(int start) {','int bmenu_run(int start) {\n    layer_page = 0;')
edit('src/menu.c',menu)
def mask(s):
 s='#include <atomic>\n'+s
 s=r(s,'    LayerEnable = g.LayerEnable;', '    LayerEnable = g.LayerEnable & ~AzHiddenLayers(g.Num);')
 return r(s,'void Banana2DRegs::From(const melonDS::GPU2D& g)', '''static std::atomic<unsigned> AzLayerHidden[2]{};
extern "C" unsigned AzHiddenLayers(unsigned engine) { return AzLayerHidden[engine & 1].load(std::memory_order_relaxed); }
extern "C" void AzLayerSet(int i,int on) {
    if((unsigned)i>=10) return;
    const unsigned bit=1u<<(i%5);
    if(on) AzLayerHidden[i/5].fetch_and(~bit,std::memory_order_relaxed);
    else AzLayerHidden[i/5].fetch_or(bit,std::memory_order_relaxed);
}
extern "C" int AzLayerGet(int i) { return (unsigned)i<10 && !(AzHiddenLayers(i/5)&(1u<<(i%5))); }
void Banana2DRegs::From(const melonDS::GPU2D& g)''')
edit('gpu2d/GPU2D_Banana.cpp',mask)
edit('src/frontend_kms.cpp',lambda s:'''#ifdef BANANADS_2D
extern "C" int AzLayerGet(int);
extern "C" void AzLayerSet(int,int);
#endif
'''+r(s,'        h.cheat_set = mh_cheat_set;', '''        h.cheat_set = mh_cheat_set;
#ifdef BANANADS_2D
        h.layer_get=AzLayerGet; h.layer_set=AzLayerSet;
#endif'''))
def expanded(s):
 s='''#ifdef BANANADS_2D
extern "C" unsigned AzHiddenLayers(unsigned);
#endif
'''+s
 return r(s,'const unsigned dc=bg.DispCnt, mode=dc&7;', '''unsigned dc=bg.DispCnt;
#ifdef BANANADS_2D
    dc &= ~(AzHiddenLayers(bg.Num)<<8);
#endif
    const unsigned mode=dc&7;''')
edit('src/emu.cpp',expanded)
def capture(s):
 s='extern "C" unsigned AzHiddenLayers(unsigned);\n'+s
 return r(s,'if(!(dc&(0x100u<<i)) || (bc&3)!=(unsigned)pr) continue;', 'if((AzHiddenLayers(bg.Num)&(1u<<i)) || !(dc&(0x100u<<i)) || (bc&3)!=(unsigned)pr) continue;')
edit('gpu2d/GPU_Banana.cpp',capture)
