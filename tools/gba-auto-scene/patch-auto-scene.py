from pathlib import Path
import sys,shutil
root=Path(sys.argv[1]);here=Path(__file__).resolve().parent
shutil.copy(here/'auto-scene.h',root/'auto-scene.h')
def rep(p,old,new):
 s=p.read_text();assert s.count(old)==1,(str(p),old,s.count(old));p.write_text(s.replace(old,new,1))
f=root/'t2mgba.c'
rep(f,'#include "dkc-world.h"','#include "auto-scene.h"\n#include "dkc-world.h"')
rep(f,'    azDkcWorldInit((struct GBA*)c->board);','    azDkcWorldInit((struct GBA*)c->board);\n    azAutoSceneInit((struct GBA*)c->board);')
rep(f,'    azDkcWorldClose();','    azAutoSceneInit(NULL);\n    azDkcWorldClose();')
rep(f,'PREF_REWIND=64 };','PREF_REWIND=64, PREF_AUTO_SCENE=128 };')
rep(f,'        else if(!strcmp(key,"rewind")&&v<=1){rewind_enabled=v;prefs_flags|=PREF_REWIND;}','        else if(!strcmp(key,"rewind")&&v<=1){rewind_enabled=v;prefs_flags|=PREF_REWIND;}\n        else if(!strcmp(key,"auto_scene")&&v<=1){azAutoSceneEnable(v);prefs_flags|=PREF_AUTO_SCENE;}')
rep(f,'||!strcmp(k,"rewind")))continue;','||!strcmp(k,"rewind")||!strcmp(k,"auto_scene")))continue;')
rep(f,'    if(flags&PREF_REWIND)ok &= fprintf(f,"rewind = %d\\n",rewind_enabled)>=0;','    if(flags&PREF_REWIND)ok &= fprintf(f,"rewind = %d\\n",rewind_enabled)>=0;\n    if(flags&PREF_AUTO_SCENE)ok &= fprintf(f,"auto_scene = %u\\n",(unsigned)azAutoSceneEnabled())>=0;')
rep(f,'        label(20,344,2,"On: LCD  Extend: LCD + margin",0xdcecff);','''        tile(428,242,196,48,azAutoSceneEnabled()?"Auto Scene On":"Auto Scene Off",azAutoSceneEnabled());
        label(433,297,2,"Auto Scene",0xdcecff);
        label(433,322,2,"Detect world",0xdcecff);
        label(20,344,2,"On: LCD  Extend: LCD + margin",0xdcecff);''')
rep(f,'    if(panel_tab==3){\n        if(x>=16&&x<624&&y>=380&&y<428){','''    if(panel_tab==3){
        if(x>=428&&x<624&&y>=242&&y<290){
            azAutoSceneEnable(!azAutoSceneEnabled());
            status(!prefs_save(PREF_AUTO_SCENE)?"AUTO SCENE CHANGED - NOT SAVED":azAutoSceneEnabled()?"AUTO SCENE DETECTION ON":"AUTO SCENE DETECTION OFF");
            panel_dirty=1;return;
        }
        if(x>=16&&x<624&&y>=380&&y<428){''')
rep(f,'    int ok=write?mCoreSaveStateNamed(c,vf,flags):mCoreLoadStateNamed(c,vf,flags);','    int ok=write?mCoreSaveStateNamed(c,vf,flags):mCoreLoadStateNamed(c,vf,flags);\n    if(ok&&!write)asReset();')
rep(f,'        return c->loadState(c,rewind_mem+rewind_stride*rewind_next);','        int ok=c->loadState(c,rewind_mem+rewind_stride*rewind_next);if(ok)asReset();return ok;')
f=root/'dkc-world.h';s=f.read_text()
for a,b in [('azDkcWorldPrepare','azKnownDkcPrepare'),('azDkcWorldActive','azKnownDkcActive'),('azDkcWorldIndex','azKnownDkcIndex'),('azDkcWorldImage','azKnownDkcImage')]:s=s.replace(a,b)
assert s.endswith('#endif\n');s=s[:-7]+'''/* Known verified DKC adapter remains independent. Auto Scene discovers
 * compatible live data without a ROM ID; both use the same existing
 * exterior source, palette, masks, priority and compositor. */
bool azDkcWorldPrepare(void){if(azKnownDkcPrepare()){asReset();return true;}return azAutoScenePrepare();}
bool azDkcWorldActive(void){return azKnownDkcActive()||azAutoSceneActive();}
int azDkcWorldIndex(int x,int y){return azKnownDkcActive()?azKnownDkcIndex(x,y):azAutoSceneIndex(x,y);}
const uint8_t* azDkcWorldImage(void){return azKnownDkcActive()?azKnownDkcImage():azAutoSceneImage();}
#endif
''';f.write_text(s)
for name in ['video-software.c','gl.c']:
 f=root/'src/gba/renderers'/name
 rep(f,'extern bool azDkcWorldSideObj(int,int,int,int,int,int);','extern bool azDkcWorldSideObj(int,int,int,int,int,int);\nextern bool azAutoSceneSideObj(unsigned,uint16_t,uint16_t,uint16_t);')
 rep(f,'        bool genuineSide=azDkcWorldSideObj(affine,GBAObjAttributesCGetPriority(o.c),sx,sy,bw,bh);','        bool genuineSide=azDkcWorldSideObj(affine,GBAObjAttributesCGetPriority(o.c),sx,sy,bw,bh)||\n            (offsetX==0&&offsetY==0&&azAutoSceneSideObj((unsigned)i,o.a,o.b,o.c));')
print('PASS Auto Scene UI/prefs, generic guarded world and side-object provider')
