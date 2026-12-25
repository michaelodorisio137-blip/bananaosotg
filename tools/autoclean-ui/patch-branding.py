from pathlib import Path
import sys
r=Path(sys.argv[1])/'src'
# The renderer IDs remain immutable; display strings reflect the latest names.
p=r/'layout.cpp';s=p.read_text()
for old,new,n in [('"MichaelAdvance"','"Michaelboyadvance"',1),('"MichaelGB"','"michaelboy"',2),('"MasterMichael"','"Michaelsystem"',2)]:
 assert s.count(old)==n,(old,s.count(old))
 s=s.replace(old,new)
p.write_text(s)
p=r/'settings.cpp';s=p.read_text()
assert s.count('MichaelAdvance')==3,s.count('MichaelAdvance')
s=s.replace('MichaelAdvance (standalone)','Michaelboyadvance').replace('MichaelAdvance','Michaelboyadvance')
p.write_text(s)
