#define _POSIX_C_SOURCE 200809L
#include <SDL.h>
#include <assert.h>
#include <stdlib.h>
#include <stdint.h>
#include <linux/input.h>
#include <time.h>
void fake_prepare(int mode);
void fake_finish(int mode);
void fake_input_begin(void);
void fake_input_end(void);
void fake_button(unsigned code,int value);
uint32_t fake_menu_pixel(void);
void fake_write_menu_pixel(uint32_t pixel);
void fake_core_pump(void);
int fake_core_state(void);
int main(int argc,char **argv)
{
    assert(argc==2);
    int mode=atoi(argv[1]);
    assert(mode>=0 && mode<=4);
    fake_prepare(mode);fake_input_begin();
    SDL_Window *fake=(SDL_Window *)(uintptr_t)0x123;
    SDL_GL_SwapWindow(fake);
    fake_core_pump();
    assert(fake_core_state()==2);
    const int usable=mode<=1 && !getenv("EXPECT_OLD_REJECT");
    uint32_t idle=fake_menu_pixel();
    fake_button(BTN_MODE,1);fake_core_pump();
    if(usable){
        assert(fake_core_state()==3&&fake_menu_pixel()!=idle);
        /* Idle core polls must not redraw the bottom display. */
        const uint32_t marker=UINT32_C(0xdecafbad);
        fake_write_menu_pixel(marker);
        const struct timespec idle_delay={.tv_nsec=150000000};
        assert(nanosleep(&idle_delay,NULL)==0);
        fake_core_pump();
        assert(fake_menu_pixel()==marker);
        fake_button(BTN_DPAD_DOWN,1);fake_core_pump();
        assert(fake_menu_pixel()!=marker); /* Input still redraws. */
        fake_button(BTN_SOUTH,1);fake_core_pump();
        fake_button(BTN_SOUTH,0);fake_core_pump();
        assert(fake_core_state()==2);
        fake_button(BTN_MODE,1);fake_core_pump();
        assert(fake_core_state()==3);
        fake_button(BTN_DPAD_DOWN,1);fake_core_pump();
        fake_button(BTN_EAST,1);fake_core_pump();
        fake_button(BTN_EAST,0);fake_core_pump();
        assert(fake_core_state()==1);
    } else assert(fake_core_state()==2);
    SDL_DestroyWindow(fake);
    fake_input_end();
    fake_finish(mode);
}
