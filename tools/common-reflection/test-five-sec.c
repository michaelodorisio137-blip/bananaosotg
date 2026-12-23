#include "ui-lifecycle.h"
#include <assert.h>
#include <stdio.h>
int main(void){
 struct rf_ui ui={.view=RF_CONTROLS,.activity_ms=100};
 bool r=false;
 assert(!rf_ui_idle(&ui,5099,true));
 assert(rf_ui_idle(&ui,5100,true)&&ui.view==RF_WATER);
 assert(rf_ui_event(&ui,RF_DOWN,5200,50,60,&r)&&r);
 assert(rf_ui_event(&ui,RF_UP,5210,50,60,&r));
 assert(rf_ui_event(&ui,RF_DOWN,5400,50,60,&r)&&ui.view==RF_CONTROLS&&ui.swallow);
 assert(rf_ui_event(&ui,RF_UP,5410,50,60,&r)&&!ui.swallow);
 assert(!rf_ui_idle(&ui,10399,true));
 assert(!rf_ui_event(&ui,RF_DOWN,10400,60,60,&r));
 assert(!rf_ui_idle(&ui,20400,true));
 assert(!rf_ui_event(&ui,RF_UP,20401,60,60,&r));
 assert(!rf_ui_idle(&ui,25400,true));
 assert(rf_ui_idle(&ui,25401,true)&&ui.view==RF_WATER);
 assert(!rf_ui_idle(&ui,99999,false)&&ui.view==RF_CONTROLS);
 puts("PASS 4999/5000 ms, double tap, held/dismissal touch reset, click-through protection, static fallback");
}
