# Exercise each matching record with a synthetic 512-byte header.
import pathlib, struct, subprocess, sys, tempfile, zlib
source=pathlib.Path(sys.argv[2])
b=source.read_bytes()
with tempfile.TemporaryDirectory() as d:
    f=pathlib.Path(d)/"header.nds"
    for t in range(256,len(b),16):
        id,crc,off=struct.unpack_from("<4sIQ",b,t)
        if not off: break
        h=bytearray(512)
        h[12:16]=id
        base=zlib.crc32(h)^0xffffffff
        piv={}
        for i in range(32):
            h[508+i//8]^=1<<(i%8)
            a=(zlib.crc32(h)^0xffffffff)^base
            h[508+i//8]^=1<<(i%8)
            mask=1<<i
            while a:
                lead=a.bit_length()-1
                if lead not in piv:
                    piv[lead]=(a,mask)
                    break
                x,m=piv[lead]; a^=x;mask^=m
        a=crc^base;mask=0
        while a:
            x,m=piv[a.bit_length()-1];a^=x;mask^=m
        struct.pack_into("<I",h,508,mask)
        f.write_bytes(h)
        subprocess.run([sys.argv[1],f,source],check=True)
        h[500]^=1;f.write_bytes(h)
        assert subprocess.run([sys.argv[1],f,source]).returncode==1
    assert (t-256)//16==229
