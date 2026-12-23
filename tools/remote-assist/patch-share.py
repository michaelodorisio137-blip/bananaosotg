#!/usr/bin/env python3
"""Prevent private identity directories from ever being exported by SMB."""
from pathlib import Path
import sys
p=Path(sys.argv[1]);s=p.read_text()
old='/*nas.key/'
assert s.count(old)==1
p.write_text(s.replace(old,old+'*mikeos-assist-private/*mikeos-assist-private-*/plaza.key/'))

result=p.read_text()
assert '/*mikeos-assist-private/' in result and '/*mikeos-assist-private-*' in result and '/plaza.key/' in result
assert result.replace('*mikeos-assist-private/*mikeos-assist-private-*/plaza.key/', '', 1)==s
print('PASS: only private assistance identities and Plaza key newly vetoed')
