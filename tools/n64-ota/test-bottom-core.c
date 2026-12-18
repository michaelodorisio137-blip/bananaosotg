/* Same ABI and SONAME used by the shipping Mupen binary. */
#include <SDL.h>
#include <assert.h>
static int state=2;
static volatile unsigned pumps;
void fake_core_pump(void){SDL_PumpEvents();pumps++;}
int fake_core_state(void){return state;}
int CoreDoCommand(int cmd,int type,void *data)
{
    if(cmd==9){assert(type==1&&data);*(int *)data=state;return 0;}
    if(cmd==7){assert(state==2);state=3;return 0;}
    if(cmd==8){assert(state==3);state=2;return 0;}
    if(cmd==6){assert(state==3);state=1;return 0;}
    return 1;
}
