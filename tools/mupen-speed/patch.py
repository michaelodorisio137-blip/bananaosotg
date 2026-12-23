from pathlib import Path
import hashlib,sys
p=Path(sys.argv[1])
s=p.read_text()
old='''if [ "${CORE##*/}" = mupen64plus_next_libretro.so ]; then
    AZ_OPT=/data/retroarch/config/Mupen64Plus-Next
    mkdir -p "$AZ_OPT"
    az_n64_thread() {
        [ -f "$1" ] || touch "$1"
        if ! grep -qxF 'mupen64plus-ThreadedRenderer = "True"' "$1"; then
            sed -i '/^[[:space:]]*mupen64plus-ThreadedRenderer[[:space:]]*=/d' "$1"
            printf '%s\\n' 'mupen64plus-ThreadedRenderer = "True"' >> "$1"
        fi
    }
    az_n64_thread "$AZ_OPT/Mupen64Plus-Next.opt"
    find "$AZ_OPT" -type f -name '*.opt' | while IFS= read -r az_opt; do az_n64_thread "$az_opt"; done
fi
'''
new='''# MikeOS: N64 performance invariants, applied after the final core selection.
# Keep guest timing, RSP/RDP selection, framebuffer emulation, cheats and
# all per-game compatibility options; don't replace the core or saved profiles.
# Core, folder, game and legacy global options have separate precedence.
if [ "${BANANA_SYSTEM:-}:${CORE##*/}" = n64:mupen64plus_next_libretro.so ]; then
    AZ_OPT=/data/retroarch/config/Mupen64Plus-Next
    mkdir -p "$AZ_OPT" || exit 1
    az_n64_perf_opt() {
        az_file=$1
        [ ! -L "$az_file" ] || az_file=$(readlink -f "$az_file") || return 1
        # Write in the same directory atomically, and skip unchanged files.
        az_tmp=$(mktemp "${az_file}.mikeos.XXXXXX") || return 1
        if [ -e "$az_file" ]; then
            [ -f "$az_file" ] && cp -p "$az_file" "$az_tmp" || { rm -f "$az_tmp"; return 1; }
            sed -E '/^[[:space:]]*mupen64plus-(ThreadedRenderer|cpucore|EnableNativeResFactor)[[:space:]]*=/d' "$az_file" > "$az_tmp" || { rm -f "$az_tmp"; return 1; }
        fi
        printf '%s\\n' 'mupen64plus-cpucore = "dynamic_recompiler"' 'mupen64plus-EnableNativeResFactor = "1"' 'mupen64plus-ThreadedRenderer = "True"' >> "$az_tmp" || { rm -f "$az_tmp"; return 1; }
        if [ -f "$az_file" ] && cmp -s "$az_file" "$az_tmp"; then
            rm -f "$az_tmp"
        else
            mv -f "$az_tmp" "$az_file" || { rm -f "$az_tmp"; return 1; }
        fi
    }
    az_n64_perf_opt "$AZ_OPT/Mupen64Plus-Next.opt" || exit 1
    find "$AZ_OPT" -type f -name '*.opt' | while IFS= read -r az_opt; do
        az_n64_perf_opt "$az_opt" || exit 1
    done || exit 1
    az_global=$(sed -n 's/^[[:space:]]*core_options_path[[:space:]]*=[[:space:]]*"\\(.*\\)"[[:space:]]*$/\\1/p' "$CFG" | tail -n 1)
    [ -n "$az_global" ] || az_global=/data/retroarch/retroarch-core-options.cfg
    # Global options only if actually present. Do not create a second profile.
    [ ! -f "$az_global" ] || az_n64_perf_opt "$az_global" || exit 1
    echo 'MikeOS Mupen: ARM64 dynarec, native 1x, threaded GLideN64 requested' >&2
fi
'''
assert s.count(old)==1, "Unexpected launcher baseline"
assert hashlib.sha256(p.read_bytes()).hexdigest() == '9dae7d896af0f73252a1724f9fe0ce12bd336bd1a3f7a45f8d8ea6fde3840574'
p.write_text(s.replace(old,new))
