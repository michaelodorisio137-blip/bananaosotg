# AzeezOS Mac 68k
Standalone Basilisk II, SDL2 video/audio, guest at native 640×480 when using
a color Mac II-series ROM, no RetroArch, no bundled Apple firmware or OS.
The library integration uses the `mac68k` ROM directory. Use a compatible
512 KiB or 1 MiB ROM at `/data/banana/mac68k/Mac.rom` and a bootable,
uncompressed HFS hard disk image (`.hfv`, `.dsk` or `.img`). System 7 is
the first target. The selected image is writable and stores guest changes;
keep an independent backup. Raw block devices and host-folder sharing are
not supported. Guest networking is not configured.

The first build targets the top panel and USB mouse/keyboard. Touch and
device boot are not validated. Shut down from inside System 7 before closing
the emulator. Upstream developer builds use Ctrl+Esc only as an emergency
exit.

`attach.py <staged-rootfs> <extracted-component-dir>` adds the launcher and
Mac 68k library entry, leaving existing system entries intact. Its output
is not standalone flash firmware. `test-launch.py` verifies the menu entry
and launcher wiring without proprietary ROM or system disk images.
