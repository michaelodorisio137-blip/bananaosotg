from pathlib import Path
import sys
r=Path(sys.argv[1])
p=r/"usr/libexec/banana/run-retroarch"
s=p.read_text()
anchor='--appendconfig "$L|$RA$RBA$BA|$AZ_FAST"'
assert s.count(anchor)==3
s=s.replace(anchor,anchor+' ${AZ_DISPLAY_PRESET:+"$AZ_DISPLAY_PRESET"}')
prefix='if [ -n "$BANANA_DRM_LEASE_FD" ]; then\n    # the game panel'
assert s.count(prefix)==1
s=s.replace(prefix,'''# Only opt in with the existing GL driver. Never switch an active core's backend.
AZ_DISPLAY_PRESET=
AZ_DISPLAY_MODE=$(setting display_shader)
case "$AZ_DISPLAY_MODE" in
    lcd_grid|scanlines)
        AZ_DISPLAY_DRIVER=$(sed -n 's/^[[:space:]]*video_driver = "\\([^"]*\\)".*/\\1/p' "$CFG" "$RA" "${BCFG:-/dev/null}" "$AZ_FAST" 2>/dev/null | tail -n 1)
        if [ "$AZ_DISPLAY_DRIVER" = gl ]; then
            AZ_DISPLAY_PRESET=--set-shader=/usr/share/banana/display-styles/$AZ_DISPLAY_MODE.glslp
            # Last session-only override, already restored by the launcher's config backup.
            if [ -z "$BA" ]; then
                grep -E "$BKEYS" "$CFG" > "$BKEEP.new" || :
                mv "$BKEEP.new" "$BKEEP" && sync
                : > "$BCFG"
                BA="|$BCFG"
            fi
            printf '%s\\n' 'video_shader_enable = "true"' >> "$AZ_FAST"
        fi
        ;;
esac
'''+prefix)
p.write_text(s)
p=r/"usr/libexec/banana/run-bananafront"
s=p.read_text()
anchor='[ "$AZ_SNES_FIXED" != 1 ] || SH='
assert s.count(anchor)==1
s=s.replace(anchor,anchor+'''
case "$(setting display_shader)" in
    lcd_grid) SH=az-display-lcd-grid ;;
    scanlines) SH=az-display-scanlines ;;
esac''')
p.write_text(s)
