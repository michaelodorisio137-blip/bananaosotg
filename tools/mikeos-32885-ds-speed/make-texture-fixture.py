from pathlib import Path
import sys
p=Path(sys.argv[1])
s=p.read_text()
a=s.index('static u32 build('); b=s.index('\nint main(void)',a)
s=s[:a]+'''static u32 build(u32 *l,u32 n,u32 frame) {
    u32 k=0;
    for(u32 i=0;i<n;i++){
        s32 cx=(s32)(next()&0x1fff)-0x1000,cy=(s32)(next()&0x1fff)-0x1000;
        s32 d=0x180+(s32)((frame*7+i*13)&0x3ff);
        u32 z=(u32)(-(s32)(i*4))&0xffff;
        const u32 off=(i&1)?1024u:0;
        const u32 tex=(7u<<26)|(3u<<20)|(3u<<23)|off|(3u<<16);
        l[k++]=0x2a|0x40<<8|0x20<<16|0x22<<24;
        l[k++]=tex;l[k++]=0;l[k++]=(i&2)?0x7fff:(next()&0x7fff);
        u32 u=(i*17+frame*3)&1023,v=(i*23+frame*5)&1023;
        l[k++]=u|(v<<16);
        l[k++]=0x23|0x22<<8|0x23<<16|0x22<<24;
        l[k++]=((u32)(cx-d)&65535)|((u32)(cy-d)<<16);l[k++]=z;
        l[k++]=(u+503)|((v+15)<<16);
        l[k++]=((u32)(cx+d)&65535)|((u32)(cy-d)<<16);l[k++]=z;
        l[k++]=(u+17)|((v+507)<<16);
        l[k++]=0x23;
        l[k++]=((u32)cx&65535)|((u32)(cy+d)<<16);l[k++]=z;
    }
    return k;
}
''' +s[b:]
a='    R32(0x04000060) = 0;'
assert s.count(a)==1
s=s.replace(a,'''    (*(volatile unsigned char*)0x04000240)=0x80;
    for(unsigned i=0;i<8192;i++){
        unsigned x=i&63,y=(i>>6)&63;
        unsigned rgb=((x*3+y)&31)|(((x+y*5)&31)<<5)|(((x*7+y*3)&31)<<10);
        unsigned al=(i<4096 || ((x^y)&4))?0x8000:0;
        R16(0x06800000+i*2)=rgb|al;
    }
    (*(volatile unsigned char*)0x04000240)=0x83;
    R32(0x04000060) = 1;''')
# list needs up to 183*15 words, still fits 4096.
if len(sys.argv)>2 and sys.argv[2]=='dense':
    s=s.replace('static u32 list[2][4096]','static u32 list[2][32768]')
    s=s.replace('120 + (frame & 63)','900 + (frame & 63)').replace('build(list[1], 100, frame + 1)','build(list[1], 760, frame + 1)')
p.write_text(s)
