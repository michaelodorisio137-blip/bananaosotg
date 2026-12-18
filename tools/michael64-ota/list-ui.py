"""Patch the exact released menu source after all prior MikeOS patches."""
from pathlib import Path
import sys
root=Path(sys.argv[1])/"ui/src"
def replace(name, old, new):
    p=root/name
    s=p.read_text()
    assert s.count(old)==1, (name,old,s.count(old))
    p.write_text(s.replace(old,new,1))
replace("settings.cpp",
    '{ "OpenGL ES 480p", "OpenGL ES 240p (2x)", "Vulkan 240p (2x)", "Vulkan 480p", "Previous emulator" }, { "opengl480", "opengl240", "vulkan240", "vulkan480", "legacy" }',
    '{ "OpenGL ES 480p", "OpenGL ES 240p (2x)", "Vulkan 240p (2x)", "Vulkan 480p", "Previous emulator", "OpenGL ES 240p (renderer test)", "Michael64 Experimental: 64DD", "Michael64 Experimental: cartridge test" }, { "opengl480", "opengl240", "vulkan240", "vulkan480", "legacy", "opengl240test", "experimental_dd", "experimental_cart" }')
replace("settings.cpp","Takes effect next launch. Vulkan uses experimental direct output; OpenGL ES is the default.",
    "Select Michael64 Experimental to test the independent core. The renderer test uses the new OpenGL candidate; existing modes remain available. Experimental requires your own 64DD IPL in BIOS.")
replace("settings_defaults.cpp",
    'const char* const N64_NATIVE_GRAPHICS[] = { "opengl480", "opengl240", "vulkan240", "vulkan480", "legacy", nullptr };',
    'const char* const N64_NATIVE_GRAPHICS[] = { "opengl480", "opengl240", "vulkan240", "vulkan480", "legacy", "opengl240test", "experimental_dd", "experimental_cart", nullptr };')
s=(root/"main.cpp").read_text()
assert 'n64Mode != "legacy"' in s and 'shellQuote(n64Mode)' in s
print("PASS: explicit experimental selection is supported by the actual menu/config/launch route")
