#define _GNU_SOURCE
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dlfcn.h>
static void rect(unsigned x,unsigned y,unsigned w,unsigned h,uint32_t c)
{ (void)x;(void)y;(void)w;(void)h;(void)c; }
static void label(unsigned x,unsigned y,const char *s,unsigned z,uint32_t c)
{ (void)x;(void)y;(void)s;(void)z;(void)c; }
static void draw_card(void) {}
static void card_mask(void) {}
#define N64_PAUSE_HOST_TEST
#include "pause-menu-input.inc"
static const char fake[] =
    "crc 11111111-22222222-C:4A\n cn Wrong region\n  80001000 0001\n"
    "crc 11111111-22222222-C:45\n gn Fixture\n"
    " cn Fixed code\n  80001000 0009\n"
    " cn Fixed repeat\n  50000302 0001\n  81001000 0002\n"
    " cn Reject partial boot group\n  80001000 0001\n  F1001000 0001\n"
    " cn Reject variable\n  81002000 ???? 0000:\"Variable\"\n"
    " cn Reject overflow\n  50000302 0001\n  813FFFFC 0002\n"
    " cn Reject odd word\n  81001001 0200\n"
    " cn Reject outside base RAM\n  80400000 0001\n"
    " cn Reject trailing condition\n  D0001000 0001\n"
    " cn Condition\n  D0001000 0001\n  A0001002 0002\n"
    "crc 11111111-33333333-C:45\n cn Wrong revision\n  80001000 0001\n";
static unsigned char header[64] = {
    [0]=0x80,[1]=0x37,[2]=0x12,[3]=0x40,
    [16]=0x11,[17]=0x11,[18]=0x11,[19]=0x11,
    [20]=0x22,[21]=0x22,[22]=0x22,[23]=0x22,[62]=0x45,
};
static unsigned add_calls, enabled_calls;
static int state=MENU_PAUSED, refuse;
static int fixture_core(int cmd,int len,void *data)
{
    if(cmd==3){assert(len==sizeof header);memcpy(data,header,sizeof header);return 0;}
    assert(cmd==MENU_QUERY&&len==MENU_STATE);
    *(int *)data=state;return 0;
}
static const char *fixture_shared(const char *name)
{
    assert(!strcmp(name,"mupencheat.txt"));return "fixture-db.txt";
}
static int fixture_add(const char *name,struct mc_code *code,int n)
{
    assert(!strcmp(name,"MikeOS.m64p.cheat.0"));assert(n==1);
    assert(code[0].address==0x80001000&&code[0].value==9);
    add_calls++;return refuse;
}
static int fixture_enable(const char *name,int on)
{
    assert(!strcmp(name,"MikeOS.m64p.cheat.0"));
    assert(on==(int)(enabled_calls%2));enabled_calls++;return 0;
}
int main(int argc,char **argv)
{
    (void)menu_flag();
    if(argc>1){
        FILE *f=fopen(argv[1],"r");assert(f);
        const unsigned char sm64[64]={[16]=0x63,[17]=0x5a,[18]=0x2b,[19]=0xff,
          [20]=0x8b,[21]=0x02,[22]=0x23,[23]=0x26,[62]=0x45};
        assert(mc_parse(f,sm64));fclose(f);
        printf("Pinned catalog: %u supported SM64 USA entries, %u skipped\n",mc_count,mc_skipped);
        assert(mc_count>0);return 0;
    }
    FILE *f=fopen("fixture-db.txt","w");assert(f);
    assert(fputs(fake,f)>=0&&!fclose(f));
    mc_shared=fixture_shared;mc_add=fixture_add;mc_enable=fixture_enable;menu_core=fixture_core;
    assert(!mc_loaded&&!add_calls);
    qmenu.open=1;qmenu.selected=3;
    assert(menu_navigation(QM_ACCEPT,1)==QM_NONE);
    assert(menu_navigation(QM_ACCEPT,0)==QM_CHEATS);
    menu_perform(QM_CHEATS);
    assert(mc_open&&mc_count==3&&mc_skipped==6);
    assert(!strcmp(mc_entries[0].name,"Fixed code"));
    assert(!strcmp(mc_entries[1].name,"Fixed repeat"));
    assert(!strcmp(mc_entries[2].name,"Condition"));
    assert(!mc_entries[0].enabled&&!add_calls);
    state=MENU_RUNNING;
    mc_toggle();assert(!add_calls);
    state=MENU_PAUSED;refuse=1;
    assert(menu_navigation(QM_ACCEPT,1)==QM_NONE);
    assert(menu_navigation(QM_ACCEPT,0)==QM_REDRAW);
    assert(!mc_entries[0].enabled&&add_calls==1);
    refuse=0;
    assert(menu_navigation(QM_ACCEPT,1)==QM_NONE);
    assert(menu_navigation(QM_ACCEPT,0)==QM_REDRAW);
    assert(mc_entries[0].enabled&&add_calls==2);
    mc_toggle();assert(!mc_entries[0].enabled&&enabled_calls==1);
    mc_toggle();assert(mc_entries[0].enabled&&enabled_calls==2);
    assert(menu_navigation(QM_BACK,1)==QM_NONE);
    assert(menu_navigation(QM_BACK,0)==QM_REDRAW);
    assert(!mc_open&&qmenu.open&&mc_entries[0].enabled);
    menu_perform(QM_CHEATS);
    assert(mc_open&&mc_entries[0].enabled&&mc_count==3);
    unlink("fixture-db.txt");
    return 0;
}
