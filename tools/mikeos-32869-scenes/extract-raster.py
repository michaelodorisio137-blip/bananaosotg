import ast, re, sys
from pathlib import Path
gb,gba,ui,out=map(Path,sys.argv[1:]);out.mkdir(exist_ok=True)
for name,p,ident in [('gb',gb/'native-gb/water.h','water_bottom_fs'),('gba',gba/'t2mgba.c','water_fast_fs')]:
 s=re.split(r'\b'+ident+r'\s*=',p.read_text(),maxsplit=1)[1]
 m=re.match(r'\s*((?:"(?:\\.|[^"\\])*"\s*)+);',s)
 assert m,name
 (out/(name+'.frag')).write_text(''.join(ast.literal_eval(t) for t in re.findall(r'"(?:\\.|[^"\\])*"',m[1])))
s=(ui/'src/water-source.h').read_text()
(out/'classic.frag').write_text(s.split('R"MIKEOS_WATER(',1)[1].split(')MIKEOS_WATER"',1)[0])
