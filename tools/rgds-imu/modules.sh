#!/bin/bash
# Keep the module inventory and paths; replace modules with the matching build.
set -euo pipefail
root=$1
fresh=$2
ver=7.2.7-banana
old=$root/lib/modules/$ver
new=$fresh/lib/modules/$ver
test -d "$old/kernel" && test -d "$new/kernel"
mapfile -t mods < <(cd "$old"; find kernel -type f -name '*.ko' -printf '%P\n' | LC_ALL=C sort)
test "${#mods[@]}" -gt 0
for mod in "${mods[@]}"; do
    p=$old/kernel/$mod
    q=$new/kernel/$mod
    test -s "$q"
    oldmagic=$(modinfo -F vermagic "$p")
    newmagic=$(modinfo -F vermagic "$q")
    test -n "$oldmagic"
    test "$oldmagic" = "$newmagic"
    test "$(modinfo -F depends "$p")" = "$(modinfo -F depends "$q")"
    readelf -h "$q" | grep -q AArch64
    cat "$q" > "$p"
    cmp "$p" "$q"
done
for name in modules.builtin modules.builtin.modinfo modules.order; do
    test -s "$new/$name"
    cp "$new/$name" "$old/$name"
done
grep -q 'inv-icm42607-i2c' "$old/modules.builtin"
err=$(mktemp)
trap 'rm -f "$err"' EXIT
depmod -b "$root" -e -F "$fresh/System.map" "$ver" 2>"$err"
cat "$err" >&2
if grep -Eiq 'unknown symbol|needs unknown|disagrees' "$err"; then exit 1; fi
echo "PASS: ${#mods[@]} matched ARM64 modules and dependencies"
