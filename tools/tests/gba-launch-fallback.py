import os, subprocess, tempfile
from pathlib import Path
launcher = Path(__file__).resolve().parents[1] / 'run-mgba-vulkan.sh'
with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    def stub(name, body):
        p = root / name
        p.write_text('#!/bin/sh\n' + body)
        p.chmod(0o755)
    stub('one-panel', 'one_panel_dark() { echo dark >> "$TRACE"; }\none_panel_restore() { echo restore >> "$TRACE"; }\n')
    stub('vk', 'test "$AZEEZ_GBA_VULKAN" = 1 || exit 92\necho vk >> "$TRACE"\n[ "$STATUS" != 139 ] || kill -SEGV $$\nexit "$STATUS"\n')
    stub('t2', 'test -z "${AZEEZ_GBA_VULKAN:-}" || exit 91\ntest "$1" = "$ROM" || exit 90\necho t2 >> "$TRACE"\n')
    rom = root / 'test rom.gba'
    rom.touch()
    trace = root / 'trace'
    script = root / 'launch'
    script.write_text(launcher.read_text().replace('/data/banana/mgba-vulkan', str(root/'profile')).replace('/usr/libexec/banana/one-panel', str(root/'one-panel')).replace('/usr/bin/rgds-mgba-vulkan', str(root/'vk')).replace('/usr/libexec/banana/run-t2mgba', str(root/'t2')))
    for status, expected, rc in [(0, ['dark','vk','restore'], 0),(1,['dark','vk','restore','t2'],0),(139,['dark','vk','restore','t2'],0),(143,['dark','vk','restore'],143)]:
        trace.write_text('')
        p = subprocess.run(['sh', str(script), str(rom)], env={**os.environ,'TRACE':str(trace),'STATUS':str(status),'ROM':str(rom)})
        assert (p.returncode,trace.read_text().splitlines()) == (rc,expected)
print('PASS: normal exit, startup failure, segfault fallback, cancellation, and restored panel before fallback')
