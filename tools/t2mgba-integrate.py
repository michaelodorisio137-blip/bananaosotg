#!/usr/bin/env python3
from pathlib import Path
import sys,shutil,subprocess
mode,root=sys.argv[1],Path(sys.argv[2])
def rep(p,a,b):
    s=p.read_text()
    if s.count(a)!=1:raise SystemExit("T2mGBA anchor: "+str(p)+" "+a)
    p.write_text(s.replace(a,b,1))
if mode=="build":
    shutil.copyfile(Path(__file__).with_name("t2mgba.c"),root/"t2mgba.c")
    shutil.copyfile(Path(__file__).with_name("t2mgba-polygon-raster.h"),root/"az-polygon-raster.h")
    p=root/"CMakeLists.txt"
    a='target_link_libraries(@{BINARY_NAME}_libretro @{AZ_GLES_LIBRARY})'.replace('@','$')
    b='''
    find_path(AZ_SDL_INCLUDE SDL.h PATH_SUFFIXES SDL2 REQUIRED)
    find_library(AZ_SDL_LIBRARY NAMES SDL2 REQUIRED)
    add_executable(t2mgba @{LIBRETRO_CORE_SRC} @{CORE_VFS_SRC} t2mgba.c)
    add_dependencies(t2mgba @{BINARY_NAME}-version-info)
    get_target_property(AZ_NATIVE_DEFS @{BINARY_NAME}_libretro COMPILE_DEFINITIONS)
    list(REMOVE_ITEM AZ_NATIVE_DEFS __LIBRETRO__)
    target_compile_definitions(t2mgba PRIVATE @{AZ_NATIVE_DEFS} BUILD_GLES3)
    target_compile_options(t2mgba PRIVATE @{LIBRETRO_EXTRA_FLAGS})
    target_include_directories(t2mgba PRIVATE @{AZ_SDL_INCLUDE})
    target_link_libraries(t2mgba @{OS_LIB} @{AZ_GLES_LIBRARY} @{AZ_SDL_LIBRARY})
    set_target_properties(t2mgba PROPERTIES C_EXTENSIONS ON)
    install(TARGETS t2mgba RUNTIME DESTINATION bin)
'''.replace('@','$')
    rep(p,a,a+b)
elif mode=="ota":
    p=root/"usr/libexec/banana/run-retroarch"
    a='AZ_SELECTED=$(setting "core.$BANANA_SYSTEM")'
    rep(p,a,a+'''
if [ "$BANANA_SYSTEM" = gba ] && [ "$AZ_SELECTED" = t2mgba ]; then
    exec /usr/libexec/banana/run-t2mgba "$2"
fi''')
    p=root/"usr/libexec/banana/azeez-updated-core-defaults"
    a=r"""printf '%s\n' 'nds_emulator = bananads' 'core.gba = mgba_gles_preview' >> "$tmp" """
    rep(p,a.rstrip(),r"""printf '%s\n' 'nds_emulator = bananads' >> "$tmp"
if [ -x /usr/bin/t2mgba ] && [ ! -e "$D/.t2mgba-default-v2" ]; then
    printf '%s\n' 'core.gba = t2mgba' >> "$tmp"
    touch "$D/.t2mgba-default-v2"
else
    old=$(sed -n '/^ *core\.gba *= */{s///;h};@{x;p}' "$C")
    printf '%s\n' "core.gba = @{old:-mgba_gles_preview}" >> "$tmp"
fi""".replace('@{','$'+'{'))
    native=(root/"usr/libexec/banana/run-t2mgba").read_text()
    assert "run-retroarch" not in native and "fallback" not in native
    assert 'exec /usr/libexec/banana/run-t2mgba "$2"' in p.with_name("run-retroarch").read_text()
    for name in ("run-retroarch","run-t2mgba","azeez-updated-core-defaults"):
        subprocess.run(["sh","-n",str(root/"usr/libexec/banana"/name)],check=True)
else:raise SystemExit("unknown mode")
