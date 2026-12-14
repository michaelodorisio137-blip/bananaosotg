import importlib.machinery
import importlib.util
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess

this = Path(__file__).parent
f = importlib.machinery.SourceFileLoader("mac68k", str(this/"run-mac68k"))
s = importlib.util.spec_from_loader(f.name, f)
m = importlib.util.module_from_spec(s)
f.exec_module(m)
with TemporaryDirectory() as t:
    p = Path(t)
    data = p/"data"
    image = p/"Disk with space.hfv"
    image.write_bytes(b"\0"*1024)
    try:
        m.execute(image, data, p/"fake")
    except ValueError as e:
        assert "Mac.rom" in str(e)
    else:
        raise AssertionError("allowed missing Mac ROM")
    rom = data/"mac68k/Mac.rom"
    rom.write_bytes(b"\0"*512*1024)
    stub = p/"fake"
    stub.write_text('#!/bin/sh\nset -eu\ntest "$SDL_VIDEODRIVER" = kmsdrm\n'
                    'test "$1" = --config\ngrep -Fx "screen dga/640/480" "$2"\n'
                    f'grep -Fx "disk {image}" "$2"\ngrep -E "^extfs .*/no-host-share$" "$2"\n')
    stub.chmod(0o755)
    assert m.execute(image, data, stub) == 0
    assert not list((data/"mac68k/config").glob("tmp*"))
    try:
        m.execute(Path("/dev/null"), data, stub)
    except ValueError:
        pass
    else:
        raise AssertionError("allowed host device")
    fw = p/"firmware"
    (fw/"etc/banana").mkdir(parents=True)
    (fw/"etc/banana/systems.conf").write_text("[n64]\nname = Nintendo 64\n")
    (p/"BasiliskII").touch()
    subprocess.run(["python3",str(this/"attach.py"),str(fw),str(p)],check=True)
    text = (fw/"etc/banana/systems.conf").read_text()
    assert text.startswith("[n64]\nname = Nintendo 64\n") and text.count("[mac68k]") == 1
print("PASS: explicit host disk safeguards, private launcher state, and additive Mac 68k library entry")
