// Local synthetic PCM tap unit test: deterministic silent data; no audio output.
#define _GNU_SOURCE
#include <alsa/asoundlib.h>
#include <assert.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <fcntl.h>
#include <sys/time.h>
#define MIKEOS_AIRPLAY_TAP "/tmp/mikeos-airplay-tap-fixture.sock"
#include "audio-tap.h"
int main(void) {
    struct mikeos_airplay_tap t; mikeos_airplay_init(&t);
    int16_t pcm[960]={0}; int16_t out[960];
    snd_pcm_channel_area_t src[2]={{.addr=pcm,.first=0,.step=32},{.addr=pcm,.first=16,.step=32}};
    unlink(MIKEOS_AIRPLAY_TAP);
    mikeos_airplay_pcm(&t,src,0,480,48000,2);
    assert(t.fd==-1);
    int s=socket(AF_UNIX, SOCK_DGRAM|SOCK_CLOEXEC,0); assert(s>=0);
    struct sockaddr_un a={.sun_family=AF_UNIX,.sun_path=MIKEOS_AIRPLAY_TAP};
    mode_t old=umask(0077); assert(bind(s,(struct sockaddr*)&a,sizeof(a))==0); umask(old);
    struct timeval timeout={.tv_sec=1}; setsockopt(s,SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof(timeout));
    mikeos_airplay_poll(&t); assert(t.fd>=0);
    mikeos_airplay_pcm(&t,src,0,480,48000,2);
    assert(recv(s,out,sizeof(out),0)==sizeof(out));
    assert(!memcmp(pcm,out,sizeof(out)));
    for(int i=0;i<5000;i++) mikeos_airplay_pcm(&t,src,0,480,48000,2); // fill queue, no reader; must not block
    close(s); unlink(MIKEOS_AIRPLAY_TAP);
    mikeos_airplay_poll(&t); assert(t.fd==-1);
    mikeos_airplay_close(&t); return 0;
}
