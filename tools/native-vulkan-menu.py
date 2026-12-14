#!/usr/bin/env python3
"""Expose independently compiled standalone Vulkan candidates in the existing menus.
Keep all previous choices, save paths, and emulator binaries available."""
import sys
from pathlib import Path
r=Path(sys.argv[1])
def edit(p,a,b):
    p=r/p;s=p.read_text()
    assert s.count(a)==1,(p,a,s.count(a))
    p.write_text(s.replace(a,b,1))
edit('ui/src/settings.cpp','{ "gba", "Game Boy Advance", {','{ "gba", "Game Boy Advance", { { "mgba_vulkan", "mGBA Vulkan (bitmap test)" },')
p=r/'ui/src/settings.cpp';s=p.read_text();a='static bool coreInstalled(const std::string& core)';i=s.index('{',s.index(a))+1;s=s[:i]+'\n        if(core=="mgba_vulkan") return access("/usr/bin/rgds-mgba-vulkan", X_OK)==0;\n'+s[i:];p.write_text(s)
edit('ui/src/settings.cpp','add(N, "nds", "Quick resume",','''if(access("/usr/bin/bananads-vulkan", X_OK)==0) {
            add(N, "nds", "3D graphics API", "Native Vulkan rasterizer (experimental); CPU fallback is retained. Applied next launch.",
                menu, "azeez_ds_vulkan", { "Existing GLES / CPU", "Vulkan" }, { "off", "on" });
            items.back().def = "off";
        }
        add(N, "nds", "Quick resume",''')
edit('ui/src/main.cpp','if(t2native) cmd = "/usr/libexec/banana/run-t2mgba " + shellQuote(rom);','''const bool vkGba = sd.id == "gba" &&
            getConfValue(o.data + "/settings.conf", "core.gba", "t2mgba") == "mgba_vulkan";
        if(t2native) cmd = "/usr/libexec/banana/run-t2mgba " + shellQuote(rom);
        if(vkGba) cmd = "/usr/libexec/banana/run-mgba-vulkan " + shellQuote(rom);''')
edit('ui/src/main.cpp','if(t2native) ra=false;','if(t2native || vkGba) ra=false;')
edit('ui/src/main.cpp','std::string how = t2native ? "run-t2mgba" :','std::string how = vkGba ? "run-mgba-vulkan" : t2native ? "run-t2mgba" :')
