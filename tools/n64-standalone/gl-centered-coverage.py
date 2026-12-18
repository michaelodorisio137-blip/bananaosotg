"""Choose a centered scene without depending on near-stock nominal dimensions."""
from pathlib import Path
import sys
p=Path(sys.argv[1])/'src/AzeezEdge.h'
s=p.read_text()
a=s.index('// Progressive, centered main-scene guards only.')
b=s.index('constexpr bool exact(',a)
assert 'r.right - r.left >= 272' in s[a:b]
s=s[:a]+'''// Require a single centered scene covering *more* than either split-screen
// half in each direction. Do not key eligibility to near-stock image dimensions.
constexpr bool centeredWindow(Rect r) {
    return r.left >= 0 && r.top >= 0 && r.right <= 320 && r.bottom <= 240 &&
           r.right-r.left > 160 && r.bottom-r.top > 120 &&
           absf(r.left+r.right-320) <= 8 && absf(r.top+r.bottom-240) <= 8 &&
           (r.left>0 || r.top>0 || r.right<320 || r.bottom<240);
}
constexpr bool outer(Rect r, Rect view) {
    return centeredWindow(r) && view.right-view.left>160 && view.bottom-view.top>120 &&
           absf(view.left+view.right-320)<=12 && absf(view.top+view.bottom-240)<=12;
}
'''+s[b:]
a='''        l<0 || t<0 || r>320 || b>240 || r-l<272 || b-t<176 ||
        (l==0 && t==0 && r==320 && b==240))'''
b='''        !centeredWindow({float(l), float(t), float(r), float(b)}))'''
assert s.count(a)==1
s=s.replace(a,b)
a='''            bounds.right-bounds.left<272 || bounds.bottom-bounds.top<176 ||
            bounds.bottom>240 || absf(bounds.left+bounds.right-320)>3 ||
            absf(bounds.top+bounds.bottom-240)>3 ||
            equal(bounds,{0,0,320,240}))'''
b='''            !centeredWindow(bounds))'''
assert s.count(a)==1
s=s.replace(a,b)
p.write_text(s)
