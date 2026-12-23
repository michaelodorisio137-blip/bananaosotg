from pathlib import Path
import sys
src=Path(sys.argv[1]).read_text()
start=src.index('static int rf_fd=-1, rf_held=-1;')
end=src.index('static uint32_t prop(',start)
a=src.index('static void on_flip(',end)
b=src.index('void bf_video_events(',a)
block=src[a:b]
# The fixture uses producer-only source before the retained unrelated old
# screenshot/diagnostic hook; verify on_flip still invokes actual loan.
assert 'rf_shown_shader=rf_pending_shader;' in block and 'rf_frame();' in block
Path(sys.argv[2]).write_text(src[start:end]+block)
