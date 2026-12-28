#!/usr/bin/env python3
"""Check matched replay results and opt-in device timing; no ROM data required.
FRAME index mode scene_proof map_proof expanded_hash cpu_ns
Use matched deterministic replays from the exact previous and candidate entry
points. Both must log corresponding geometry/content and thread CPU time.
Native frame hash must also be checked by the replay harness.
"""
import argparse, collections, json, math, statistics as st
from pathlib import Path

def parse(path):
    rows=[]
    for line in Path(path).read_text().splitlines():
        if not line.startswith('FRAME '): continue
        _,f,mode,scene,world,digest,cpu,*_=line.split()
        assert int(cpu)>0 and len(digest)==16
        phase='map' if world=='1' else 'gameplay' if mode=='3' else 'other'
        rows.append((int(f),mode,scene,world,digest,phase,int(cpu)/1e6))
    assert rows and len({r[0] for r in rows})==len(rows)
    return rows

def verify(a,b,require):
    assert len(a)==len(b), 'frame count differs'
    assert all(x[:6]==y[:6] for x,y in zip(a,b)), 'frame identity, proof or expanded hash differs'
    groups=collections.defaultdict(lambda:[[],[]])
    for x,y in zip(a,b):
        groups[x[5]][0].append(x[6]);groups[x[5]][1].append(y[6])
    for phase,(x,y) in groups.items():
        assert len(x)>=30, 'too few comparable frames'
        p=lambda v:sorted(v)[int(.95*(len(v)-1))]
        a50,b50=st.median(x),st.median(y)
        a95,b95=p(x),p(y)
        print(f'{phase}: n={len(x)} median {a50:.3f}->{b50:.3f} ms; p95 {a95:.3f}->{b95:.3f} ms')
        assert b50<=a50*1.10 and b95<=a95*1.10, f'{phase}: CPU regression'
        if phase in require:
            assert b50<=a50*.90, f'{phase}: required improvement not achieved'
    assert set(require)<=set(groups), 'required scene not exercised'

def device(path):
    rows=[json.loads(l) for l in Path(path).read_text().splitlines() if l.strip()]
    assert rows, 'no device performance samples'
    dur=sum(r['window_ms'] for r in rows)/1000
    assert dur>=10, 'at least ten seconds of identical target-mode gameplay required'
    modes={(r['pid'],r['mode'],r['target_fps']) for r in rows}
    assert len(modes)==1,'mixed runs or modes'
    fps=rows[0]['target_fps']; assert fps>0 and math.isfinite(fps)
    advanced=sum(r['advanced'] for r in rows); frames=sum(r['frames'] for r in rows)
    late=sum(r['late_frames'] for r in rows)
    assert frames>0
    print(f'physical: {advanced/dur:.3f} fps / {fps:.3f}; {late}/{frames} late')
    assert advanced/dur>=fps*.99 and late/frames<=.01, 'physical frame budget failed'

def self_test():
    a=[(i,'3','1','0','0'*16,'gameplay',10.) for i in range(100)]
    b=[r[:-1]+(8.,) for r in a]
    verify(a,b,['gameplay'])
    try: verify(a,[r[:-1]+(12.,) for r in a],[])
    except AssertionError: pass
    else: raise AssertionError('missed slowdown')
    try: verify(a,[r[:4]+('1'*16,)+r[5:] for r in b],[])
    except AssertionError: pass
    else: raise AssertionError('missed pixel regression')
    print('PASS performance-gate regression detection')

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('baseline',nargs='?');p.add_argument('candidate',nargs='?')
    p.add_argument('--require-improvement',action='append',default=[])
    p.add_argument('--device');p.add_argument('--self-test',action='store_true')
    args=p.parse_args()
    if args.self_test:self_test()
    elif args.device:device(args.device)
    else:verify(parse(args.baseline),parse(args.candidate),args.require_improvement)
