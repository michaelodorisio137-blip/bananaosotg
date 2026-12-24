#include <assert.h>
#include "mirror-lifetime.h"
int main(void){
 struct rf_ui u={0}; bool ripple;
 for(int n64=0;n64<2;n64++){
  rf_ui_begin(&u,100); assert(u.view==RF_WATER);
  rf_ready_hud_idle(&u,n64,false,200); assert(u.view==RF_WATER);
  rf_ready_hud_idle(&u,n64,true,5000); assert(u.view==RF_WATER);
  assert(rf_ui_event(&u,RF_DOWN,5100,10,10,&ripple)&&ripple);
  assert(rf_ui_event(&u,RF_UP,5110,10,10,&ripple));
  assert(rf_ui_event(&u,RF_DOWN,5200,10,10,&ripple)&&u.view==RF_CONTROLS);
  assert(rf_ui_event(&u,RF_UP,5210,10,10,&ripple));
  rf_ready_hud_idle(&u,n64,true,10199);assert(u.view==RF_CONTROLS);
  rf_ready_hud_idle(&u,n64,true,10200);assert(u.view==RF_WATER);
  assert(!rf_ui_idle(&u,10201,false)&&u.view==RF_CONTROLS);
 }
}
