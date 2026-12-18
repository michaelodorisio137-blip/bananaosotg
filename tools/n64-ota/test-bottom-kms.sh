#!/bin/sh
# Test production SDL/DRM interposition with an injected two-panel KMS graph.
set -eu
cd "$(dirname "$0")"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT HUP INT TERM
cc=${CC:-cc}
includes=${N64_MENU_TEST_INCLUDES:-$(pkg-config --cflags sdl2 libdrm)}
lib=${N64_MENU_TEST_LIBS:--l:libSDL2-2.0.so.0 -l:libdrm.so.2}
flags="-std=gnu11 -Wall -Wextra -Werror"
# Intentional word splitting of compiler flags.
$cc $flags -DAZEEZ_HOST_SDL_NO_X11 -fPIC -shared $includes companion-display.c -Wl,-z,defs $lib -ldl -lm -o "$work/companion.so"
$cc $flags -fPIC -shared $includes test-bottom-kms.c -o "$work/mock-kms.so" -ldl
$cc $flags -fPIC -shared $includes test-bottom-core.c -Wl,-soname,libmupen64plus.so.2 -o "$work/libmupen64plus.so.2" -Wl,-l:libSDL2-2.0.so.0
$cc $flags $includes test-bottom-launch.c -L"$work" -Wl,-rpath,'$ORIGIN' -Wl,-l:mock-kms.so -Wl,-l:libmupen64plus.so.2 -o "$work/launch"
for mode in 0 1 2 3 4; do
    AZEEZ_N64_PAUSE_MENU=1 SDL_KMSDRM_FIRST=DSI-2 LD_PRELOAD="$work/companion.so" "$work/launch" "$mode"
done
