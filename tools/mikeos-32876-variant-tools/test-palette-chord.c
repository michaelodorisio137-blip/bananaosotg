#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "wario-palette-chord.h"
static void test_chord(void){
    struct wc_chord s={0};unsigned pick,dirs;
    /* Non-Wario pass-through even with all buttons held. */
    dirs=wc_chord_step(&s,false,true,true,WC_RIGHT,&pick);assert(dirs==WC_RIGHT&&pick==WC_PALETTE_COUNT);
    dirs=wc_chord_step(&s,false,true,false,0,&pick);assert(dirs==0);
    /* Ordinary movement and direction already held when A+B begins. */
    dirs=wc_chord_step(&s,true,true,false,WC_LEFT,&pick);assert(dirs==WC_LEFT&&pick==WC_PALETTE_COUNT);
    dirs=wc_chord_step(&s,true,true,true,WC_LEFT,&pick);assert(dirs==WC_LEFT&&pick==WC_PALETTE_COUNT);
    /* Select every color exactly once on new direction press. */
    unsigned keys[]={WC_DOWN,WC_RIGHT,WC_LEFT,WC_UP};
    unsigned pal[]={WC_PALETTE_WARIO,WC_PALETTE_MARIO,WC_PALETTE_LUIGI,WC_PALETTE_WALUIGI};
    for(unsigned i=0;i<4;i++){
        wc_chord_step(&s,true,true,true,0,&pick);
        dirs=wc_chord_step(&s,true,true,true,keys[i],&pick);assert(dirs==0&&pick==pal[i]);
        dirs=wc_chord_step(&s,true,true,true,keys[i],&pick);assert(dirs==0&&pick==WC_PALETTE_COUNT);
        /* Release A+B but leave shortcut direction pressed; still consumed. */
        dirs=wc_chord_step(&s,true,true,false,keys[i],&pick);assert(dirs==0&&pick==WC_PALETTE_COUNT);
        /* Other normal direction remains allowed. */
        unsigned other=keys[i]==WC_UP?WC_DOWN:WC_UP;
        dirs=wc_chord_step(&s,true,true,false,keys[i]|other,&pick);assert(dirs==other&&pick==WC_PALETTE_COUNT);
        wc_chord_step(&s,true,true,false,0,&pick);
        dirs=wc_chord_step(&s,true,true,false,keys[i],&pick);assert(dirs==keys[i]&&pick==WC_PALETTE_COUNT);
    }
    /* Simultaneous diagonal new edges are ambiguous; no change. */
    wc_chord_step(&s,true,true,true,0,&pick);
    dirs=wc_chord_step(&s,true,true,true,WC_UP|WC_RIGHT,&pick);assert(dirs==(WC_UP|WC_RIGHT)&&pick==WC_PALETTE_COUNT);
    /* Cheat input page tracks edges without changing palette; exiting held is safe. */
    wc_chord_step(&s,true,false,true,0,&pick);
    wc_chord_step(&s,true,false,true,WC_RIGHT,&pick);assert(pick==WC_PALETTE_COUNT);
    dirs=wc_chord_step(&s,true,true,true,WC_RIGHT,&pick);assert(pick==WC_PALETTE_COUNT&&dirs==WC_RIGHT);
}
static void test_persist(void){
    char dir[]="/tmp/michaelboy-wario-palette-XXXXXX";
    assert(mkdtemp(dir));
    char base[4096],p[4096],q[4096],dest[4096];
    assert(snprintf(base,sizeof base,"%s/WL2.layers",dir)>0);
    assert(wc_palette_path(base,p));assert(wc_palette_load(p)==WC_PALETTE_WARIO);
    assert(snprintf(base,sizeof base,"%s/WL3.layers",dir)>0);assert(wc_palette_path(base,q));
    for(unsigned i=0;i<WC_PALETTE_COUNT;i++){assert(wc_palette_save(p,i));assert(wc_palette_load(p)==i);}
    assert(wc_palette_save(q,WC_PALETTE_LUIGI));
    assert(wc_palette_load(p)==WC_PALETTE_WALUIGI&&wc_palette_load(q)==WC_PALETTE_LUIGI);
    FILE*f=fopen(p,"wb");assert(f);assert(fputs("MichaelBoy-palette-v1 9\n",f)>=0);assert(!fclose(f));
    assert(wc_palette_load(p)==WC_PALETTE_WARIO);
    f=fopen(p,"wb");assert(f);assert(fputs("MichaelBoy-palette-v2 2\n",f)>=0);assert(!fclose(f));
    assert(wc_palette_load(p)==WC_PALETTE_WARIO);
    f=fopen(p,"wb");assert(f);assert(fputs("MichaelBoy-palette-v1 2\nextra",f)>=0);assert(!fclose(f));
    assert(wc_palette_load(p)==WC_PALETTE_WARIO);
    assert(snprintf(dest,sizeof dest,"%s/ordinary-state",dir)>0);
    f=fopen(dest,"wb");assert(f);assert(fputs("Guest data must not change.",f)>=0);assert(!fclose(f));
    assert(!unlink(p)&&!symlink(dest,p));assert(wc_palette_load(p)==WC_PALETTE_WARIO);
    assert(wc_palette_save(p,WC_PALETTE_MARIO));assert(wc_palette_load(p)==WC_PALETTE_MARIO);
    char canary[100];f=fopen(dest,"rb");assert(f);assert(fgets(canary,sizeof canary,f));assert(!fclose(f));
    assert(!strcmp(canary,"Guest data must not change."));
    unlink(dest);unlink(p);unlink(q);rmdir(dir);
}
int main(void){test_chord();test_persist();puts("PASS Wario palette controls, all four directions, input edge/consume timing, cheat shield, versioned settings, corruption and symlink protection.");}
