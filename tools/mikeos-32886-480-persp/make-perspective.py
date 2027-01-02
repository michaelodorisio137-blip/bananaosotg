from pathlib import Path
import sys
p=Path(sys.argv[1])
s=p.read_text()
old='R32(0x04000440) = 0; R32(0x04000454) = 0;'
new='''R32(0x04000440) = 0;
    // Vary W continuously over x/y. Matrix loads are original DS geometry
    // commands; this synthetic fixture contains no retail assets.
    const u32 proj[16]={4096,0,0,1792, 0,4096,0,1024, 0,0,4096,0, 0,0,0,4096};
    for(unsigned j=0;j<16;j++)R32(0x04000458)=proj[j];'''
assert s.count(old)==1
s=s.replace(old,new)
p.write_text(s)
