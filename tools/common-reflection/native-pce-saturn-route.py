from pathlib import Path
import sys
p=Path(sys.argv[1]);s=p.read_text()
a='snes:bananasnes_libretro.so|psx:pcsx_rearmed_libretro.so|n64:mupen64plus_next_libretro.so)'
assert s.count(a)==1
s=s.replace(a,a[:-1]+'|pcengine:mednafen_pce_fast_libretro.so|ngpc:mednafen_ngp_libretro.so)',1)
anchor='if [ "$AZ_FIXED_INTEGER" = 1 ]; then'
assert s.count(anchor)==1
block='''# Keep Saturn explicit high-resolution options unchanged. For the core's
# native/default 240p mode, use square pixels and underscale (never smart crop).
# PCE's checked renderer emits real 320x240 for normal dotclock and retains
# native larger-dotclock output; no renderer, guest resolution or clock change.
AZ_VIEWPORT_NATIVE=0
case "$BANANA_SYSTEM:${CORE##*/}" in
    pcengine:mednafen_pce_fast_libretro.so|ngpc:mednafen_ngp_libretro.so)
        AZ_VIEWPORT_NATIVE=1 ;;
    saturn:yabasanshiro_libretro.so)
        az_sat_mode=240p
        az_sat_opts=/data/retroarch/config/YabaSanshiro
        az_sat_game=${ROM##*/}; az_sat_game=${az_sat_game%.*}
        az_sat_parent=${ROM%/*}; az_sat_parent=${az_sat_parent##*/}
        for az_sat_file in /data/retroarch/retroarch-core-options.cfg "$az_sat_opts/YabaSanshiro.opt" "$az_sat_opts/$az_sat_parent.opt" "$az_sat_opts/$az_sat_game.opt"; do
            [ -f "$az_sat_file" ] || continue
            az_sat_v=$(sed -n 's/^[[:space:]]*yabasanshiro_resolution_mode[[:space:]]*=[[:space:]]*"\\([^"]*\\)".*/\\1/p' "$az_sat_file" | tail -n 1)
            [ -z "$az_sat_v" ] || az_sat_mode=$az_sat_v
        done
        case "$az_sat_mode" in 240p|original) AZ_VIEWPORT_NATIVE=1 ;; esac
        ;;
esac
if [ "$AZ_VIEWPORT_NATIVE" = 1 ]; then
    cat >> "$AZ_FAST" <<'AZ_NATIVE_UNDERSCALE'
video_scale_integer = "true"
video_scale_integer_scaling = "0"
aspect_ratio_index = "21"
video_viewport_bias_x = "0.500000"
video_viewport_bias_y = "0.500000"
video_smooth = "false"
AZ_NATIVE_UNDERSCALE
fi
'''
s=s.replace(anchor,block+anchor,1);p.write_text(s)
