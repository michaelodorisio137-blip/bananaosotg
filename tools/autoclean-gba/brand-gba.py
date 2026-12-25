from pathlib import Path
import sys
p=Path(sys.argv[1]);s=p.read_text()
# Only visible title strings. Internal preferences, binary and diagnostic names retain compatibility.
hits=s.count('"MichaelAdvance"')+s.count('"MICHAELADVANCE"')
assert hits, "native menu title anchor missing"
s=s.replace('"MichaelAdvance"','"Michaelboyadvance"').replace('"MICHAELADVANCE"','"Michaelboyadvance"')
s=s.replace('SDL_CreateWindow("T2mGBA",','SDL_CreateWindow("Michaelboyadvance",')
s=s.replace('SDL_CreateWindow("T2mGBA controls",','SDL_CreateWindow("Michaelboyadvance Controls",')
p.write_text(s)
