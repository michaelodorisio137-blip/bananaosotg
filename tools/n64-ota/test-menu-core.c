/* Run the production action dispatcher with real pause/stop ABI semantics
 * mocked. No display, driver or emulation thread is assumed on the host. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <dlfcn.h>
#include <assert.h>
static unsigned redraws;
static void rect(unsigned x,unsigned y,unsigned w,unsigned h,uint32_t c)
{ (void)x;(void)y;(void)w;(void)h;(void)c;redraws++; }
static void label(unsigned x,unsigned y,const char *s,unsigned z,uint32_t c)
{ (void)x;(void)y;(void)s;(void)z;(void)c; }
static void draw_card(void) {}
static void card_mask(void) {}
#define N64_PAUSE_HOST_TEST
#include "pause-menu-input.inc"

static int mock_state, pause_ok, resume_ok, stop_ok;
static int mock_core(int cmd,int sum,void *out)
{
    switch(cmd) {
    case MENU_QUERY:
        assert(sum==MENU_STATE && out);
        *(int *)out=mock_state;return 0;
    case MENU_PAUSE:
        if(!pause_ok)return 10;
        assert(mock_state==MENU_RUNNING);mock_state=MENU_PAUSED;return 0;
    case MENU_RESUME:
        if(!resume_ok)return 10;
        assert(mock_state==MENU_PAUSED);mock_state=MENU_RUNNING;return 0;
    case MENU_STOP:
        if(!stop_ok)return 10;
        assert(mock_state==MENU_PAUSED);mock_state=1;return 0;
    }
    assert(0);return 1;
}
int main(void)
{
    unsetenv("AZEEZ_N64_PAUSE_MENU"); assert(!menu_flag());
    setenv("AZEEZ_N64_PAUSE_MENU","1",1);assert(menu_flag());
    menu_core=mock_core;mock_state=MENU_RUNNING;
    menu_perform(QM_OPEN); assert(!qmenu.open && !redraws);
    pause_ok=1;
    menu_perform(QM_OPEN); assert(qmenu.open && !qmenu.selected && redraws>0);
    assert(mock_state==MENU_PAUSED);
    unsigned drawn=redraws;
    menu_perform(QM_RESUME); assert(qmenu.open && redraws==drawn);
    resume_ok=1;
    menu_perform(QM_RESUME); assert(!qmenu.open && mock_state==MENU_RUNNING);
    menu_perform(QM_OPEN); assert(qmenu.open && mock_state==MENU_PAUSED);
    menu_perform(QM_QUIT); assert(qmenu.open && mock_state==MENU_PAUSED);
    stop_ok=1;
    menu_perform(QM_QUIT); assert(!qmenu.open && mock_state==1);
}
