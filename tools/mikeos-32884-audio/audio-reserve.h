#ifndef MIKEOS_AUDIO_RESERVE_H
#define MIKEOS_AUDIO_RESERVE_H
/* Preserve every normal-speed stereo PCM frame. The SDL audio thread owns
 * playback; producer writes before expensive presentation. Use a bounded
 * startup/recovery reserve instead of starting an empty device or clearing
 * already generated sound to control latency. */
#include <stdint.h>
#include <stdbool.h>
typedef struct {
    SDL_AudioDeviceID dev;
    Uint32 period_bytes, prime_bytes, low_bytes, high_bytes;
    bool playing;
    uint64_t submitted, underruns, recoveries, waits;
} MikeAudioReserve;
static inline void mar_init(MikeAudioReserve *a, SDL_AudioDeviceID dev, unsigned period_frames) {
    *a=(MikeAudioReserve){0}; a->dev=dev;
    a->period_bytes=(period_frames?period_frames:1024)*4u;
    a->prime_bytes=4*a->period_bytes; /* 85 ms at 48 kHz/1024 */
    a->low_bytes=2*a->period_bytes;
    a->high_bytes=8*a->period_bytes; /* finite, no discarded audio */
    if(dev)SDL_PauseAudioDevice(dev,1);
}
static inline void mar_reset(MikeAudioReserve *a) {
    if(!a->dev)return;
    SDL_PauseAudioDevice(a->dev,1);
    SDL_ClearQueuedAudio(a->dev); /* ONLY explicit rewind/load/speed changes */
    a->playing=false;
}
static inline Uint32 mar_depth(const MikeAudioReserve *a) {
    return a->dev?SDL_GetQueuedAudioSize(a->dev):0;
}
static inline bool mar_low(const MikeAudioReserve *a) {
    return a->dev&&(!a->playing||mar_depth(a)<a->low_bytes);
}
static inline bool mar_submit(MikeAudioReserve *a, const void *pcm, Uint32 bytes) {
    if(!a->dev||!bytes)return true;
    if(bytes%4)return false;
    Uint32 queued=mar_depth(a);
    if(a->playing&&!queued) {
        a->underruns++; a->playing=false;
        SDL_PauseAudioDevice(a->dev,1);
    }
    /* Bound queue even if a host clock jumps or a game emits a large burst.
     * A disconnected device must not hang gameplay for an unbounded time. */
    uint64_t until=SDL_GetTicks64()+250;
    while(a->playing&&queued>a->high_bytes) {
        if(SDL_GetTicks64()>=until)return false;
        SDL_Delay(1);a->waits++;queued=mar_depth(a);
        if(!queued){a->underruns++;a->playing=false;SDL_PauseAudioDevice(a->dev,1);}
    }
    if(SDL_QueueAudio(a->dev,pcm,bytes)<0)return false;
    a->submitted+=bytes/4;
    if(!a->playing&&mar_depth(a)>=a->prime_bytes) {
        if(a->underruns)a->recoveries++;
        a->playing=true;SDL_PauseAudioDevice(a->dev,0);
    }
    return true;
}
/* Queue depth governs only a sub-ms wall-clock pacing correction. Guest
 * clocks, PCM, pitch, and rendered frame sequence remain unchanged. */
static inline double mar_pace_ms(const MikeAudioReserve *a) {
    if(!a->dev||!a->playing)return 0.0;
    Uint32 q=mar_depth(a);
    if(q<a->low_bytes)return -0.5;
    if(q>a->prime_bytes+a->period_bytes)return 0.5;
    return 0.0;
}
#endif
