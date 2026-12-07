#!/usr/bin/env python3
"""Isolate GPU-required core launches from shared RetroArch settings."""
from pathlib import Path
import re, sys, subprocess
root=Path(sys.argv[1])
p=root/"usr/libexec/banana/run-retroarch"
s=p.read_text()
def rep(a,b):
    global s
    if b in s: return
    if s.count(a)!=1: raise SystemExit("GPU launcher anchor mismatch: "+repr(a))
    s=s.replace(a,b,1)
# A stale or absent menu system id must not send hardware cores to BananaFront.
rep("case $BANANA_SYSTEM in\nn64|psx|saturn|psp|\"\") ;;",
    """# Azeez GPU-only launch routing
case "$1" in
    yabasanshiro) BANANA_SYSTEM=saturn ;;
    ppsspp|ppsspp_azeez) BANANA_SYSTEM=psp ;;
    vboycolor|mednafen_vb) BANANA_SYSTEM=virtualboy ;;
esac
export BANANA_SYSTEM
AZ_SELECTED=$(setting "core.$BANANA_SYSTEM")
case "$AZ_SELECTED" in ""|auto|*[!A-Za-z0-9_+.-]*) AZ_SELECTED= ;; esac
AZ_CHOSEN=
if [ -n "$AZ_SELECTED" ]; then
    for d in /data/retroarch/cores /usr/lib/libretro; do
        [ -s "$d/${AZ_SELECTED}_libretro.so" ] && { AZ_CHOSEN="$d/${AZ_SELECTED}_libretro.so"; break; }
    done
fi
# Explicit downloaded and unclassified cores use RetroArch; its core negotiates the graphics API.
AZ_OTHER=0
case "$AZ_SELECTED" in
    ""|gpsp|mgba|mgba_integer|mgba_expanded|gambatte|fceumm|snes9x|bananasnes|genesis_plus_gx_wide|picodrive|mednafen_vb|vboycolor|pcsx_rearmed|mupen64plus_next) ;;
    *) [ -z "$AZ_CHOSEN" ] || AZ_OTHER=1 ;;
esac
case "$AZ_CHOSEN" in /data/retroarch/cores/*) AZ_OTHER=1 ;; esac
AZ_GBA_GPU=0
if [ "$BANANA_SYSTEM" = gba ] && [ -s /usr/lib/libretro/mgba_gles_preview_libretro.so ]; then
    if [ "$AZ_SELECTED" = mgba_gles_preview ] || { [ -z "$AZ_CHOSEN" ] && { [ -f /data/banana/gba-gpu.enable ] || [ -f /data/banana/gba-3d-trace.enable ]; }; }; then
        AZ_GBA_GPU=1
    fi
fi
case "$BANANA_SYSTEM:$AZ_GBA_GPU:$AZ_OTHER" in
n64:*|psx:*|saturn:*|psp:*|virtualboy:*|:*|gba:1:*|*:*:1) ;;""")
# Explicitly select the packaged GPU cores; preserve downloaded alternative if
# the Saturn core is absent. Do not alter unrelated core settings.
rep('[ -f "$CORE" ] || { echo "no core $1" >&2; exit 1; }',
    """# Azeez packaged GPU core resolution (defaults only)
if [ -z "$AZ_CHOSEN" ]; then
case "$BANANA_SYSTEM" in
    saturn)
        for d in /usr/lib/libretro /data/retroarch/cores; do
            [ -s "$d/yabasanshiro_libretro.so" ] && { CORE="$d/yabasanshiro_libretro.so"; break; }
        done ;;
    psp)
        [ -s /usr/lib/libretro/ppsspp_azeez_libretro.so ] && CORE=/usr/lib/libretro/ppsspp_azeez_libretro.so ;;
    virtualboy)
        [ -s /usr/lib/libretro/mednafen_vb_libretro.so ] && CORE=/usr/lib/libretro/mednafen_vb_libretro.so ;;
esac
else
    CORE="$AZ_CHOSEN"
fi
[ "$AZ_GBA_GPU" = 1 ] && CORE=/usr/lib/libretro/mgba_gles_preview_libretro.so
[ -f "$CORE" ] || { echo "no core $1" >&2; exit 1; }""")
rep('CFG=/data/retroarch/retroarch.cfg', '''# Honor an explicit installed core after Native Integer routing.
[ -z "$AZ_CHOSEN" ] || CORE="$AZ_CHOSEN"
if [ "$AZ_GBA_GPU" = 1 ]; then
    CORE=/usr/lib/libretro/mgba_gles_preview_libretro.so
fi
if [ "$BANANA_SYSTEM" = virtualboy ] && [ "${CORE##*/}" = mednafen_vb_libretro.so ]; then
    export AZEEZ_EXPANDED_VIEWPORT=1
fi
CFG=/data/retroarch/retroarch.cfg''')
rep("BKEYS='^(video_shader_enable|video_smooth|",
    "BKEYS='^(video_driver|video_context_driver|video_threaded|video_max_swapchain_images|crt_switch_resolution|auto_overrides_enable|system_directory|video_shader_enable|video_smooth|")
# Enforce the same threaded-video policy in the default and existing configs.
template=root/"etc/banana/retroarch.cfg"
tc=template.read_text()
tc=re.sub(r'(?m)^[ \t]*video_threaded[ \t]*=.*\n?', '', tc)
template.write_text(tc.rstrip()+"\nvideo_threaded = \"true\"\n")
rep("# anything RetroArch keeps that retroarch.cfg doesn't place", r'''# AzeezOS: keep RetroArch threaded video enabled across launches and exits.
az_threaded_cfg() {
    [ -f "$1" ] || return 0
    if [ "$(grep -Ec '^[[:space:]]*video_threaded[[:space:]]*=' "$1" || :)" = 1 ] &&
       grep -qxF 'video_threaded = "true"' "$1"; then return 0; fi
    sed -i -E '/^[[:space:]]*video_threaded[[:space:]]*=/d' "$1" &&
        printf '%s\n' 'video_threaded = "true"' >> "$1"
}
az_threaded_cfg "$CFG" || exit 1
# Preserve every unrelated core/game override setting.
if [ -d /data/retroarch/config ]; then
    find /data/retroarch/config -type f -name '*.cfg' | while IFS= read -r az_cfg; do
        if grep -Eq '^[[:space:]]*video_threaded[[:space:]]*=' "$az_cfg"; then
            az_threaded_cfg "$az_cfg" || exit 1
        fi
    done || exit 1
fi
# anything RetroArch keeps that retroarch.cfg doesn't place''')
rep('sync    # (the slot, save folder and hotkeys are back on the card before the menu returns)',
    'az_threaded_cfg "$CFG" || echo "AzeezOS: could not persist threaded video" >&2\nsync    # (the slot, save folder and hotkeys are back on the card before the menu returns)')
anchor="# anything RetroArch keeps that retroarch.cfg doesn't place"
rep(anchor, """# Azeez GPU session settings. Reuse the existing crash-safe config backup.
# No changes to the user's global driver, CRT, or integer-scaling preferences.
if [ "$BANANA_SYSTEM" = virtualboy ] && [ "${CORE##*/}" = mednafen_vb_libretro.so ]; then
    if [ -z "$BA" ]; then
        grep -E "$BKEYS" "$CFG" > "$BKEEP.new" || :
        mv "$BKEEP.new" "$BKEEP" && sync
    fi
    cat > "$BCFG" <<'AZ_VB'
video_shader_enable = "false"
video_smooth = "false"
video_scale_integer = "true"
aspect_ratio_index = "21"
video_viewport_bias_x = "0.500000"
video_viewport_bias_y = "0.500000"
input_overlay_enable = "false"
AZ_VB
    BA="|$BCFG"
fi
case "$BANANA_SYSTEM:$AZ_GBA_GPU:$AZ_OTHER" in
saturn:*|psp:*|gba:1:*|*:*:1)
    if [ -z "$BA" ]; then
        grep -E "$BKEYS" "$CFG" > "$BKEEP.new" || :
        mv "$BKEEP.new" "$BKEEP" && sync
        : > "$BCFG"
    fi
    cat > "$BCFG" <<'AZ_GPU'
video_driver = "gl"
video_context_driver = "kms"
video_threaded = "true"
video_max_swapchain_images = "3"
crt_switch_resolution = "0"
auto_overrides_enable = "false"
video_shader_enable = "false"
video_smooth = "false"
video_scale_integer = "false"
aspect_ratio_index = "0"
input_overlay_enable = "false"
AZ_GPU
    if [ "$BANANA_SYSTEM" = saturn ]; then
        # Locate the required BIOS without altering user's configured files.
        BIOSDIR=$(setting bios_folder)
        [ -d "$BIOSDIR" ] || BIOSDIR=$(sed -n 's/^system_directory = "\\(.*\\)"/\\1/p' "$CFG" | tail -n 1)
        AZ_SATURN_BIOS=
        SDROM=$(cat /run/banana/sd2/roms 2>/dev/null || :)
        ROMDIR=$(dirname "$2")
        for d in "$BIOSDIR" /data/bios /data/bios/saturn /data/bios/Saturn /data/retroarch/system /data/retroarch/system/saturn "$ROMDIR" "$ROMDIR/bios" "${ROMDIR%/*}/bios" "${SDROM%/roms}/bios" "${SDROM%/roms}/bios/saturn"; do
            [ -n "$d" ] && [ -d "$d" ] || continue
            for f in "$d"/*; do
                [ -f "$f" ] || continue
                n=$(basename "$f" | tr '[:upper:]' '[:lower:]')
                case "$n" in saturn_bios.bin|sega_101.bin|mpr-17933.bin) ;; *) continue ;; esac
                [ "$(wc -c < "$f")" -eq 524288 ] || continue
                mkdir -p /run/banana/saturn-bios
                rm -f /run/banana/saturn-bios/saturn_bios.bin /run/banana/saturn-bios/sega_101.bin /run/banana/saturn-bios/mpr-17933.bin
                ln -s "$f" "/run/banana/saturn-bios/$n" || continue
                AZ_SATURN_BIOS="$f"
                printf 'system_directory = "/run/banana/saturn-bios"\\n' >> "$BCFG"
                break 2
            done
        done
        if [ -z "$AZ_SATURN_BIOS" ]; then
            echo "Azeez Saturn: no recognized 512 KiB BIOS found" >&2
        fi
    fi
    BA="|$BCFG"
    echo "Azeez GPU session: $BANANA_SYSTEM $CORE, GL/KMS" >&2
    ;;
esac
# Native 240p/480p N64 sessions retain the upstream three-buffer pipeline.
if [ "$BANANA_SYSTEM" = n64 ] && [ "${CORE##*/}" = mupen64plus_next_libretro.so ]; then
    if [ -z "$BA" ]; then
        grep -E "$BKEYS" "$CFG" > "$BKEEP.new" || :
        mv "$BKEEP.new" "$BKEEP" && sync
        : > "$BCFG"
    fi
    printf '%s\\n' 'video_max_swapchain_images = "3"' 'video_threaded = "true"' 'crt_switch_resolution = "0"' >> "$BCFG"
    BA="|$BCFG"
fi
# Shared system directory for every RetroArch core.
AZ_BIOS=$(setting bios_folder)
if [ -n "$AZ_BIOS" ]; then
    if [ ! -d "$AZ_BIOS" ]; then
        echo "Azeez BIOS folder unavailable: $AZ_BIOS; using /data/bios" >&2
        AZ_BIOS=/data/bios
    fi
    if [ "$BANANA_SYSTEM" != saturn ] || [ -z "$AZ_SATURN_BIOS" ]; then
        if [ -z "$BA" ]; then
            grep -E "$BKEYS" "$CFG" > "$BKEEP.new" || :
            mv "$BKEEP.new" "$BKEEP" && sync
            : > "$BCFG"
        fi
        printf 'system_directory = "%s"\\n' "$AZ_BIOS" >> "$BCFG"
        BA="|$BCFG"
    fi
fi
"""+anchor)
# Existing card-specific systems.conf overrides may be stale. The new default
# launch path is verified; do not overwrite user's custom systems.conf.
for system,core in (("saturn","yabasanshiro"),("psp","ppsspp_azeez")):
    f=root/"usr/lib/libretro"/(core+"_libretro.so")
    if not f.is_file() or f.stat().st_size==0: raise SystemExit("Missing "+str(f))
    conf=(root/"etc/banana/systems.conf").read_text()
    m=re.search(r"(?m)^\["+system+r"\]\n((?:(?!^\[)[\s\S])*)",conf)
    if not m or ("run = /usr/libexec/banana/run-retroarch "+core+" %ROM%") not in m[1]:
        raise SystemExit("Missing or incorrect menu launcher: "+system)
# Retain diagnostics locally for GPU launches (including early failures).
rep('MON=$(sed -n', r'''AZ_GPU_LOG=
case "$BANANA_SYSTEM:$AZ_GBA_GPU" in
saturn:*|psp:*|gba:1)
    mkdir -p /data/banana/launch-logs /run/banana
    AZ_GPU_LOG=/data/banana/launch-logs/$BANANA_SYSTEM.log
    rm -f /run/banana/retroarch.log
    printf '%s\n' "core=$CORE" "system=$BANANA_SYSTEM" > "$AZ_GPU_LOG"
    if [ "$BANANA_SYSTEM" = saturn ]; then
        grep '^system_directory = ' "$CFG" >> "$AZ_GPU_LOG" || :
        grep '^system_directory = ' "$BCFG" >> "$AZ_GPU_LOG" || :
        printf 'bios=%s\n' "${AZ_SATURN_BIOS:-NOT FOUND}" >> "$AZ_GPU_LOG"
        for bios in saturn_bios.bin sega_101.bin mpr-17933.bin; do
            [ ! -f "/data/bios/$bios" ] || ls -l "/data/bios/$bios" >> "$AZ_GPU_LOG"
        done
    fi
    ;;
esac
MON=$(sed -n''')
rep('    retroarch --config $CFG --appendconfig "$L|$RA$RBA$BA" -L "$CORE" "$2" < $FIFO &',
    '''    if [ -n "$AZ_GPU_LOG" ]; then
        retroarch --config $CFG --appendconfig "$L|$RA$RBA$BA" --verbose --log-file /run/banana/retroarch.log -L "$CORE" "$2" < $FIFO >> "$AZ_GPU_LOG" 2>&1 &
    else
        retroarch --config $CFG --appendconfig "$L|$RA$RBA$BA" -L "$CORE" "$2" < $FIFO &
    fi''')
rep('/usr/libexec/banana/ra-secrets scrub; rm -f $RA', r'''if [ -n "$AZ_GPU_LOG" ]; then
    [ ! -f /run/banana/retroarch.log ] || tail -c 262144 /run/banana/retroarch.log >> "$AZ_GPU_LOG"
    printf 'exit=%s\n' "$S" >> "$AZ_GPU_LOG"
fi
/usr/libexec/banana/ra-secrets scrub; rm -f $RA''')
# The performance config is appended LAST on both lease and standalone paths.
# Keep the user's unrelated core overrides, but prevent saved latency settings
# from defeating throughput at the next launch.
rep('MON=$(sed -n', r'''# Azeez sustained-throughput session
AZ_FAST=/run/banana/retroarch-performance.cfg
mkdir -p /run/banana
cat > "$AZ_FAST" <<'AZ_FAST_CFG'
video_threaded = "true"
video_max_swapchain_images = "3"
video_hard_sync = "false"
video_frame_delay = "0"
video_frame_delay_auto = "false"
run_ahead_enabled = "false"
preemptive_frames_enable = "false"
rewind_enable = "false"
crt_switch_resolution = "0"
AZ_FAST_CFG
az_fast_keys='^(video_threaded|video_max_swapchain_images|video_hard_sync|video_frame_delay|video_frame_delay_auto|run_ahead_enabled|preemptive_frames_enable|rewind_enable|crt_switch_resolution)[[:space:]]*='
if [ -d /data/retroarch/config ]; then
    find /data/retroarch/config -type f -name '*.cfg' | while IFS= read -r az_cfg; do
        if grep -Eq "$az_fast_keys" "$az_cfg"; then
            # Replace only explicitly present performance keys; retain every other override.
            while IFS= read -r az_line; do
                az_key=${az_line%% *}
                if grep -Eq "^[[:space:]]*$az_key[[:space:]]*=" "$az_cfg"; then
                    sed -i -E "/^[[:space:]]*$az_key[[:space:]]*=/d" "$az_cfg"
                    printf '%s\n' "$az_line" >> "$az_cfg"
                fi
            done < "$AZ_FAST"
        fi
    done
fi
if [ "$BANANA_SYSTEM" = saturn ] && [ "${CORE##*/}" = yabasanshiro_libretro.so ]; then
    # The pinned YabaSanshiro requires a real BIOS even in HLE mode.
    # Keep other emulators' threaded-video settings untouched.
    if [ -z "$AZ_SATURN_BIOS" ]; then
        printf '%s\n' 'Saturn: real 512 KiB BIOS required; select BIOS folder in System settings.' >> "$AZ_GPU_LOG"
        exit 1
    fi
    AZ_SATOPT=/data/retroarch/config/YabaSanshiro
    mkdir -p "$AZ_SATOPT"
    az_sat_opt() {
        [ -f "$1" ] || touch "$1"
        sed -i '/^[[:space:]]*yabasanshiro_force_hle_bios[[:space:]]*=/d' "$1"
        printf '%s\n' 'yabasanshiro_force_hle_bios = "disabled"' >> "$1"
    }
    az_sat_opt "$AZ_SATOPT/YabaSanshiro.opt"
    find "$AZ_SATOPT" -type f -name '*.opt' | while IFS= read -r az_opt; do az_sat_opt "$az_opt"; done
    # Native Saturn raster avoids 2x/4x GPU fill cost; panel output remains 4:3.
    # RBG compute offloads rotation layers to GLES 3.1; CPU fallback remains selectable.
    AZ_SAT_COMPUTE=enabled
    [ ! -f /data/banana/saturn-cpu-rbg.enable ] || AZ_SAT_COMPUTE=disabled
    az_sat_perf_opt() {
        [ -f "$1" ] || touch "$1"
        AZ_SAT_RES=$(sed -n 's/^[[:space:]]*yabasanshiro_resolution_mode[[:space:]]*=[[:space:]]*"\([^"]*\)".*/\1/p' "$1" | tail -n 1)
        case "$AZ_SAT_RES" in 480p|2x) AZ_SAT_RES=480p ;; *) AZ_SAT_RES=240p ;; esac
        sed -i -E '/^[[:space:]]*yabasanshiro_(frameskip|sh2coretype|resolution_mode|rbg_resolution_mode|rbg_use_compute_shader)[[:space:]]*=/d' "$1"
        printf '%s\n' 'yabasanshiro_frameskip = "disabled"' 'yabasanshiro_sh2coretype = "dynarec"' "yabasanshiro_resolution_mode = \"$AZ_SAT_RES\"" 'yabasanshiro_rbg_resolution_mode = "original"' "yabasanshiro_rbg_use_compute_shader = \"$AZ_SAT_COMPUTE\"" >> "$1"
    }
    az_sat_perf_opt "$AZ_SATOPT/YabaSanshiro.opt"
    find "$AZ_SATOPT" -type f -name '*.opt' | while IFS= read -r az_opt; do az_sat_perf_opt "$az_opt"; done
    printf '%s\n' "Saturn native raster / dynarec / no frameskip / RBG compute=$AZ_SAT_COMPUTE" >> "$AZ_GPU_LOG"
    printf '%s\n' 'savestate_auto_load = "false"' 'video_shared_context = "false"' >> "$AZ_FAST"
    if [ -f /data/banana/saturn-unthreaded-test.enable ]; then
        sed -i 's/^video_threaded = "true"/video_threaded = "false"/' "$AZ_FAST"
    fi
    printf '%s\n' 'Saturn: GLES hardware context, clean boot, real BIOS' >> "$AZ_GPU_LOG"
fi
if [ "${CORE##*/}" = mupen64plus_next_libretro.so ]; then
    AZ_OPT=/data/retroarch/config/Mupen64Plus-Next
    mkdir -p "$AZ_OPT"
    az_n64_thread() {
        [ -f "$1" ] || touch "$1"
        if ! grep -qxF 'mupen64plus-ThreadedRenderer = "True"' "$1"; then
            sed -i '/^[[:space:]]*mupen64plus-ThreadedRenderer[[:space:]]*=/d' "$1"
            printf '%s\n' 'mupen64plus-ThreadedRenderer = "True"' >> "$1"
        fi
    }
    az_n64_thread "$AZ_OPT/Mupen64Plus-Next.opt"
    find "$AZ_OPT" -type f -name '*.opt' | while IFS= read -r az_opt; do az_n64_thread "$az_opt"; done
fi
/usr/bin/banana-perf performance
/usr/libexec/banana/azeez-perf-snapshot "$BANANA_SYSTEM" "$CORE"
MON=$(sed -n''')
s=s.replace('--appendconfig "$L|$RA$RBA$BA"', '--appendconfig "$L|$RA$RBA$BA|$AZ_FAST"')
# Also support the leased path if the baseline uses the original order.
s=s.replace('--appendconfig "$L|$RA$BA$RBA"', '--appendconfig "$L|$RA$BA$RBA|$AZ_FAST"')
assert s.count('|$AZ_FAST"') >= 2
# Saturn must see the actual session BIOS directory and GPU error log in both DRM paths.
s=s.replace('    LD_PRELOAD=/usr/lib/banana/banana-leaseshim.so retroarch', '    [ -z "$AZ_GPU_LOG" ] || printf "%s\\\\n" "DRM leased launch" >> "$AZ_GPU_LOG"\n    LD_PRELOAD=/usr/lib/banana/banana-leaseshim.so retroarch',1)
p.write_text(s)
# On each installed OTA version, select the bundled revised DS/GBA emulators
# once before the UI reads settings. Subsequent user choices are respected.
migration=root/"usr/libexec/banana/azeez-updated-core-defaults"
migration.write_text(r'''#!/bin/sh
set -eu
D=/data/banana
C=$D/settings.conf
M=$D/.azeez-core-defaults-version
V=$(cat /etc/banana/version)
[ -n "$V" ] || exit 1
[ "$(cat "$M" 2>/dev/null || :)" != "$V" ] || exit 0
[ -s /usr/bin/bananads ] && [ -s /usr/lib/libretro/mgba_gles_preview_libretro.so ] || exit 0
mkdir -p "$D"
[ -f "$C" ] || cp /etc/banana/settings.conf "$C"
tmp=$(mktemp "$D/.core-defaults.XXXXXX")
trap 'rm -f "$tmp"' EXIT HUP INT TERM
# Preserve all unrelated settings and per-game overrides.
awk '!/^[ \t]*(nds_emulator|core[.]gba)[ \t]*=/' "$C" > "$tmp"
printf '%s\n' 'nds_emulator = bananads' 'core.gba = mgba_gles_preview' >> "$tmp"
# Select the color-capable core on its first OTA. Keep later user selections.
gb_marker=$D/.gb-reference-core-v1
gb_migrate=0
if [ ! -f "$gb_marker" ] && [ -s /usr/lib/libretro/mgba_integer_libretro.so ]; then
    awk '!/^[ \t]*core[.]gbc?[ \t]*=/' "$tmp" > "$tmp.new"
    printf '%s\n' 'core.gb = mgba_integer' 'core.gbc = mgba_integer' >> "$tmp.new"
    mv "$tmp.new" "$tmp"
    gb_migrate=1
fi
# Select the newly packaged revised SNES and PS1 cores once per OTA.
for spec in nes:fceumm snes:bananasnes psx:pcsx_rearmed n64:mupen64plus_next psp:ppsspp_azeez saturn:yabasanshiro genesis:genesis_plus_gx_wide; do
    sys=${spec%:*}; core=${spec#*:}
    if [ -s "/usr/lib/libretro/${core}_libretro.so" ]; then
        awk -F= -v key="core.$sys" '{ k=$1; gsub(/^[ \t]+|[ \t]+$/, "", k); if(k != key) print }' "$tmp" > "$tmp.new"
        printf '%s\n' "core.$sys = $core" >> "$tmp.new"
        mv "$tmp.new" "$tmp"
    fi
done
# Restore the expanded core as default; color remains selectable until it supports the viewport.
if [ -s /usr/lib/libretro/mednafen_vb_libretro.so ]; then
    awk '!/^[ \t]*core[.]virtualboy[ \t]*=/' "$tmp" > "$tmp.vb"
    printf '%s\n' 'core.virtualboy = mednafen_vb' >> "$tmp.vb"
    mv "$tmp.vb" "$tmp"
fi
chmod 0644 "$tmp"
mv "$tmp" "$C"
if [ "$gb_migrate" = 1 ]; then touch "$gb_marker"; fi
printf '%s\n' "$V" > "$M.new"
mv "$M.new" "$M"
sync
echo "AzeezOS $V: selected updated DS and GBA renderers"
''')
migration.chmod(0o755)
session=root/"usr/bin/banana-ui-session"
ss=session.read_text()
a="exec /usr/bin/banana-ui"
if ss.count(a)!=1: raise SystemExit("UI startup anchor mismatch")
ss=ss.replace(a,'/usr/libexec/banana/azeez-updated-core-defaults >> "$LOG" 2>&1 || :\n'+a)
session.write_text(ss)
subprocess.run(["sh","-n",str(migration)],check=True)
subprocess.run(["sh","-n",str(session)],check=True)
bf=root/"usr/libexec/banana/run-bananafront"
bs=bf.read_text()
a="CFG=/data/retroarch/retroarch.cfg"
assert bs.count(a)==1
bs=bs.replace(a,r'''# An explicit installed choice outranks automatic native-integer substitutions.
AZ_SELECTED=$(setting "core.$BANANA_SYSTEM")
case "$AZ_SELECTED" in ""|auto|*[!A-Za-z0-9_+.-]*) ;;
*) for d in /data/retroarch/cores /usr/lib/libretro; do
    [ -s "$d/${AZ_SELECTED}_libretro.so" ] && { CORE="$d/${AZ_SELECTED}_libretro.so"; break; }
done ;;
esac
CFG=/data/retroarch/retroarch.cfg'''.replace("\\$", "$"),1)
a='set -- --system "${BANANA_SYSTEM:-}" --config /data/retroarch/config "$CORE" "$ROM"'
assert bs.count(a)==1
bs=bs.replace(a,a+'''
AZ_BIOS=$(setting bios_folder)
[ -d "$AZ_BIOS" ] || AZ_BIOS=/data/bios
set -- --bios "$AZ_BIOS" "$@"''',1)
bf.write_text(bs)
bd=root/"usr/libexec/banana/run-bananads"
ds=bd.read_text()
a="BANANADS_BIOS=/data/bios"
assert ds.count(a)==1
ds=ds.replace(a,a+'''
AZ_BIOS=$(sed -n '/^ *bios_folder *= */{s///;h};${x;p}' /data/banana/settings.conf 2>/dev/null)
[ -d "$AZ_BIOS" ] && export BANANADS_BIOS="$AZ_BIOS"
''',1)
bd.write_text(ds)
subprocess.run(["sh","-n",str(bd)],check=True)
subprocess.run(["sh","-n",str(bf)],check=True)
subprocess.run(["sh","-n",str(p)],check=True)
# Apply the same stock clock profile immediately before each emulator launch.
# Read back actual clocks and thermal caps without overriding thermal protection.
snapshot=root/"usr/libexec/banana/azeez-perf-snapshot"
snapshot.write_text(r'''#!/bin/sh
mkdir -p /data/banana/launch-logs
case "$1" in ''|*[!a-zA-Z0-9_-]*) S=unknown ;; *) S=$1 ;; esac
{
    printf 'system=%s\ncore=%s\n' "$S" "$2"
    for p in /sys/devices/system/cpu/cpufreq/policy* /sys/class/devfreq/*.gpu; do
        [ -d "$p" ] || continue
        for k in scaling_governor scaling_min_freq scaling_max_freq scaling_cur_freq cpuinfo_max_freq governor min_freq max_freq cur_freq; do
            [ -r "$p/$k" ] && printf '%s/%s=%s\n' "$p" "$k" "$(cat "$p/$k")"
        done
    done
    for p in /sys/class/thermal/thermal_zone*; do
        [ -r "$p/temp" ] && printf '%s=%s\n' "$(cat "$p/type")" "$(cat "$p/temp")"
    done
} > "/data/banana/launch-logs/$S-performance.log" 2>/dev/null
exit 0
''')
snapshot.chmod(0o755)
ds=bd.read_text()
a='exec /usr/bin/bananads "$ROM"'
assert ds.count(a)==1
ds=ds.replace(a,'''# Throughput-first DS settings; preserve the chosen 3D resolution and texture filter.
export BANANADS_CPUGOV=off BANANADS_JIT=on BANANADS_RENDER_2D_THREAD=on
export BANANADS_RENDER_2D_FAST=on BANANADS_RENDER_2D_FENCE_WAIT=block
export BANANADS_KMS_LOWLAT=off BANANADS_RUNAHEAD=0
/usr/bin/banana-perf performance
/usr/libexec/banana/azeez-perf-snapshot nds /usr/bin/bananads
'''+a,1)
bd.write_text(ds)
# BananaFront is not RetroArch: retain its existing renderer, clocks and sharpness.
bs=bf.read_text()
a='set -- --system "${BANANA_SYSTEM:-}" --config /data/retroarch/config "$CORE" "$ROM"'
assert bs.count(a)==1
bs=bs.replace(a,'''/usr/bin/banana-perf performance
/usr/libexec/banana/azeez-perf-snapshot "$BANANA_SYSTEM" "$CORE"
'''+a,1)
bf.write_text(bs)
for x in (snapshot,bd,bf,p):
    subprocess.run(["sh","-n",str(x)],check=True)
print("PASS: sustained-throughput launch policy and clock snapshots")
print("PASS: Saturn and PSP GPU launcher isolation, packaged core and menu checks")

# Locked integer presentation for the bundled SNES, N64 and PS1 paths.
# Leave explicitly selected alternative cores and all unrelated systems alone.
s=p.read_text()
a='CFG=/data/retroarch/retroarch.cfg'
assert s.count(a)==1
s=s.replace(a,'''AZ_FIXED_INTEGER=0
case "$BANANA_SYSTEM:${CORE##*/}" in
    snes:bananasnes_libretro.so|psx:pcsx_rearmed_libretro.so|n64:mupen64plus_next_libretro.so)
        export AZEEZ_EXPANDED_VIEWPORT=1
        AZ_FIXED_INTEGER=1 ;;
esac
'''+a,1)
a='az_fast_keys='
i=s.index(a)
s=s[:i]+'''if [ "$AZ_FIXED_INTEGER" = 1 ]; then
    cat >> "$AZ_FAST" <<'AZ_FIXED'
video_scale_integer = "true"
aspect_ratio_index = "21"
video_smooth = "false"
video_shader_enable = "false"
video_viewport_bias_x = "0.500000"
video_viewport_bias_y = "0.500000"
auto_overrides_enable = "false"
input_overlay_enable = "false"
AZ_FIXED
fi
'''+s[i:]
p.write_text(s)
bs=bf.read_text()
a='CFG=/data/retroarch/retroarch.cfg'
assert bs.count(a)==1
bs=bs.replace(a,'''AZ_SNES_FIXED=0
if [ "$BANANA_SYSTEM" = snes ] && [ "${CORE##*/}" = bananasnes_libretro.so ]; then
    export AZEEZ_EXPANDED_VIEWPORT=1 BANANAFRONT_BORDER=off BANANAFRONT_PLANE_SCALE=0
    AZ_SNES_FIXED=1
fi
'''+a,1)
a='[ -n "$SH" ] && [ -d /usr/lib/superdrastic/shaders ]'
assert bs.count(a)==1
bs=bs.replace(a,'[ "$AZ_SNES_FIXED" != 1 ] || SH=\n'+a,1)
a='then'
# Use the already-existing integer branch even if old global toggle is off.
lines=bs.splitlines(keepends=True)
hits=[i for i,line in enumerate(lines) if 'ra_cfg video_scale_integer' in line and 'then' in line]
if len(hits)==1:
    i=hits[0]
    lines[i]=lines[i].replace('if ', 'if [ "$AZ_SNES_FIXED" = 1 ] || ',1)
else:
    hits=[i for i,line in enumerate(lines) if 'ra_cfg video_scale_integer' in line and '--scale integer' in line]
    if len(hits)!=1: raise SystemExit("SNES integer launch anchor mismatch")
    i=hits[0]
    lines[i]='if [ "$AZ_SNES_FIXED" = 1 ]; then set -- --scale integer "$@"; else\n'+lines[i]+'fi\n'
bf.write_text(''.join(lines))
for f in (p,bf): subprocess.run(["sh","-n",str(f)],check=True)
print("PASS: SNES, N64 and PS1 fixed integer launch policy")
