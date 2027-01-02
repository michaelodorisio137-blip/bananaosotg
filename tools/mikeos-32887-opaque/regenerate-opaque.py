"""Regenerate just the modified high-resolution B=1 kernels.
Preserve all other generated functions and shared constants byte-for-byte.
"""
import pathlib, re, subprocess, sys, tempfile
directory=pathlib.Path(sys.argv[1]).resolve()
gen=directory/'kerngen.py'
asm=directory/'rast_kern.S'
s=gen.read_text()
a=s.index('all_kernels()                                       # DraStic')
b=s.index('e(".section .rodata")',a)
s=s[:a]+'''span_layout(0x100); HR = True; PFX = "rast_kern_h"; FRAME = 1296
for D in range(3):
    for T in range(1,5):
        for R in range(2):
            for F in range(2):
                kernel(D,T,R,F,1)
for T in range(1,5):
    for F in range(2):
        kernel_shade(T,F,1)
'''+s[b:]
with tempfile.TemporaryDirectory() as tmp:
    tmp=pathlib.Path(tmp)
    g=tmp/'kerngen_subset.py';g.write_text(s)
    import os
    env={**os.environ,'PYTHONPATH':str(directory),'KERNSCHED':'1','PYTHONHASHSEED':'0'}
    out=tmp/'subset.S'
    subprocess.run([sys.executable,str(g),str(out)],env=env,check=True,cwd=directory)
    pat=r'(?ms)^\.globl (rast_kern_h(?:[0-9]{4}1|s[0-9]{2}1))\n.*?^\.size \1, \.-\1\n'
    new={m[1]:m[0] for m in re.finditer(pat,out.read_text())}
    assert len(new)==56, f"expected 56 altered functions, got {len(new)}"
    old=asm.read_text()
    matches=list(re.finditer(pat,old))
    assert len(matches)==56 and {m[1] for m in matches}==set(new)
    merged=re.sub(pat,lambda m:new[m[1]],old)
    strip=lambda val:re.sub(pat,'',val)
    assert strip(old)==strip(merged), "unrelated kernels changed"
    asm.write_text(merged)
    print('PASS regenerated exactly 56 high-resolution bilinear kernels; all other assembly byte-identical')
