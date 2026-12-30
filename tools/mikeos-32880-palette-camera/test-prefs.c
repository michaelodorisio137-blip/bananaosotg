#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <unistd.h>
#include <errno.h>
#include <assert.h>
unsigned azGbaExtendedLayers=31;
int azGbaAffineFilter,fast_forward,control_preset,rewind_enabled,raster_scale;
static bool scene;
void azAutoSceneEnable(bool v){scene=v;}
bool azAutoSceneEnabled(void){return scene;}
static unsigned hidden_layers;
extern unsigned azGbaExtendedLayers;
static const char* prefs_path;
enum { PREF_AFFINE=1, PREF_FF=2, PREF_PRESET=4, PREF_LAYERS=8, PREF_SLOT=16, PREF_EXTEND=32, PREF_REWIND=64, PREF_AUTO_SCENE=128, PREF_SNES_COLORS=256 };
static unsigned prefs_flags;
static unsigned snes_colors=1;
static int slot=1;
static void prefs_load(void){
    /* On unless this ROM explicitly saved Scene Layout off. */
    azAutoSceneEnable(true);
    const char* palette_env=getenv("MIKEOS_SNES_COLORS");
    snes_colors=!palette_env||strcmp(palette_env,"0");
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
        else if(!strcmp(key,"rewind")&&v<=1){rewind_enabled=v;prefs_flags|=PREF_REWIND;}
        else if(!strcmp(key,"auto_scene")&&v<=1){azAutoSceneEnable(v);prefs_flags|=PREF_AUTO_SCENE;}
        else if(!strcmp(key,"snes_colors")&&v<=1){snes_colors=v;prefs_flags|=PREF_SNES_COLORS;}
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
               (!strcmp(k,"affine")||!strcmp(k,"fast_forward")||!strcmp(k,"control_preset")||!strcmp(k,"hidden_layers")||!strcmp(k,"slot")||!strcmp(k,"extend_sprites")||!strcmp(k,"extended_layers")||!strcmp(k,"rewind")||!strcmp(k,"auto_scene")||!strcmp(k,"snes_colors")))continue;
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
    if(flags&PREF_REWIND)ok &= fprintf(f,"rewind = %d\n",rewind_enabled)>=0;
    if(flags&PREF_AUTO_SCENE)ok &= fprintf(f,"auto_scene = %u\n",(unsigned)azAutoSceneEnabled())>=0;
    if(flags&PREF_SNES_COLORS)ok &= fprintf(f,"snes_colors = %u\n",snes_colors)>=0;
    if(fflush(f)||fsync(fd))ok=0;
    if(fclose(f))ok=0;
    if(!ok||rename(tmp,prefs_path)){unlink(tmp);return 0;}
    prefs_flags=flags;
    return 1;
}
int main(void){
 prefs_flags=0; unsetenv("MIKEOS_SNES_COLORS"); unsetenv("T2MGBA_PREFS_FILE"); prefs_load(); assert(snes_colors==1);
 setenv("MIKEOS_SNES_COLORS","0",1); prefs_load(); assert(snes_colors==0);
 char path[]="prefs-XXXXXX"; int fd=mkstemp(path); assert(fd>=0); FILE*f=fdopen(fd,"w"); fputs("unknown = keep\nslot = 3\n",f); fclose(f);
 setenv("T2MGBA_PREFS_FILE",path,1); prefs_load(); assert(snes_colors==0&&slot==3);
 snes_colors=1;assert(prefs_save(PREF_SNES_COLORS));
 prefs_flags=0; prefs_load(); assert(snes_colors==1&&slot==3);
 snes_colors=0;assert(prefs_save(PREF_SNES_COLORS));
 prefs_flags=0;setenv("MIKEOS_SNES_COLORS","1",1);prefs_load();assert(snes_colors==0);
 f=fopen(path,"r");char s[1024]={0};assert(fread(s,1,sizeof s-1,f)>0);fclose(f);assert(strstr(s,"unknown = keep")&&strstr(s,"snes_colors = 0"));
 unlink(path); puts("per-ROM SNES default, original opt-out, persistence, unrelated settings preserved");}
