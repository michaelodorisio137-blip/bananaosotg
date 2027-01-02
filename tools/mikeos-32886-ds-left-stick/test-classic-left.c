#define _GNU_SOURCE
#include <assert.h>
#include "input.c"
void bf_log(const char* fmt,...){(void)fmt;}
int bf_swap_ab(int id){return id;}
uint32_t bf_stick_dpad(int x,int y){(void)x;(void)y;return 0;}
static void send_axis(int fd,int out,int code,int value){
    struct input_event ev={.type=EV_ABS,.code=code,.value=value};
    assert(write(out,&ev,sizeof ev)==sizeof ev);
    bf_input_read(fd);
}
static int16_t axis(unsigned stick,unsigned axis){return bf_input_state(0,RETRO_DEVICE_ANALOG,stick,axis);}
int main(void){
    int fds[2];assert(pipe2(fds,O_NONBLOCK)==0);
    ndevs=1;devs[0].fd=fds[0];devs[0].port=0;
    strcpy(devs[0].name,"retrogame_joypad");
    const int codes[]={ABS_X,ABS_Y,ABS_RX,ABS_RY};
    for(int i=0;i<4;i++){
        devs[0].has_abs[codes[i]]=true;
        devs[0].ax[codes[i]]=(struct input_absinfo){.minimum=-1000,.maximum=1000,.flat=100};
    }
    send_axis(fds[0],fds[1],ABS_X,-850);
    assert(axis(RETRO_DEVICE_INDEX_ANALOG_LEFT,0)==-32767);
    send_axis(fds[0],fds[1],ABS_X,1000);
    assert(axis(RETRO_DEVICE_INDEX_ANALOG_LEFT,0)==32767);
    send_axis(fds[0],fds[1],ABS_Y,-850);
    assert(axis(RETRO_DEVICE_INDEX_ANALOG_LEFT,1)==-32767);
    send_axis(fds[0],fds[1],ABS_X,99);
    assert(axis(RETRO_DEVICE_INDEX_ANALOG_LEFT,0)==0);
    send_axis(fds[0],fds[1],ABS_RX,-850);
    assert(axis(RETRO_DEVICE_INDEX_ANALOG_RIGHT,0)==-27851);
    strcpy(devs[0].name,"External USB controller");
    send_axis(fds[0],fds[1],ABS_X,-850);
    assert(axis(RETRO_DEVICE_INDEX_ANALOG_LEFT,0)==-27851);
    send_axis(fds[0],fds[1],ABS_Y,-850);
    assert(axis(RETRO_DEVICE_INDEX_ANALOG_LEFT,1)==-27851);
    // Full native external range still reaches +/-32767.
    send_axis(fds[0],fds[1],ABS_X,-1000);
    assert(axis(RETRO_DEVICE_INDEX_ANALOG_LEFT,0)==-32767);
    close(fds[1]);bf_input_close();
    puts("PASS actual evdev-event reader to libretro analog callback: internal 85% reaches full +/-32767, neutral and external/right unchanged");
}
