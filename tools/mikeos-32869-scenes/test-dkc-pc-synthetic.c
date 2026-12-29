#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mgba/internal/gba/gba.h>
#include "dkc-catalog-world.h"
int main(void){
 uint8_t b[DKPC_ROOM_BYTES]={0};uint32_t h[256];unsigned nonmatch=0;
 for(unsigned j=0;j<256;j++){uint8_t a[32];for(unsigned i=0;i<32;i++)a[i]=(j*19+i*13)&255;h[j]=dkpcHash(a);dkpcAdd(b,h[j]);}
 b[0]=1;for(unsigned j=0;j<256;j++)assert(dkpcMay(b,h[j]));
 for(unsigned i=0;i<10000;i++)nonmatch+=!dkpcMay(b,i*2654435761u);assert(nonmatch>9000);
 b[0]=0;assert(dkpcMay(b,0x12345678u));
 char hex[65];dkpcHex(hex,(const uint8_t*)"abc",3);assert(!strcmp(hex,"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
 puts("DKC metadata necessary-condition membership: no false negatives, no unsafe positive admission, SHA exact");
}
