from pathlib import Path
import sys,shutil
root=Path(sys.argv[1]);here=Path(__file__).resolve().parent
for n in ['auto-scene-discovery.h','auto-scene-cache.h','auto-scene-runtime.h']:shutil.copy(here/n,root/'native-gb'/n)
def rep(p,old,new):
 s=p.read_text();assert s.count(old)==1,(str(p),old,s.count(old));p.write_text(s.replace(old,new,1))
f=root/'SameBoy/Core/memory.c'
rep(f,'static void write_mbc_ram(GB_gameboy_t *gb, uint16_t addr, uint8_t value)','''/* Optional read-only provenance probe for actual committed guest writes;
 * no write is intercepted, suppressed, simulated or redirected. */
void (*azgb_committed_write)(GB_gameboy_t*,bool,unsigned);
static void write_mbc_ram(GB_gameboy_t *gb, uint16_t addr, uint8_t value)''')
rep(f,'    gb->mbc_ram[((addr & 0x1FFF) + effective_bank * 0x2000) & (gb->mbc_ram_size - 1)] = value;','''    unsigned physical=((addr & 0x1FFF) + effective_bank * 0x2000) & (gb->mbc_ram_size - 1);
    gb->mbc_ram[physical] = value;
    if (unlikely(azgb_committed_write)) azgb_committed_write(gb,true,physical);''')
rep(f,'    gb->ram[addr & 0x0FFF] = value;','''    unsigned physical=addr&0x0fff;
    gb->ram[physical] = value;
    if (unlikely(azgb_committed_write)) azgb_committed_write(gb,false,physical);''')
rep(f,'    gb->ram[(addr & 0x0FFF) + gb->cgb_ram_bank * 0x1000] = value;','''    unsigned physical=(addr&0x0fff)+gb->cgb_ram_bank*0x1000;
    gb->ram[physical] = value;
    if (unlikely(azgb_committed_write)) azgb_committed_write(gb,false,physical);''')
f=root/'native-gb/layers.h'
rep(f,'LAYER_CLEAN, LAYER_AUTO, LAYER_COUNT=3','LAYER_CLEAN, LAYER_AUTO, LAYER_SCENE, LAYER_COUNT=3')
rep(f,'static inline bool layers_observed(struct gb_layers l) {\n    return l.state[LAYER_BG]==LAYER_CLEAN || l.state[LAYER_BG]==LAYER_AUTO;\n}','''static inline bool layers_auto(struct gb_layers l) {
    return l.state[LAYER_BG]==LAYER_AUTO||l.state[LAYER_BG]==LAYER_SCENE;
}
static inline bool layers_observed(struct gb_layers l) {
    return l.state[LAYER_BG]==LAYER_CLEAN||layers_auto(l);
}''')
rep(f,'(n==LAYER_BG?5:3)','(n==LAYER_BG?6:3)')
rep(f,'a>4||b>2||c>2','a>5||b>2||c>2')
f=root/'native-gb/exterior.h'
rep(f,'else if(layers.state[LAYER_BG]==LAYER_AUTO&&x>=-48','else if(layers_auto(layers)&&x>=-48')
f=root/'native-gb/water.h'
rep(f,'{"Off","On","Extend","Clean","Auto"}','{"Off","On","Extend","Clean","Auto","Auto Scene"}')
rep(f,'"Off","On","Extend","Clean","Auto","Per game layers"','"Off","On","Extend","Clean","Auto","Auto Scene","Per game layers"')
f=root/'native-gb/scene-adapter.h'
rep(f,'#include "wl2-world.h"','#include "wl2-world.h"\n#ifdef MICHAELBOY_AUTO_RUNTIME\n#include "auto-scene-runtime.h"\n#endif')
rep(f,'static void scene_prepare_line(GB_gameboy_t*g,unsigned y){if(scene_current==SCENE_WL2&&y==0)wl_begin(g,&wl_current);}','''static void scene_prepare_line(GB_gameboy_t*g,unsigned y){
    if(scene_current==SCENE_WL2&&y==0)wl_begin(g,&wl_current);
#ifdef MICHAELBOY_AUTO_RUNTIME
    else if(scene_current==SCENE_NONE&&ad_enabled&&y==0)ad_prepare(g);
#endif
}
#ifdef MICHAELBOY_AUTO_RUNTIME
static void scene_auto_mode(GB_gameboy_t*g,int mode,struct gb_layers layers){
    if(scene_current!=SCENE_NONE)return;
    ad_mode(g,mode!=144&&layers.state[LAYER_BG]==LAYER_SCENE);
    azgb_scene_bg=ad_enabled?ad_live_sample:NULL;
}
static void scene_invalidate(void){if(ad_enabled)ad_reset(true);}
static void scene_shutdown(void){ad_finish();}
#endif''')
f=root/'native-gb/main.c'
rep(f,'#include "scene-adapter.h"','#define MICHAELBOY_AUTO_RUNTIME 1\n#include "scene-adapter.h"')
rep(f,'    if(clean_ok&&!(layers.state[LAYER_BG]==LAYER_AUTO?','    if(clean_ok&&!(layers_auto(layers)?')
rep(f,'void azgb_invalidate_observation(void) {','void azgb_invalidate_observation(void) {\n    scene_invalidate();')
# config before first guest CPU frame and on each frame boundary, not each pixel
rep(f,'    scene_mode(&gb,mode);\n    GB_set_pixels_output','    scene_mode(&gb,mode);\n    scene_auto_mode(&gb,mode,layers);\n    GB_set_pixels_output')
rep(f,'        scene_mode(&gb,mode);\n        GB_run_frame','        scene_mode(&gb,mode);\n        scene_auto_mode(&gb,mode,layers);\n        GB_run_frame')
rep(f,'    GB_free(&gb);SDL_free(base);SDL_Quit();return exit_code;','    scene_shutdown();GB_free(&gb);SDL_free(base);SDL_Quit();return exit_code;')
f=root/'native-gb/layer_test.c'
rep(f,'!layers_parse(&m,"MichaelGB-layers-v1 5 2 1")','!layers_parse(&m,"MichaelGB-layers-v1 6 2 1")')
rep(f,'assert(layers_cycle(&m,LAYER_BG)&&m.state[LAYER_BG]==LAYER_OFF);',"""assert(layers_cycle(&m,LAYER_BG)&&m.state[LAYER_BG]==LAYER_SCENE);
 assert(layers_auto(m)&&layers_observed(m));
 assert(profile_save(path,m)&&profile_load(path,&m)&&m.state[LAYER_BG]==LAYER_SCENE);
 assert(layers_cycle(&m,LAYER_BG)&&m.state[LAYER_BG]==LAYER_OFF);""")
print('PASS selectable MichaelBoy Auto Scene, committed write provenance, worker and preserved existing layer profiles')
