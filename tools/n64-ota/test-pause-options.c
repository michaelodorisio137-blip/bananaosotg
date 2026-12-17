#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dlfcn.h>
#include <unistd.h>
#include <assert.h>
#include "pause-options.inc"
static int list_sections(void *u,void(*cb)(void *,const char *))
{cb(u,"Core");cb(u,"Video-GLideN64");cb(u,"Input-SDL-Control1");return 0;}
static int open_section(const char *s,void **out){*out=(void*)s;return 0;}
static int params(void *sec,void *u,void(*cb)(void *,const char *,int))
{
    if(!strcmp(sec,"Video-GLideN64")){
        cb(u,"FXAA",MO_BOOL);cb(u,"bilinearMode",MO_BOOL);
        cb(u,"MultiSampling",MO_INT);cb(u,"Value",MO_FLOAT);
        cb(u,"Keybind",MO_STRING);
    }
    return 0;
}
static int get(void *sec,const char *key,int type,void *out,int n)
{
    (void)sec;(void)key;
    if(type==MO_BOOL||type==MO_INT){assert(n==sizeof(int));*(int*)out=0;}
    if(type==MO_FLOAT){assert(n==sizeof(float));*(float*)out=1.25f;}
    if(type==MO_STRING){assert(n>10);strcpy(out,"axis(0-,0+)");}
    return 0;
}
static const char *help(void *sec,const char *name)
{(void)sec;(void)name;return "Core setting";}
int main(void)
{
    char path[]="/tmp/m64-opts.XXXXXX";
    assert(mkdtemp(path)&&!chdir(path));
    assert(!mo_bind(NULL));
    assert(!mo_enter());
    mo_clear();
    mo_sections=list_sections;mo_open=open_section;mo_params=params;mo_get=get;mo_help=help;
    assert(mo_enter() && mo_ng==3);
    mo_group=1;mo_open_group();
    assert(mo_page==2 && mo_ni==5);
    assert(mo_items[0].editable>=0 && !strcmp(mo_items[0].value,"Off"));
    assert(mo_items[2].editable<0 && !strcmp(mo_items[2].value,"0"));
    assert(!strcmp(mo_items[3].value,"1.25"));
    assert(!strcmp(mo_items[4].value,"axis(0-,0+)"));
    mo_pos=2;mo_toggle();assert(!strcmp(mo_notice,"Core setting"));
    assert(access("pause-settings.conf",F_OK)!=0);
    mo_pos=0;mo_toggle();assert(!strcmp(mo_notice,"SAVED FOR NEXT LAUNCH"));
    FILE *f=fopen("pause-settings.conf","r");assert(f);
    char buf[64];assert(fgets(buf,sizeof buf,f)&&!strcmp(buf,"fxaa=1\n"));
    assert(!fgets(buf,sizeof buf,f));fclose(f);
    mo_clear();
    assert(mo_enter() && mo_queued[2]==1);
    mo_group=1;mo_open_group();mo_pos=0;mo_toggle();assert(mo_queued[2]==0);
    mo_clear();
    assert(!unlink("pause-settings.conf"));
    assert(!chdir("/")&&!rmdir(path));
}
