from pathlib import Path
import re,sys
p=Path(sys.argv[1]); s=p.read_text()
for k,v in [('rgds_psx_texfilter','nearest'),('rgds_saturn_texfilter','point')]:
 assert not re.search(r'^'+re.escape(k)+r'\s*=',s,re.M)
 if not s.endswith('\n'):s+='\n'
 s+=f'{k} = {v}\n'
p.write_text(s)
