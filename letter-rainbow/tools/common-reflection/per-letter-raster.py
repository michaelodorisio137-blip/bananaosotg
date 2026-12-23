#!/usr/bin/env python3
# Attach color ownership to native raster coverage at cache generation only.
from pathlib import Path
import sys
ui=Path(sys.argv[1])
def patch(path, pairs):
    p=ui/path;s=p.read_text()
    for a,b in pairs:
        assert s.count(a)==1,(path,a,s.count(a))
        s=s.replace(a,b)
    p.write_text(s)
patch('rnds/RndsRaster.h',[
('float leftFrac, float topFrac);','float leftFrac, float topFrac, std::vector<uint8_t>* ink);'),
('float leftFrac = 0, float topFrac = 0);','float leftFrac = 0, float topFrac = 0, std::vector<uint8_t>* ink = nullptr);')])
patch('rnds/RndsRaster.cpp',[
('float leftFrac, float topFrac)\n\t{','float leftFrac, float topFrac, std::vector<uint8_t>* ink)\n\t{'),
('b.px.assign((size_t)b.w * b.h, 0);\n\n\t\tfloat baseline','b.px.assign((size_t)b.w * b.h, 0);\n\t\tif (ink) ink->assign(b.px.size(),0);\n\n\t\tfloat baseline'),
('int fbSize64 = 0;\n\t\tfor (size_t i','int fbSize64 = 0;\n\t\tunsigned letter=0;\n\t\tfor (size_t i'),
('unsigned gi;\n\t\t\tFont* fnt = st.font->faceFor(line.text[i], gi);','unsigned color=letter%7;\n\t\t\tif(line.text[i]!=U\' \')++letter;\n\t\t\tunsigned gi;\n\t\t\tFont* fnt = st.font->faceFor(line.text[i], gi);'),
('uint8_t& d = b.px[(size_t)ty * b.w + tx];','uint8_t& d = b.px[(size_t)ty * b.w + tx];\n\t\t\t\t\tif(ink && src[c]>d)(*ink)[(size_t)ty*b.w+tx]=color;')])
