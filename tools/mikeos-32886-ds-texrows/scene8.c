/* Synthetic dual LCD tilemap with changing scroll, palette and interior
   graphics. No commercial material. Reuses the existing dmasnd ARM7 fixture. */
typedef unsigned int u32;typedef unsigned short u16;typedef unsigned char u8;
#define R32(a) (*(volatile u32*)(a))
#define R16(a) (*(volatile u16*)(a))
#define R8(a) (*(volatile u8*)(a))
#define VC R16(0x04000006)
static void vb(void){while(VC>=192){}while(VC<192){}}
int main(void){
    R32(0x04000304)=0x820f;
    R8(0x04000240)=0x81;R8(0x04000242)=0x84; /* A main BG, C sub BG */
    for(unsigned e=0;e<2;e++){
        unsigned io=0x04000000+e*0x1000, v=0x06000000+e*0x200000, pal=0x05000000+e*0x400;
        for(unsigned i=0;i<256;i++)R16(pal+i*2)=((i&31)|((i*3&31)<<5)|((i*7&31)<<10));
        for(unsigned i=0;i<256*64;i+=2)R16(v+i)=(u8)(i*13+e)|((u16)(u8)((i+1)*13+e)<<8);
        for(unsigned i=0;i<4096;i++)R16(v+0x8000+i*2)=((i*17+i/32)&255)|((i>>3&15)<<12)|((i>>4&3)<<10);
        R16(io+8)=0xc000|0x1080; /* 512x512, char base 0, map base 16 */
        R32(io)=0x10000|0x100;
    }
    for(unsigned f=0;;f++){
        vb();
        for(unsigned e=0;e<2;e++){
            unsigned io=0x04000000+e*0x1000,v=0x06000000+e*0x200000,pal=0x05000000+e*0x400;
            R16(io+0x10)=f*3+e*19;R16(io+0x12)=f*2+e*17;
            R16(v+0x8000+((f*7)&4095)*2)=(f&255)|((f&15)<<12);
            R16(pal+6)=(f*137)&0x7fff;
        }
        R32(0x02320000)=f;
    }
}
