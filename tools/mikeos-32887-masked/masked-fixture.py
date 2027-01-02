from pathlib import Path
import sys
p=Path(sys.argv[1]);mode=sys.argv[2];s=p.read_text()
needle='const u32 off=(i&1)?1024u:0;'
assert needle in s;s=s.replace(needle,'const u32 off=0;')
needle='const u32 tex=(7u<<26)|(3u<<20)|(3u<<23)|off|(3u<<16);'
assert needle in s
fmt='4u' if mode=='palette8' else '3u'
s=s.replace(needle,'const u32 tex=('+fmt+'<<26)|(3u<<20)|(3u<<23)|off|(((i%3)==0?0u:((i%3)==1?3u:15u))<<16)'+('|(1u<<29)' if mode in ('cutout','cutout-trans') else '')+';')
needle='unsigned al=(i<4096 || ((x^y)&4))?0x8000:0;'
assert needle in s;s=s.replace(needle,'unsigned al=0x8000;')
if mode in ('palette','palette8','cutout','animate','cutout-trans'):
    needle='    (*(volatile unsigned char*)0x04000240)=0x83;'
    assert needle in s
    s=s.replace(needle,'''    (*(volatile unsigned char*)0x04000244)=0x80;
    for(unsigned i=0;i<256;i++)
        R16(0x06880000+i*2)=((i*2)&31)|(((31-i*2)&31)<<5)|(((i*13)&31)<<10);
    (*(volatile unsigned char*)0x04000244)=0x83;
'''+needle)
if mode=='animate':
    needle='    for (u32 frame = 0;; frame++) {'
    assert needle in s
    s=s.replace(needle,needle+"""
        (*(volatile unsigned char*)0x04000244)=0x80;
        for(unsigned i=0;i<16;i++)
            R16(0x06880000+i*2)=((i*2+frame)&31)|(((31-i*2+frame*3)&31)<<5)|(((i*13+frame*5)&31)<<10);
        (*(volatile unsigned char*)0x04000244)=0x83;""")
if mode=='cutout-trans':
    s=s.replace('31u << 16;                       /* both sides, opaque */','15u << 16;                       /* both sides, translucent */')
    s=s.replace('R32(0x04000060) = 1;','R32(0x04000060) = 9;')
assert mode in ('palette','palette8','cutout','animate','cutout-trans')
p.write_text(s)
