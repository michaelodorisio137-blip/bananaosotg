/* MikeOS AirPlay audio tap: only the existing speaker ALSA extplug.
 * Opt-in local IPC. A full/absent receiver never blocks or modifies playback.
 * GPL-3.0-or-later, same as the containing plugin. */
#pragma once
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/stat.h>
#include <unistd.h>
#include <stdint.h>
#include <string.h>
#ifndef MIKEOS_AIRPLAY_TAP
#define MIKEOS_AIRPLAY_TAP "/run/banana/mikeos-airplay/audio.sock"
#endif
struct mikeos_airplay_tap { int fd; unsigned check_frames; };
static void mikeos_airplay_init(struct mikeos_airplay_tap *t) {
    t->fd=-1; t->check_frames=4800;
}
static void mikeos_airplay_close(struct mikeos_airplay_tap *t) {
    if(t->fd>=0) close(t->fd);
    t->fd=-1;
}
static void mikeos_airplay_poll(struct mikeos_airplay_tap *t) {
    struct stat st;
    if(lstat(MIKEOS_AIRPLAY_TAP,&st)<0 || !S_ISSOCK(st.st_mode) ||
       st.st_uid!=geteuid() || (st.st_mode & 0077)) {
        mikeos_airplay_close(t); return;
    }
    if(t->fd<0) t->fd=socket(AF_UNIX,SOCK_DGRAM|SOCK_NONBLOCK|SOCK_CLOEXEC,0);
}
/* ALSA extplug's source areas are unmodified S16 samples. Only stereo 48 kHz
 * supported; headphones/Bluetooth currently use another route. */
static void mikeos_airplay_pcm(struct mikeos_airplay_tap *t,
        const snd_pcm_channel_area_t *src,snd_pcm_uframes_t off,
        snd_pcm_uframes_t frames,unsigned rate,unsigned channels) {
    if(rate!=48000 || channels!=2) return;
    t->check_frames+=frames;
    if(t->check_frames>=4800) {
        mikeos_airplay_poll(t); t->check_frames=0;
    }
    if(t->fd<0) return;
    if ((src[0].first|src[1].first|src[0].step|src[1].step)%8) return;
    struct sockaddr_un to={.sun_family=AF_UNIX,.sun_path=MIKEOS_AIRPLAY_TAP};
    int16_t stereo[480*2];
    while(frames) {
        unsigned n=frames>480?480:frames;
        for(unsigned f=0;f<n;f++) for(unsigned c=0;c<2;c++)
            memcpy(&stereo[f*2+c],(const char *)src[c].addr+
                (src[c].first+(off+f)*src[c].step)/8,sizeof(int16_t));
        if(sendto(t->fd,stereo,n*4,MSG_DONTWAIT|MSG_NOSIGNAL,(struct sockaddr*)&to,sizeof(to))<0)
            return;
        off+=n; frames-=n;
    }
}
