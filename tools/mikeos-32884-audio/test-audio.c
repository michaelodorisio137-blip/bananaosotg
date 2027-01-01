#include <SDL2/SDL.h>
#include <assert.h>
#include <stdio.h>
#include "audio-reserve.h"
int main(void) {
    assert(SDL_Init(SDL_INIT_AUDIO)==0);
    SDL_AudioSpec want={0},have={0};want.freq=48000;want.format=AUDIO_S16SYS;want.channels=2;want.samples=1024;
    SDL_AudioDeviceID d=SDL_OpenAudioDevice(NULL,0,&want,&have,0);assert(d);
    MikeAudioReserve a;mar_init(&a,d,have.samples);
    int16_t frames[512*2]={0};
    for(unsigned i=0;i<7;i++){assert(mar_submit(&a,frames,sizeof frames));assert(!a.playing);}
    assert(mar_submit(&a,frames,sizeof frames));assert(a.playing);assert(a.submitted==4096);
    /* Short blocking scene work is covered by the reserve. */
    SDL_Delay(45);assert(mar_depth(&a)>0);assert(a.underruns==0);
    for(unsigned i=0;i<8;i++){assert(mar_submit(&a,frames,sizeof frames));SDL_Delay(10);}
    assert(a.submitted==8192);assert(a.underruns==0);
    SDL_Delay(180);assert(mar_depth(&a)==0);
    assert(mar_submit(&a,frames,sizeof frames));assert(a.underruns==1&&!a.playing);
    for(unsigned i=0;i<7;i++)assert(mar_submit(&a,frames,sizeof frames));
    assert(a.playing&&a.recoveries==1);assert(a.submitted==12288);
    mar_reset(&a);assert(!a.playing&&mar_depth(&a)==0);
    for(unsigned i=0;i<8;i++)assert(mar_submit(&a,frames,sizeof frames));
    assert(a.playing&&a.submitted==16384);
    printf("SDL audio reserve startup, 45 ms stall, verified recovery, explicit reset, submitted=%llu\n",(unsigned long long)a.submitted);
    SDL_CloseAudioDevice(d);SDL_Quit();
}
