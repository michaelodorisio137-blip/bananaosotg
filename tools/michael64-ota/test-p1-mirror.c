#include <SDL.h>
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
typedef union {unsigned Value;struct {unsigned short bits;signed char X_AXIS,Y_AXIS;};} BUTTONS;
static struct {SDL_Joystick *joystick;} controller[4];
static unsigned short button_bits[]={1,2,4,8,16,32,64,128,256,512,1024,2048,4096,8192};
#include "rgds-p1-mirror.inc"
int main(void){
    assert(SDL_Init(SDL_INIT_EVENTS)==0);
    setenv("AZEEZ_N64_EXTERNAL_P1","1",1);
    mirror_init();
    assert(mirror_enabled);
    int i=SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER,6,15,0);
    assert(i>=0);
    SDL_Joystick *j=SDL_JoystickOpen(i);
    assert(j);
    assert(SDL_JoystickSetVirtualButton(j,SDL_CONTROLLER_BUTTON_A,1)==0);
    assert(SDL_JoystickSetVirtualAxis(j,SDL_CONTROLLER_AXIS_LEFTY,-32768)==0);
    SDL_JoystickUpdate();
    BUTTONS keys={.Value=64};keys.X_AXIS=40;
    mirror_get(&keys);
    assert(keys.bits==(64|128) && keys.X_AXIS==0 && keys.Y_AXIS==80);
    keys.Value=64;keys.X_AXIS=80;
    mirror_get(&keys);
    assert(keys.bits==(64|128) && keys.X_AXIS==80 && keys.Y_AXIS==0);
    assert(SDL_JoystickSetVirtualButton(j,SDL_CONTROLLER_BUTTON_A,0)==0);
    assert(SDL_JoystickSetVirtualButton(j,SDL_CONTROLLER_BUTTON_X,1)==0);
    assert(SDL_JoystickSetVirtualButton(j,SDL_CONTROLLER_BUTTON_Y,1)==0);
    assert(SDL_JoystickSetVirtualAxis(j,SDL_CONTROLLER_AXIS_RIGHTX,32767)==0);
    assert(SDL_JoystickSetVirtualAxis(j,SDL_CONTROLLER_AXIS_RIGHTY,-32768)==0);
    SDL_JoystickUpdate();
    keys.Value=0;mirror_get(&keys);
    assert((keys.bits & (64|32|256|2048))==(64|32|256|2048));
    assert(SDL_JoystickSetVirtualButton(j,SDL_CONTROLLER_BUTTON_Y,0)==0);
    assert(SDL_JoystickSetVirtualAxis(j,SDL_CONTROLLER_AXIS_TRIGGERRIGHT,32767)==0);
    SDL_JoystickUpdate();keys.Value=0;mirror_get(&keys);
    assert(keys.bits & 32);
    SDL_JoystickClose(j);assert(SDL_JoystickDetachVirtual(i)==0);
    keys.Value=64;mirror_get(&keys);
    assert(keys.Value==64);
    mirror_quit();SDL_Quit();
    puts("PASS: virtual external SDL gamepad merges buttons/whole analog vector and detaches cleanly");
}

