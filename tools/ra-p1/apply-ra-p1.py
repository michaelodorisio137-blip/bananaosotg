#!/usr/bin/env python3
"""Enable session-only physical Port 2 mirroring in RetroArch v1.22.2."""
from pathlib import Path
import sys
p=Path(sys.argv[1])/"input/input_driver.c"
s=p.read_text()
a="   unsigned port_map_index[MAX_USERS] = {0};"
b="      unsigned remap_port = settings->uints.input_remap_ports[i];"
assert s.count(a)==1 and s.count(b)==1
p.write_text("#include <stdlib.h>\n"+s.replace(a,a+"""
   const char *mirror = getenv("MIKEOS_RA_EXTERNAL_P1");
   const bool mirror_p1 = mirror && mirror[0] == '1' && mirror[1] == '\\0'
      && settings->uints.input_max_users > 1
      && settings->uints.input_joypad_index[0] != settings->uints.input_joypad_index[1]
      && settings->uints.input_remap_ports[0] == 0;
""".rstrip()).replace(b,b+"""

      /* Change only the derived dispatch map, not the stored .rmp or binds.
       * Existing custom destinations take precedence over the mirror. */
      if (mirror_p1 && i == 1 && remap_port == 1)
         remap_port = 0;"""))
