#!/usr/bin/env python3
"""Revision-independent local-only overlay discovery for Super Monkey Ball Jr.
No ROM bytes, decoded code, or game assets leave the process. Never modifies
game data and never enables a renderer patch. Static leads are not proof.
"""
import argparse
from collections import Counter
import hashlib
import json
import pathlib
import struct
import zlib

# GPL recomp project publicly identifies these USA source/destination anchors.
# They are useful hints only, and never assumed for other revisions.
# https://github.com/gusdslara/supermonkeyballjr-recomp/blob/main/tools/recomp/ramcode.txt
USA_CRC = 0x0A8031F0
USA_OVERLAYS = [(0x03003C38,0x08332E98),(0x03003C58,0x0807465C),(0x03003C38,0x080749E4)]
IWRAM = 0x03000000
ROM_BASE = 0x08000000
MAX_OVERLAY = 0x8000
MAX_ROM = 32 * 1024 * 1024
MAX_REFERENCED_STREAMS = 20000
MAX_TOTAL_DECODE = 64 * 1024 * 1024
DIMS = (80,120,144,160,240,256,320)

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

def arm_immediate(word):
    if word&0x0e000000 != 0x02000000 or word>>28==15: return None
    rot=(word>>8&15)*2
    v=word&255
    return ((v>>rot)|(v<<(32-rot)))&0xffffffff if rot else v

def arm_shape(buf):
    """ARM structural evidence, not a renderer classifier.
    Follow direct ARM control flow from the observed/assumed entry at 0;
    unknown indirect flow ends that path. Do not expose original words.
    """
    n=len(buf)&~3
    stack=[0]
    seen=set()
    counts={"decoded":0,"branches":0,"returns":0,"multiply":0,
            "loads_stores":0,"stores":0,"dimension_comparisons":0}
    dims=dict.fromkeys(DIMS,0)
    while stack and len(seen)<8000:
        pc=stack.pop()
        if pc<0 or pc>=n or pc&3 or pc in seen: continue
        seen.add(pc)
        word=struct.unpack_from("<I",buf,pc)[0]
        cond=word>>28
        if cond==15: continue
        counts["decoded"]+=1
        imm=arm_immediate(word)
        opcode=(word>>21)&15
        if imm in dims:
            dims[imm]+=1
            if opcode in (8,9,10,11): counts["dimension_comparisons"]+=1
        next_pc=pc+4
        if word&0x0e000000==0x0a000000:
            counts["branches"]+=1
            off=word&0xffffff
            if off&0x800000: off-=0x1000000
            stack.append(pc+8+off*4)
            # BL or conditional branch also permits fallthrough.
            if word&0x01000000 or cond!=14: stack.append(next_pc)
            continue
        if word&0x0ffffff0==0x012fff10 or word&0x0ffffff0==0x01a0f000:
            counts["returns"]+=1
            if cond!=14: stack.append(next_pc)
            continue
        if word&0x0e100000==0x08100000 and word&0x8000:
            counts["returns"]+=1
            if cond!=14: stack.append(next_pc)
            continue
        if word&0x0e000090==0x00000090 and not word&0x00000060:
            counts["multiply"]+=1
        elif word&0x0c000000==0x04000000 or word&0x0e000000==0x08000000:
            counts["loads_stores"]+=1
            if not word&0x00100000: counts["stores"]+=1
            elif word&0x0c000000==0x04000000 and (word>>12)&15==15:
                if cond!=14: stack.append(next_pc)
                continue
        if word&0x0c000000==0 and opcode not in (8,9,10,11) and (word>>12)&15==15:
            if cond!=14: stack.append(next_pc)
            continue
        stack.append(next_pc)
    return counts,dims

def normalized_signature(blob):
    """Local ARM relocation-neutral instruction shape.
    Direct branch displacements and PC-relative literal offsets are stripped;
    instruction classes, operands and known size immediate roles remain.
    Raw tokens stay in memory, never in diagnostics. This is a candidate
    search only: it does not validate that the code is a 3D renderer.
    """
    words=[]
    for (w,) in struct.iter_unpack("<I",blob[:len(blob)&~3]):
        if w>>28==15: continue
        if w&0x0e000000==0x0a000000: # B/BL relative displacement
            norm=w&0xff000000
        elif w&0x0c000000==0x04000000 and (w>>16)&15==15 and not w&0x02000000:
            norm=w&0xfffff000 # PC-relative load/store literal
        elif w&0x0e000000==0x02000000:
            val=arm_immediate(w)
            norm=(w&0xfffff000)|((DIMS.index(val)+1) if val in DIMS else 0)
        else: norm=w
        words.append(norm)
    # A short fingerprint of normalized instruction shingles survives inserts.
    return Counter(tuple(words[i:i+4]) for i in range(len(words)-3))

def signature_similarity(a,b):
    if not a or not b: return 0
    return 2*sum((a&b).values())/(sum(a.values())+sum(b.values()))

def compare_revisions(ref_raw,cand_raw):
    ref=inspect_bytes(ref_raw)
    cand=inspect_bytes(cand_raw)
    refs=[(r,normalized_signature(lz77(ref_raw,int(r["rom_source"],16)-ROM_BASE,MAX_OVERLAY))) for r in ref["overlays"]]
    candidates=[(r,normalized_signature(lz77(cand_raw,int(r["rom_source"],16)-ROM_BASE,MAX_OVERLAY))) for r in cand["overlays"]]
    out=[]
    for a,sa in refs:
        rank=sorted(((signature_similarity(sa,sb),b) for b,sb in candidates),key=lambda x:x[0],reverse=True)
        if not rank: continue
        score,b=rank[0]; runner=rank[1][0] if len(rank)>1 else 0
        same=a["sha256"]==b["sha256"]
        # Very short/ambiguous matches remain merely leads. Even an exact
        # source digest is not renderer-role/ABI proof.
        unique=(len(sa)>=16 and score>=0.90 and score-runner>=0.10)
        out.append({"reference_source":a["rom_source"],"candidate_source":b["rom_source"],
                    "shape_similarity_permille":round(score*1000),"gap_permille":round((score-runner)*1000),
                    "exact_overlay_digest":same,"unique_shape_candidate":unique,
                    "renderer_role_verified":False})
    return {"reference_crc32":ref["rom_crc32"],"candidate_crc32":cand["rom_crc32"],
            "matches":out,"viewport_patch_enabled":False}

def pointer_candidates(raw):
    """Find validated LZ77 streams referred to by GBA ROM-address literals.
    All three 32MiB game-pak wait-state mirrors are accepted.
    Unreferenced/computed source addresses need runtime evidence instead.
    """
    hits={}
    for (word,) in struct.iter_unpack("<I",raw[:len(raw)&~3]):
        if word<ROM_BASE or word>=0x0e000000: continue
        off=word&0x01ffffff
        if off<0xc0 or off+4>len(raw) or raw[off]!=0x10: continue
        size=int.from_bytes(raw[off+1:off+4],"little")
        if size<32 or size>MAX_OVERLAY: continue
        hits[off]=hits.get(off,0)+1
        if len(hits)>MAX_REFERENCED_STREAMS: raise ValueError("too many possible streams; use a runtime trace")
    return hits

def rom_identity(raw):
    if len(raw)<0xc0 or len(raw)>MAX_ROM: raise ValueError("unsupported ROM size")
    crc=zlib.crc32(raw)
    # Region-independent scoped title identity; not a code signature.
    # A modified/translated header still needs an explicit recognized title
    # code prefix and otherwise fails closed.
    if raw[0xac:0xaf]!=b"ALU" or not chr(raw[0xaf]).isascii() or not chr(raw[0xaf]).isalnum():
        raise ValueError("expected SMBJR ALU* game code")
    return f"{crc:08X}"

def sample_evidence(runtime, identity, raw):
    """Trace provenance: exact ROM, destination bounds, whole overlay digest
    before execution, execution entered in overlay. Trace is local metadata.
    A trace supplied by caller still does not prove rasterizer role.
    """
    confirmed={}
    if runtime is None: return confirmed
    if not isinstance(runtime,dict) or runtime.get("rom_crc32")!=identity or not isinstance(runtime.get("overlays"),list):
        raise ValueError("trace ROM identity does not match")
    rows=runtime["overlays"]
    if len(rows)>256: raise ValueError("bounded trace too large")
    for row in rows:
        src,dst,size,pc=(row.get(k) for k in ("source","destination","length","executed_pc"))
        if not all(type(x) is int for x in (src,dst,size,pc)): continue
        off=src&0x01ffffff
        if not ROM_BASE<=src<0x0e000000: continue
        if not (IWRAM<=dst<IWRAM+MAX_OVERLAY and dst%4==0 and 32<=size<=IWRAM+MAX_OVERLAY-dst): continue
        if not dst<=pc<dst+size or pc%4: continue
        try: data=lz77(raw,off,IWRAM+MAX_OVERLAY-dst)
        except ValueError: continue
        if len(data)!=size: continue
        digest=hashlib.sha256(data).hexdigest()
        if digest!=row.get("sha256"): continue
        confirmed.setdefault(off,[]).append({"iwram_destination":hex(dst),"entry_pc":hex(pc)})
    return confirmed

def inspect_bytes(raw,runtime=None):
    identity=rom_identity(raw)
    static=pointer_candidates(raw)
    known={}
    if identity==f"{USA_CRC:08X}":
        known={src-ROM_BASE:dst for dst,src in USA_OVERLAYS}
    observed=sample_evidence(runtime,identity,raw)
    reports=[]; budget=0
    for off in sorted(set(static)|set(known)|set(observed)):
        try:
            size=int.from_bytes(raw[off+1:off+4],"little")
            budget+=size
            if budget>MAX_TOTAL_DECODE: raise RuntimeError("bounded decode budget exceeded; use a targeted trace")
            blob=lz77(raw,off,MAX_OVERLAY)
        except ValueError:
            continue
        shape,dims=arm_shape(blob)
        # Keep even weak candidates when exact runtime or primary-source
        # evidence exists. Static-only candidates are ranked by multiple
        # control-flow/arithmetic/store observations, not one magic value.
        candidate=(shape["decoded"]>=8 and shape["branches"]>=1 and shape["loads_stores"]>=1
                   and (shape["returns"]>=1 or shape["multiply"]>=1))
        if not candidate and off not in known and off not in observed: continue
        reports.append({"rom_source":hex(ROM_BASE+off),"overlay_length":len(blob),
                        "sha256":hashlib.sha256(blob).hexdigest(),
                        "literal_reference_count":static.get(off,0),
                        "structural_arm":shape,"possible_dimension_immediate_counts":dims,
                        "published_usa_destination":hex(known[off]) if off in known else None,
                        "runtime_verified_overlay":observed.get(off,[]),
                        "renderer_role_verified":False})
    return {"rom_crc32":identity,"game_code":raw[0xac:0xb0].decode("ascii"),
            "revision_byte":raw[0xbc],"overlays":reports,
            "viewport_patch_enabled":False,"confirmed_renderer_offsets":False}

def read_rom(path):
    path=pathlib.Path(path)
    if path.stat().st_size>MAX_ROM: raise ValueError("ROM too large")
    return path.read_bytes()

def inspect(path,runtime=None):
    return inspect_bytes(read_rom(path),runtime)

def literal_compress(blob):
    result=bytearray((0x10,))+bytearray(len(blob).to_bytes(3,"little"))
    for i in range(0,len(blob),8):
        result.append(0)
        result.extend(blob[i:i+8])
    return result

def fixture(code="ALUE", revision=0, src=0x800, dest=0x03003c38, alter=False, pointer=True):
    """Original synthetic ARM control flow and framebuffer-oriented math.
    Uses published USA *arrangement* only; no commercial instructions."""
    raw=bytearray(0x4000)
    raw[0xac:0xb0]=code.encode();raw[0xbc]=revision
    # conditional branch, arithmetic and stores, compares, multiply, BX.
    words=[0xe3a00050,0xe35000a0,0x1a000001,0xe5801000,
           0xe35000f0,0xe0010090,0xe5802004,0xe12fff1e]
    if alter: words[0]=0xe3a00078 # changed viewport lead
    blob=struct.pack("<8I",*words)
    data=literal_compress(blob)
    raw[src:src+len(data)]=data
    if pointer: struct.pack_into("<I",raw,0x104,ROM_BASE+src)
    # A malformed pointer reference and a valid compressed data decoy.
    raw[0x200:0x206]=b"\x10\x40\x00\x00\x80\xff"
    struct.pack_into("<I",raw,0x108,ROM_BASE+0x200)
    noise=literal_compress(b"\xff"*64)
    raw[0x400:0x400+len(noise)]=noise
    struct.pack_into("<I",raw,0x10c,ROM_BASE+0x400)
    trace={"rom_crc32":f"{zlib.crc32(raw):08X}","overlays":[
        {"source":ROM_BASE+src,"destination":dest,"length":len(blob),
         "executed_pc":dest,"sha256":hashlib.sha256(blob).hexdigest()}]}
    return raw,trace

def selftest():
    a=bytes([0x10,9,0,0,0x10,65,66,67,0x30,0x02])
    assert lz77(a,0,32)==b"ABCABCABC"
    for bad in [a[:-1],bytes([0x10,9,0,0,0x80,0,0])]:
        try: lz77(bad,0,32)
        except ValueError: pass
        else: raise AssertionError("failed reject malformed stream")
    tests=0
    for code in ("ALUE","ALUP","ALUJ","ALUX"):
        for revision in (0,1,5):
            for src,dst in ((0x800,0x03003c38),(0xa00,0x03003c58),(0xc04,0x03004120)):
                for alter in (False,True):
                    raw,trace=fixture(code,revision,src,dst,alter)
                    for observed in (None,trace):
                        result=inspect_bytes(raw,observed)
                        assert len(result["overlays"])==1
                        item=result["overlays"][0]
                        assert item["rom_source"]==hex(ROM_BASE+src)
                        assert bool(item["runtime_verified_overlay"])==bool(observed)
                        assert not item["renderer_role_verified"] and not result["viewport_patch_enabled"]
                        assert item["published_usa_destination"] is None
                        tests+=1
                    # Corrupt hash and out-of-range PC fail closed.
                    trace["overlays"][0]["sha256"]="0"*64
                    assert not inspect_bytes(raw,trace)["overlays"][0]["runtime_verified_overlay"]
                    raw,trace=fixture(code,revision,src,dst,alter,pointer=False)
                    assert not inspect_bytes(raw)["overlays"]
                    assert len(inspect_bytes(raw,trace)["overlays"])==1
                    trace["overlays"][0]["executed_pc"]=IWRAM+MAX_OVERLAY
                    assert not inspect_bytes(raw,trace)["overlays"]
    # Relative branch and PC literal relocation normalize identically.
    x=struct.pack("<8I",0xea000123,0xe59f1010,0xe35000a0,0xe2800002,0xe5801000,0xe3a00321,0xe1a00001,0xe12fff1e)
    y=struct.pack("<8I",0xea000321,0xe59f10f0,0xe35000a0,0xe2800002,0xe5801000,0xe3a00afe,0xe1a00001,0xe12fff1e)
    assert signature_similarity(normalized_signature(x),normalized_signature(y))==1
    # Revision relocation does not alter matching local shape; no patch enabled.
    a,_=fixture("ALUE",0,0x800,0x03003c38);b,_=fixture("ALUP",1,0xa00,0x03003c58)
    cmp=compare_revisions(a,b)
    assert cmp["matches"][0]["shape_similarity_permille"]==1000 and not cmp["viewport_patch_enabled"]
    print(f"PASS {tests} synthetic revision/region/relocation/code-change static and live-metadata cases; malformed, data-only, stale hash, missing references, out-of-range PC fail closed")

if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("rom",nargs="?")
    p.add_argument("--runtime-trace")
    p.add_argument("--compare",help="local owner-provided reference ROM; no raw code printed")
    p.add_argument("--selftest",action="store_true")
    a=p.parse_args()
    if a.selftest: selftest()
    elif a.rom and a.compare:
        print(json.dumps(compare_revisions(read_rom(a.compare),read_rom(a.rom)),indent=2))
    elif a.rom:
        runtime=json.loads(pathlib.Path(a.runtime_trace).read_text()) if a.runtime_trace else None
        print(json.dumps(inspect(a.rom,runtime),indent=2))
    else: p.error("provide a locally owned SMBJR ROM or --selftest")
