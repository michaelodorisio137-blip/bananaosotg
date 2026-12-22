#!/usr/bin/env python3
from pathlib import Path
import sys

kind, path = sys.argv[1:]
root = Path(path)

def rep(s, old, new):
    if s.count(old) != 1:
        raise SystemExit(f'layers anchor ({s.count(old)}): {old[:110]}')
    return s.replace(old, new, 1)

if kind == 'render':
    p = root/'src/gba/renderers/gl.c'
    before, sentinel, draw = p.read_text().partition('void _drawScanlines(struct GBAVideoGLRenderer* glRenderer, int y) {')
    assert sentinel
    for i in range(4):
        a = f'if (glRenderer->bg[{i}].enabledAtY <= y'
        draw = rep(draw, a, f'if (!glRenderer->d.disableBG[{i}] && glRenderer->bg[{i}].enabledAtY <= y')
    p.write_text(before + sentinel + draw)
    p = root/'src/gba/renderers/video-software.c'
    s = p.read_text()
    a = '\tazSoftwareExterior(softwareRenderer,y);'
    s = rep(s, a, '''    if (azSwEnabled && y == 0) {
        static unsigned oldMask;
        unsigned mask = softwareRenderer->d.disableOBJ ? 16u : 0u;
        for (unsigned i = 0; i < 4; ++i)
            if (softwareRenderer->d.disableBG[i]) mask |= 1u << i;
        if (mask != oldMask) {
            memset(softwareRenderer->scanlineDirty, 0xFF, sizeof softwareRenderer->scanlineDirty);
            oldMask = mask;
        }
    }
''' + a)
    p.write_text(s)
    sys.exit(0)

assert kind == 'frontend'
p = root/'tools/t2mgba.c'
s = p.read_text()
s = rep(s, '#include <ctype.h>', '#include <ctype.h>\n#include <errno.h>')
a = 'static const char* const control_names[]='
s = rep(s, a, r'''/* UI-only per-ROM preferences. Do not touch the ROM, save RAM, or cheat file. */
static unsigned hidden_layers;
extern unsigned azGbaExtendedLayers;
static const char* prefs_path;
enum { PREF_AFFINE=1, PREF_FF=2, PREF_PRESET=4, PREF_LAYERS=8, PREF_SLOT=16, PREF_EXTEND=32 };
static unsigned prefs_flags;
static int slot=1;
static void prefs_load(void){
    prefs_path=getenv("T2MGBA_PREFS_FILE");
    if(!prefs_path || !*prefs_path)return;
    FILE* f=fopen(prefs_path,"r");
    if(!f)return;
    char line[96], key[32], junk;
    unsigned v;
    int legacy_obj=-1;
    while(fgets(line,sizeof line,f)){
        if(!strchr(line,'\n') && !feof(f)){
            int ch;while((ch=fgetc(f))!='\n'&&ch!=EOF){}
            continue;
        }
        if(sscanf(line," %31[a-z_] = %u %c",key,&v,&junk)!=2)continue;
        if(!strcmp(key,"affine")&&v<=1){azGbaAffineFilter=v;prefs_flags|=PREF_AFFINE;}
        else if(!strcmp(key,"fast_forward")&&v<=1){fast_forward=v;prefs_flags|=PREF_FF;}
        else if(!strcmp(key,"control_preset")&&v<=2){control_preset=v;prefs_flags|=PREF_PRESET;}
        else if(!strcmp(key,"hidden_layers")&&v<=31){hidden_layers=v;prefs_flags|=PREF_LAYERS;}
        else if(!strcmp(key,"slot")&&v>=1&&v<=9){slot=v;prefs_flags|=PREF_SLOT;}
        else if(!strcmp(key,"extended_layers")&&v<=31){azGbaExtendedLayers=v;prefs_flags|=PREF_EXTEND;}
        else if(!strcmp(key,"extend_sprites")&&v<=1)legacy_obj=(int)v;
        else if(!strcmp(key,"resolution")&&(v==240||v==480))raster_scale=v==480?2:1;
    }
    fclose(f);
    if(!(prefs_flags&PREF_EXTEND)&&legacy_obj>=0){
        azGbaExtendedLayers=(azGbaExtendedLayers&15u)|((unsigned)legacy_obj<<4);
        prefs_flags|=PREF_EXTEND;
    }
}
static int prefs_save(unsigned key){
    if(!prefs_path || !*prefs_path)return 0;
    char tmp[4096];
    int n=snprintf(tmp,sizeof tmp,"%s.XXXXXX",prefs_path);
    if(n<0||(size_t)n>=sizeof tmp)return 0;
    int fd=mkstemp(tmp);
    if(fd<0)return 0;
    FILE* f=fdopen(fd,"w");
    if(!f){close(fd);unlink(tmp);return 0;}
    unsigned flags=prefs_flags|key;
    int ok=1;
    FILE* old=fopen(prefs_path,"r");
    if(old){
        char *line=NULL; size_t cap=0; ssize_t len;
        while((len=getline(&line,&cap,old))>=0){
            char k[32], equal;
            if(sscanf(line," %31[a-z_] %c",k,&equal)==2 && equal=='=' &&
               (!strcmp(k,"affine")||!strcmp(k,"fast_forward")||!strcmp(k,"control_preset")||!strcmp(k,"hidden_layers")||!strcmp(k,"slot")||!strcmp(k,"extend_sprites")||!strcmp(k,"extended_layers")))continue;
            if(fwrite(line,1,(size_t)len,f)!=(size_t)len)ok=0;
            if(len>0 && line[len-1]!='\n' && fputc('\n',f)==EOF)ok=0;
        }
        if(ferror(old)||!feof(old))ok=0;
        free(line);
        if(fclose(old))ok=0;
    }else if(errno!=ENOENT)ok=0;
    if(flags&PREF_AFFINE)ok &= fprintf(f,"affine = %d\n",azGbaAffineFilter)>=0;
    if(flags&PREF_FF)ok &= fprintf(f,"fast_forward = %d\n",fast_forward)>=0;
    if(flags&PREF_PRESET)ok &= fprintf(f,"control_preset = %d\n",control_preset)>=0;
    if(flags&PREF_LAYERS)ok &= fprintf(f,"hidden_layers = %u\n",hidden_layers)>=0;
    if(flags&PREF_EXTEND)ok &= fprintf(f,"extended_layers = %u\n",azGbaExtendedLayers)>=0;
    if(flags&PREF_SLOT)ok &= fprintf(f,"slot = %d\n",slot)>=0;
    if(fflush(f)||fsync(fd))ok=0;
    if(fclose(f))ok=0;
    if(!ok||rename(tmp,prefs_path)){unlink(tmp);return 0;}
    prefs_flags=flags;
    return 1;
}
enum { LAYER_ON, LAYER_EXTEND, LAYER_OFF };
static unsigned layer_state(unsigned i){
    const unsigned b=1u<<i;
    return (hidden_layers&b)?LAYER_OFF:(azGbaExtendedLayers&b)?LAYER_EXTEND:LAYER_ON;
}
static void layer_cycle(unsigned i){
    const unsigned b=1u<<i;
    switch(layer_state(i)){
        case LAYER_ON: azGbaExtendedLayers|=b;break;
        case LAYER_EXTEND: hidden_layers|=b;azGbaExtendedLayers&=~b;break;
        case LAYER_OFF: hidden_layers&=~b;azGbaExtendedLayers&=~b;break;
    }
}
static void layers_apply(struct mCore* c){
    static const size_t ids[]={GBA_LAYER_BG0,GBA_LAYER_BG1,GBA_LAYER_BG2,GBA_LAYER_BG3,GBA_LAYER_OBJ};
    for(unsigned i=0;i<sizeof ids/sizeof *ids;++i)c->enableVideoLayer(c,ids[i],!(hidden_layers&(1u<<i)));
}
''' + a)
s = rep(s, 'static int panel_tab=0,slot=1,cheat_page=0;', 'static int panel_tab=0,cheat_page=0;')
a = 'tile(16,48,196,48,"CONTROLS",panel_tab==0);tile(222,48,196,48,"STATES",panel_tab==1);tile(428,48,196,48,"CHEATS",panel_tab==2);'
s = rep(s,a,'''tile(16,48,144,48,"CONTROLS",panel_tab==0);tile(171,48,144,48,"STATES",panel_tab==1);
    tile(325,48,144,48,"CHEATS",panel_tab==2);tile(480,48,144,48,"LAYERS",panel_tab==3);''')
a = '    if(panel_tab==0){\n        tile(16,108,608,58,'
s = rep(s,a,'''    if(panel_tab==3){
        static const char* const names[]={"BACKGROUND 0","BACKGROUND 1","BACKGROUND 2","BACKGROUND 3","SPRITES"};
        static const char* const ids[]={"BG0","BG1","BG2","BG3","OBJ"};
        for(unsigned i=0;i<5;++i){
            int x=16+(i%3)*206,y=116+(i/3)*126;
            const unsigned state=layer_state(i);
            const char* const states[]={"ON","EXTEND","OFF"};
            tile(x,y,196,48,states[state],state!=LAYER_OFF);
            label(x+5,y+55,2,ids[i],0xdcecff);
            label(x+5,y+80,2,names[i],0xdcecff);
        }
        label(20,344,2,"ON: LCD  EXTEND: LCD + MARGIN",0xdcecff);
        tile(16,380,608,48,"SHOW ALL",hidden_layers==0);
    }else if(panel_tab==0){
        tile(16,108,608,58,''')
a = 'if(y<96){panel_tab=x<217?0:x<423?1:2;panel_dirty=1;return;}'
s = rep(s,a,'''if(y<96){
        static const int left[]={16,171,325,480};
        for(int i=0;i<4;++i)if(x>=left[i]&&x<left[i]+144){panel_tab=i;panel_dirty=1;break;}
        return;
    }
    if(panel_tab==3){
        if(x>=16&&x<624&&y>=380&&y<428){
            hidden_layers=0;
        }else{
            unsigned i;
            for(i=0;i<5;++i){
                int bx=16+(i%3)*206,by=116+(i/3)*126;
                if(x>=bx&&x<bx+196&&y>=by&&y<by+48)break;
            }
            if(i==5)return;
            layer_cycle(i);
        }
        layers_apply(c);
        status(prefs_save(PREF_LAYERS|PREF_EXTEND)?"LAYERS SAVED FOR THIS GAME":"LAYERS CHANGED - NOT SAVED");
        return;
    }''')
a = 'status(fast_forward?"FAST FORWARD 2X - AUDIO MUTED":"NORMAL SPEED");'
s = rep(s,a,'status(!prefs_save(PREF_FF)?"SPEED CHANGED - NOT SAVED":fast_forward?"FAST FORWARD 2X - AUDIO MUTED":"NORMAL SPEED");')
a = 'status(control_names[control_preset]);'
s = rep(s,a,'status(prefs_save(PREF_PRESET)?control_names[control_preset]:"PRESET CHANGED - NOT SAVED");')
a = 'status(azGbaAffineFilter?"AFFINE BILINEAR":"AFFINE NEAREST");'
s = rep(s,a,'status(!prefs_save(PREF_AFFINE)?"AFFINE CHANGED - NOT SAVED":azGbaAffineFilter?"AFFINE BILINEAR":"AFFINE NEAREST");')
a = 'azGbaAffineFilter^=1;panel_dirty=1;fprintf(stderr,"Affine filter: %s\\n",azGbaAffineFilter?"bilinear":"nearest");'
s = rep(s,a,'azGbaAffineFilter^=1;status(!prefs_save(PREF_AFFINE)?"AFFINE CHANGED - NOT SAVED":azGbaAffineFilter?"AFFINE BILINEAR":"AFFINE NEAREST");')
s = rep(s,'if(y>=108&&y<274){slot=(y-108)/58*3+(x-16)/206+1;panel_dirty=1;}',
'''if(y>=108&&y<274){
            const int rx=x-16, ry=y-108;
            if(rx%206>=196||ry%58>=50)return;
            slot=ry/58*3+rx/206+1;
            status(prefs_save(PREF_SLOT)?"STATE SLOT SELECTED":"SLOT CHANGED - NOT SAVED");
        }''')
s = rep(s,'    azGbaSetRasterScale(raster_scale);\n','')
a = '    azGbaSoftwareEnable(raster_scale==1,0);'
s = rep(s,a,'    prefs_load();\n    azGbaSetRasterScale(raster_scale);\n'+a)
s = rep(s,'    core=c;azTraceStart();','    layers_apply(c);\n    core=c;azTraceStart();')
s = rep(s, '#include <mgba/internal/gba/gba.h>', '#include <mgba/internal/gba/gba.h>\n#include <mgba/gba/core.h>')
a = 'int main(int argc,char** argv){'
s = rep(s, a, r'''static int layer_prefs_selftest(unsigned expected_hidden,unsigned expected_extended,int save){
    prefs_load();
    if(hidden_layers!=expected_hidden||azGbaExtendedLayers!=expected_extended)return 1;
    for(unsigned i=0;i<5;++i){
        const unsigned b=1u<<i, expected=(expected_hidden&b)?LAYER_OFF:(expected_extended&b)?LAYER_EXTEND:LAYER_ON;
        if(layer_state(i)!=expected)return 1;
    }
    if(save){slot=2;if(!prefs_save(PREF_SLOT))return 1;}
    fprintf(stderr,"PASS: layer preferences hidden=%u extended=%u\n",hidden_layers,azGbaExtendedLayers);
    return 0;
}
static int layers_selftest(void){
    for(unsigned i=0;i<5;++i)if(layer_state(i)!=LAYER_EXTEND){fprintf(stderr,"FAIL: default layer %u is not Extended\n",i);return 1;}
    static unsigned char rom[0x1000]={0xfe,0xff,0xff,0xea}; /* ARM branch to self */
    struct mCore* c=GBACoreCreate();
    if(!c)return 1;
    if(!c->init(c)){free(c);return 1;}
    mCoreInitConfig(c,"t2mgba-layer-test");
    struct mCoreOptions opts={0};opts.skipBios=true;opts.useBios=false;
    mCoreConfigLoadDefaults(&c->config,&opts);
    mCoreConfigSetIntValue(&c->config,"hwaccelVideo",0);
    mCoreConfigSetIntValue(&c->config,"threadedVideo",0);
    mCoreLoadForeignConfig(c,&c->config);
    struct VFile* f=VFileMemChunk(rom,sizeof rom);
    if(!f||!c->loadROM(c,f)){if(f)f->close(f);mCoreConfigDeinit(&c->config);c->deinit(c);return 1;}
    azGbaSoftwareEnable(1,0);
    c->setVideoBuffer(c,software_lcd,240);c->reset(c);
    c->busWrite16(c,0x05000000,0x001f);
    c->busWrite16(c,0x05000002,0x03e0);
    for(unsigned i=0;i<32;i+=2)c->busWrite16(c,0x06000000+i,0x1111);
    c->busWrite16(c,0x06000800,0);
    c->busWrite16(c,0x04000008,0x0100);
    c->busWrite16(c,0x04000000,0x0100);
    for(int i=0;i<3;++i)c->runFrame(c);
    mColor a=software_lcd[60*240],b=azGbaSoftwareScene()[100*320];
    hidden_layers=1; layers_apply(c);c->runFrame(c);
    mColor x=software_lcd[60*240],y=azGbaSoftwareScene()[100*320];
    hidden_layers=0; layers_apply(c);c->runFrame(c);
    int ok=a==b && x==y && a!=x && a==software_lcd[60*240] && b==azGbaSoftwareScene()[100*320];
    /* BG0 cycles from EXTEND to OFF to ON and back, without remapping native pixels. */
    layer_cycle(0);layers_apply(c);c->runFrame(c);
    ok &= layer_state(0)==LAYER_OFF && software_lcd[60*240]==x && azGbaSoftwareScene()[100*320]==y;
    layer_cycle(0);layers_apply(c);c->runFrame(c);
    ok &= layer_state(0)==LAYER_ON && software_lcd[60*240]==a && azGbaSoftwareScene()[100*320]==y;
    layer_cycle(0);layers_apply(c);c->runFrame(c);
    ok &= layer_state(0)==LAYER_EXTEND && software_lcd[60*240]==a && azGbaSoftwareScene()[100*320]==b;
    fprintf(stderr,"BG0 On/Extend/Off native and exterior test: %s\n",ok?"PASS":"FAIL");
    for(unsigned i=0;i<128;++i)c->busWrite16(c,0x07000000+i*8,0x0200);
    c->busWrite16(c,0x07000000,158);
    c->busWrite16(c,0x07000002,508); /* 8x8 sprite starts at x=-4. */
    c->busWrite16(c,0x07000004,0);
    c->busWrite16(c,0x05000202,0x7c00);
    for(unsigned i=0;i<32;i+=2)c->busWrite16(c,0x06010000+i,0x1111);
    c->busWrite16(c,0x04000000,0x1140);
    for(int i=0;i<3;++i)c->runFrame(c);
    static mColor original[240*160];
    memcpy(original,software_lcd,sizeof original);
    const unsigned side=(40+158)*320+38, bottom=(40+161)*320+41;
    const mColor sprite=mColorFrom555(0x7c00);
    ok &= layer_state(4)==LAYER_EXTEND && azGbaSoftwareScene()[side]==sprite && azGbaSoftwareScene()[bottom]==sprite;
    /* Exercise explicit On, then Extend, then Off, without changing the production default. */
    layer_cycle(4);layers_apply(c);c->runFrame(c);
    layer_cycle(4);layers_apply(c);c->runFrame(c);
    ok &= layer_state(4)==LAYER_ON && memcmp(original,software_lcd,sizeof original)==0;
    const mColor oldSide=azGbaSoftwareScene()[side],oldBottom=azGbaSoftwareScene()[bottom];
    layer_cycle(4);layers_apply(c);c->runFrame(c);
    int extended=oldSide!=sprite && oldBottom!=sprite &&
        azGbaSoftwareScene()[side]==sprite && azGbaSoftwareScene()[bottom]==sprite &&
        memcmp(original,software_lcd,sizeof original)==0 &&
        software_lcd[158*240]==sprite;
    layer_cycle(4);layers_apply(c);c->runFrame(c);
    extended &= azGbaSoftwareScene()[side]==oldSide && azGbaSoftwareScene()[bottom]==oldBottom;
    layer_cycle(4);layers_apply(c);c->runFrame(c);
    extended &= azGbaSoftwareScene()[side]==oldSide && azGbaSoftwareScene()[bottom]==oldBottom &&
        memcmp(original,software_lcd,sizeof original)==0;
    fprintf(stderr,"sprite extension test: left and bottom margins, native LCD unchanged, OBJ hide: %s\n",extended?"PASS":"FAIL");
    ok &= extended;
    c->unloadROM(c);mCoreConfigDeinit(&c->config);c->deinit(c);
    return !ok;
}
''' + a + '\n    if(argc==2&&!strcmp(argv[1],"--layers-selftest"))return layers_selftest();\n    if((argc==4||argc==5)&&!strcmp(argv[1],"--layer-prefs-selftest"))return layer_prefs_selftest(atoi(argv[2]),atoi(argv[3]),argc==5);')
p.write_text(s)
p = root/'tools/run-t2mgba'
s = p.read_text()
a = 'profile_dir=/data/banana/rom-profiles/gba'
s = rep(s,a,'''pref_dir=/data/banana/t2mgba-settings
unset T2MGBA_PREFS_FILE
if mkdir -p "$pref_dir"; then
    T2MGBA_PREFS_FILE="$pref_dir/$rom_hash.conf"
    export T2MGBA_PREFS_FILE
fi
''' + a)
p.write_text(s)
