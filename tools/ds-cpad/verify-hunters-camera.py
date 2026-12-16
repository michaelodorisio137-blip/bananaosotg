"""Execute the catalog's actual ARM camera hook without using a game ROM."""
from pathlib import Path
import struct
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_ARM
from unicorn.arm_const import UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R10,UC_ARM_REG_SP
b=Path('catalog.dat').read_bytes()
def word(p):return struct.unpack_from('<I',b,p)[0]
def records():
    for t in range(256,len(b),16):
        off=word(t+8)
        if not off: break
        ident=b[t:t+4].decode()
        if not ident.startswith('AMH'): continue
        p=(b.index(0,off)+4)&~3
        n=word(p)&65535;p+=36
        for _ in range(n):
            flags=word(p);p+=4
            if flags&0x10000000:
                p=(b.index(0,b.index(0,p)+1)+4)&~3
                continue
            end=p+4*(flags&0xffffff)
            q=b.index(0,p)
            name=b[p:q].decode()
            p=(b.index(0,q+1)+4)&~3
            count=word(p)
            yield ident,word(t+4),name,struct.unpack_from(f'<{count}I',b,p+4)
            p=end

def smoke(words,x,y):
    u=Uc(UC_ARCH_ARM,UC_MODE_ARM)
    u.mem_map(0x02000000,0x800000)
    def wr(a,v):u.mem_write(a,struct.pack('<I',v))
    def rd(a):return int.from_bytes(u.mem_read(a,4),'little')
    ops=[]; j=0;camera=None
    while j<len(words):
        a,v=words[j:j+2];j+=2
        extra=()
        if a>>28==14:
            n=(v+7)//8*2;extra=words[j:j+n];j+=n
        ops.append((a,v,extra))
        if a>>28==5:
            wr(a&0xfffffff,v)
            if v==0xe1d10eb4: camera=a&0xfffffff
    assert camera
    ok=True
    for a,v,extra in ops:
        op,addr=a>>28,a&0xfffffff
        if a in (0xd0000000,0xd2000000):ok=True
        elif op==5:ok=ok and rd(addr)==v
        elif op==6:ok=ok and rd(addr)!=v
        elif op==14 and ok:u.mem_write(addr,struct.pack(f'<{len(extra)}I',*extra)[:v])
        elif op==0 and ok:wr(addr,v)
    assert rd(camera)>>24==0xeb
    # Camera hook inspects the current character and cutscene flag via a table.
    table=camera+4+0xde0
    ctrl=0x023e0000
    struct_src=0x023e1000
    flag=0x023e2000
    player=0x023e3000
    samus=0x023e4000
    wr(table,flag);wr(table+4,player)
    wr(player,samus)
    u.reg_write(UC_ARM_REG_R0,ctrl);u.reg_write(UC_ARM_REG_R1,struct_src)
    u.reg_write(UC_ARM_REG_R10,samus);u.reg_write(UC_ARM_REG_SP,0x023ff000)
    u.mem_write(0x027ffdf6,struct.pack('<hh',x,y))
    u.emu_start(camera,camera+12,count=400)
    return struct.unpack('<hh',u.mem_read(ctrl+0x2a,4))

for ident,crc,name,code in records():
    try:
        neutral=smoke(code,0,0)
        horizontal=smoke(code,105,0)
        vertical=smoke(code,0,105)
        assert neutral==(0,0) and horizontal[0]!=0 and horizontal[1]==0 and vertical[0]==0 and vertical[1]!=0,(neutral,horizontal,vertical)
        print(f'{ident}-{crc:08X} {name}: aim deltas {horizontal}, {vertical}')
    except Exception as e:
        print(f'{ident}-{crc:08X} {name}: {e!r}')
        raise
