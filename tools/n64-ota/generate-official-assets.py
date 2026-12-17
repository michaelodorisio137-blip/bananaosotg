"""Deterministically encode Nintendo-published period images as C color runs."""
from pathlib import Path
import hashlib
from PIL import Image
import sys

def asset(src, sha, crop=None, thumb=None):
    p=Path(src)
    if hashlib.sha256(p.read_bytes()).hexdigest() != sha:
        raise SystemExit(f"Unexpected official source checksum: {p}")
    im=Image.open(p).convert("RGBA")
    if crop:
        im=im.crop(crop)
    if thumb:
        im.thumbnail(thumb, Image.Resampling.NEAREST)
    pal = {rgb:i for i,rgb in enumerate(sorted(set((r,g,b) for r,g,b,a in im.getdata() if a)))}
    assert len(pal)<=256
    result=[]
    for y in range(im.height):
        for x in range(im.width):
            r,g,b,a=im.getpixel((x,y))
            if a:
                rgb=(r,g,b)
                if result and result[-1][1]==y and result[-1][0]+result[-1][2]==x and result[-1][3]==pal[rgb]:
                    result[-1][2]+=1
                else:
                    result.append([x,y,1,pal[rgb]])
    return im.size,pal,result

self=Path(__file__).resolve().parent
out=['/* Nintendo original artwork, encoded as unchanged RGB pixel spans. See SOURCES.md. */',
     'struct gui_span { uint16_t x; uint8_t y, n, index; };']
spec=[("wordmark","h_logo.gif","651d56eebc3f0bee569a624135f6b1ed221721d49f3f1467967a538ad025f216",(0,0,352,55),None)]
if len(sys.argv)>1:
    spec.append(("banjo",sys.argv[1],sys.argv[2],None,(82,65)))
for name,src,sha,crop,thumb in spec:
    (w,h),pal,result=asset(self/src,sha,crop,thumb)
    assert max((n for x,y,n,p in result),default=0)<=255
    out.append(f"enum {{ {name}_w = {w}, {name}_h = {h} }};")
    palette=[f"0x{r:02x}{g:02x}{b:02x}" for r,g,b in pal]
    out.append(f"static const uint32_t {name}_colors[]={{")
    out.extend("    "+",".join(palette[i:i+12])+"," for i in range(0,len(palette),12))
    out.append("};")
    out.append(f"static const struct gui_span {name}_runs[]={{")
    lines=["{"+",".join(map(str,r))+"}" for r in result]
    out.extend("    "+",".join(lines[i:i+9])+"," for i in range(0,len(lines),9))
    out.append("};")
(self/"n64-official-art.inc").write_text("\n".join(out)+"\n")
