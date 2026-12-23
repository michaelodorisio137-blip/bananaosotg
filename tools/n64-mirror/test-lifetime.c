#include <assert.h>
#include <stdio.h>
#include "mirror-lifetime.h"
int main(void){
    assert(rf_first_expired(false,0,1001.)&&!rf_first_expired(true,0,20000.));
    assert(rf_source_expired(false,3001,2000)&&!rf_source_expired(true,30001,2000));
    struct rf_ui u={0};
    rf_ready_hud_idle(&u,true,false,20100);assert(u.view==RF_CONTROLS);
    rf_ready_hud_idle(&u,true,true,25099);assert(u.view==RF_CONTROLS);
    rf_ready_hud_idle(&u,true,true,25100);assert(u.view==RF_WATER);
    bool ripple;
    assert(rf_ui_event(&u,RF_DOWN,26000,10,10,&ripple)&&ripple);
    assert(rf_ui_event(&u,RF_UP,26040,10,10,&ripple));
    assert(rf_ui_event(&u,RF_DOWN,26100,10,10,&ripple)&&u.view==RF_CONTROLS);
    assert(rf_ui_event(&u,RF_UP,26140,10,10,&ripple));
    rf_ready_hud_idle(&u,true,true,31099);assert(u.view==RF_CONTROLS);
    rf_ready_hud_idle(&u,true,true,31100); /* release swallowed, clock is revealing tap, not click-through */
    assert(u.view==RF_WATER);
    puts("PASS N64 delayed startup/context gaps never terminate owner; 5s real-frame timeout and double tap intact; non-N64 unchanged");
}
