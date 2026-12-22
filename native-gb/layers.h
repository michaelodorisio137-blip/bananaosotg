#ifndef GAMEMAN_LAYERS_H
#define GAMEMAN_LAYERS_H
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
enum { LAYER_OFF, LAYER_ON, LAYER_EXTEND, LAYER_COUNT=3 };
enum { LAYER_BG, LAYER_WIN, LAYER_OBJ };
struct gb_layers { uint8_t state[LAYER_COUNT]; };
static inline struct gb_layers layers_default(void) {
    return (struct gb_layers){{LAYER_EXTEND,LAYER_EXTEND,LAYER_EXTEND}};
}
static inline unsigned layers_hidden(struct gb_layers l) {
    return (l.state[0]==LAYER_OFF) | ((l.state[1]==LAYER_OFF)<<1) | ((l.state[2]==LAYER_OFF)<<2);
}
static inline unsigned layers_signature(struct gb_layers l) {
    return l.state[0] | (l.state[1]<<2) | (l.state[2]<<4);
}
static inline bool layers_cycle(struct gb_layers *l,unsigned n) {
    if(n>=LAYER_COUNT)return false;
    l->state[n]=(l->state[n]+1)%3;
    return true;
}
static inline bool layers_parse(struct gb_layers *l,const char *s) {
    unsigned a,b,c;char trailing;
    if(sscanf(s,"MichaelGB-layers-v1 %u %u %u %c",&a,&b,&c,&trailing)!=3 ||
       a>2||b>2||c>2)return false;
    *l=(struct gb_layers){{a,b,c}};return true;
}
#endif
