#!/usr/bin/env python3
"""Original GBA guest code tests live HLE decompression and actual VRAM writes."""
import hashlib, json, pathlib, struct, subprocess, sys, tempfile
from smbjr_overlay_probe import literal_compress, inspect_bytes
def make(src,dst,region,revision,late=False):
    raw=bytearray(0x4000)
    struct.pack_into("<I",raw,0,0xea00002e)
    raw[0xa0:0xac]=b'MONKEYBALLJR';raw[0xac:0xb0]=region.encode()
    raw[0xb2]=0x96;raw[0xbc]=revision
    raw[0xbd]=(-sum(raw[0xa0:0xbd])-0x19)&255
    # ARM overlay writes two actual visible VRAM pixels then returns.
    overlay=struct.pack("<8I",0xe59f0010,0xe3a0101f,0xe1c010b0,0xe2800002,0xe1c010b0,0xe12fff1e,0x06000000,0xe1a00000)
    stream=literal_compress(overlay);raw[src:src+len(stream)]=stream
    code=[];ls=[]
    def ldr(r,val):ls.append((len(code),val));code.append(0xe59f0000|(r<<12))
    ldr(0,0x04000000);ldr(1,0x0403);code.append(0xe1c010b0)
    ldr(0,0x08000000+src);ldr(1,dst);code.append(0xef110000)
    ldr(0,dst);code.extend([0xe1a0e00f,0xe12fff10,0xeafffffb if late else 0xeafffffe])
    for at,v in ls:
        code[at]|=(len(code)-at)*4-8;code.append(v)
    struct.pack_into("<"+"I"*len(code),raw,0xc0,*code)
    return raw,overlay
with tempfile.TemporaryDirectory() as tmp:
    for late in (False,True):
      for region, rev, src, dst in [('ALUE',0,0x900,0x03003c38),('ALUP',1,0xa00,0x03003c58),('ALUJ',2,0xb00,0x03004120)]:
        p=pathlib.Path(tmp)/'fixture.gba';o=pathlib.Path(tmp)/'probe.json'
        raw,blob=make(src,dst,region,rev,late);p.write_bytes(raw)
        subprocess.run([*sys.argv[1:],("--render-probe-recovery-selftest" if late else "--render-probe-selftest"),str(p),str(o)],check=True)
        report=json.loads(o.read_text())
        assert len(report["overlays"])==1,report
        over=report["overlays"][0]
        assert over['source']==0x08000000+src and over['destination']==dst and over['length']==len(blob),report
        assert over['sha256']==hashlib.sha256(blob).hexdigest(),report
        assert dst<=over['executed_pc']<dst+len(blob),report
        assert over['write_calls']>=2 and len(report['stores'])>=1,report
        assert report['display_mode']==3 and report['version']==2,report
        assert over['provenance']==(2 if late else 1),report
        assert over['cfg_instructions']>0 and over['cfg_stores']>0 and len(over['shape_sha256'])==64,report
        assert len(inspect_bytes(raw,report)['overlays'])==1
        assert inspect_bytes(raw,report)['overlays'][0]['runtime_verified_overlay']
        assert not inspect_bytes(raw,report)['viewport_patch_enabled']
        o.unlink()
print('PASS: actual GBA CPU HLE LZ77, pre-arm live overlay recovery, execution, VRAM writes, normalized CFG, SHA256, region/ROM and IWRAM relocation, no game data')
