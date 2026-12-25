#!/usr/bin/env python3
"""Private local analyzer for an owner's USA Super Monkey Ball Jr GBA ROM.
No ROM bytes, assembly instructions, instructions strings, or game assets
are emitted. No network access, no modifications. Returns overlay metadata
and counts of ARM immediates as leads, not verified renderer patch offsets.
"""
import argparse, hashlib, json, pathlib, struct, zlib

# Primary source: https://github.com/gusdslara/supermonkeyballjr-recomp/blob/main/tools/recomp/ramcode.txt
# USA revision fingerprint as catalogued. Other revisions intentionally refused.
USA_CRC = 0x0A8031F0
OVERLAYS = [(0x03003C38,0x08332E98),(0x03003C58,0x0807465C),(0x03003C38,0x080749E4)]
def lz77(buf, off, limit):
    if off < 0 or off+4 > len(buf) or buf[off] != 0x10:
        raise ValueError("incorrect overlay compression header")
    size = int.from_bytes(buf[off+1:off+4],"little")
    if not 0 < size <= limit:
        raise ValueError("overlay exceeds intended IWRAM destination")
    off += 4
    out=bytearray()
    while len(out)<size:
        if off >= len(buf): raise ValueError("truncated flags")
        flags=buf[off]; off+=1
        for bit in range(7,-1,-1):
            if len(out)>=size: break
            if flags&(1<<bit):
                if off+2>len(buf): raise ValueError("truncated reference")
                a,b=buf[off:off+2];off+=2
                n=(a>>4)+3; distance=((a&15)<<8|b)+1
                if distance>len(out) or len(out)+n>size:
                    raise ValueError("invalid reference")
                for _ in range(n): out.append(out[-distance])
            else:
                if off>=len(buf): raise ValueError("truncated literal")
                out.append(buf[off]);off+=1
    return out

def arm_immediates(buf):
    # ARM data processing immediate form only, no claim that every
    # aligned word is code or that a viewport constant is unique.
    wanted=[80,120,144,160,240,256,320]
    hist=dict.fromkeys(wanted,0)
    for (word,) in struct.iter_unpack("<I",buf[:len(buf)&~3]):
        if word&0x0e000000 != 0x02000000 or word>>28==15: continue
        rot=(word>>8&15)*2
        v=word&255
        imm=((v>>rot)|(v<<(32-rot)))&0xffffffff if rot else v
        if imm in hist: hist[imm]+=1
    return hist

def inspect(path):
    raw=pathlib.Path(path).read_bytes()
    if len(raw)<0xc0 or raw[0xa0:0xac]!=b"MONKEYBALLJR" or raw[0xac:0xb0]!=b"ALUE":
        raise ValueError("expected Super Monkey Ball Jr USA header")
    crc=zlib.crc32(raw)
    if crc!=USA_CRC: raise ValueError(f"unsupported ROM fingerprint {crc:08X}; expected USA {USA_CRC:08X}")
    reports=[]
    for dst,src in OVERLAYS:
        bytes_=lz77(raw,src-0x08000000,0x03008000-dst)
        reports.append({"iwram_destination":hex(dst),"overlay_length":len(bytes_),
                        "sha256":hashlib.sha256(bytes_).hexdigest(),
                        "possible_dimension_immediate_counts":arm_immediates(bytes_)})
    return {"rom_crc32":f"{crc:08X}","overlays":reports,
            "confirmed_renderer_offsets":False}

def selftest():
    a=bytes([0x10,9,0,0,0x10,65,66,67,0x30,0x02])
    assert lz77(a,0,32)==b"ABCABCABC"
    for x in [a[:-1],bytes([0x10,9,0,0,0x80,0,0])]:
        try: lz77(x,0,32)
        except ValueError: pass
        else: raise AssertionError("failed reject malformed stream")
    w=struct.pack("<II",0xe35000f0,0xe35000a0)
    assert arm_immediates(w)[240]==arm_immediates(w)[160]==1
    print("PASS synthetic literal/back-reference decompression, bounds, immediate decoder")

if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("rom",nargs="?")
    p.add_argument("--selftest",action="store_true")
    a=p.parse_args()
    if a.selftest: selftest()
    elif a.rom: print(json.dumps(inspect(a.rom),indent=2))
    else: p.error("provide a locally owned USA ROM or --selftest")
