from pathlib import Path
import sys
p=Path(sys.argv[1])
s=p.read_text()
def replace(a,b):
 global s
 assert s.count(a)==1,(a,s.count(a))
 s=s.replace(a,b,1)
replace("(1,'fceumm_libretro.so'):(2,0x3,0xa)", "(1,'fceumm_libretro.so'):(2,0x3,0xb)")
replace('def sanitize(value,count,caps,defaults):','def sanitize(value,count,caps,defaults,kind=0):')
replace('if m==3 or (m==2 and not (caps>>i)&1):','if (m==3 and not (kind==1 and i==0 and caps&1)) or (m==2 and not (caps>>i)&1):')
replace('sanitize(saved,count,caps,defaults)','sanitize(saved,count,caps,defaults,k)')
compile(s,str(p),'exec')
p.write_text(s)
