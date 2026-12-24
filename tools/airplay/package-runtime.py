#!/usr/bin/env python3
"""Assemble only the libraries and GStreamer plugins required by raw Matroska
input, H.264 sender, optional v4l2 hardware encoding. Never overwrite target
system libraries or ship GLIBC from host."""
import pathlib,re,shutil,subprocess,sys
binary=pathlib.Path(sys.argv[1]);stage=pathlib.Path(sys.argv[2])
lib=stage/'lib';plugins=stage/'plugins'
lib.mkdir(parents=True);plugins.mkdir()
base=pathlib.Path('/usr/lib/aarch64-linux-gnu/gstreamer-1.0')
wanted=['coreelements','app','playback','matroska','typefindfunctions','videoconvertscale','audioconvert','audioresample','videorate','audiorate','rawparse','audioparsers','x264','video4linux2','videoparsersbad']
rootfiles=[]
for n in wanted:
    p=base/f'libgst{n}.so'
    if not p.exists():raise SystemExit('Required plugin missing '+str(p))
    shutil.copy2(p,plugins/p.name);rootfiles.append(p)
scanner=pathlib.Path(subprocess.check_output(['dpkg','-L','libgstreamer1.0-0'],text=True).split('gst-plugin-scanner\n')[0].splitlines()[-1]+'gst-plugin-scanner')
# Resolve from the complete package list, not an assumed Debian path.
paths=subprocess.check_output(['dpkg','-L','libgstreamer1.0-0'],text=True).splitlines()
scanner=next(pathlib.Path(p) for p in paths if p.endswith('/gst-plugin-scanner'))
shutil.copy2(scanner,stage/'gst-plugin-scanner');rootfiles.append(scanner)
shutil.copy2(binary,stage/'doubletake.bin');rootfiles.append(binary)
# FDK-AAC is loaded at runtime by the upstream sender.
fdk=pathlib.Path('/usr/lib/aarch64-linux-gnu/libfdk-aac.so.2')
if fdk.exists():
    shutil.copy2(fdk,lib/fdk.name);rootfiles.append(fdk)
GLIBC=re.compile(r'^(?:ld-linux-aarch64\.so\.1|lib(?:c|m|dl|pthread|rt|resolv|util|anl|BrokenLocale|nss_.*)\.so(?:\.\d+)?)$')
for p in rootfiles:
    ld=subprocess.check_output(['ldd',str(p)],text=True)
    if 'not found' in ld:raise RuntimeError(ld)
    for name,src in re.findall(r'^\s*([^ ]+)\s+=>\s+(/\S+)\s+\(',ld,re.M):
        if GLIBC.fullmatch(name):continue
        if '/' in name:raise ValueError('Invalid SONAME')
        dst=lib/name
        if not dst.exists():shutil.copy2(src,dst)
launcher=stage/'doubletake'
launcher.write_text('''#!/bin/sh
set -eu
D=/usr/libexec/banana/airplay
export LD_LIBRARY_PATH="$D/lib"
export GST_PLUGIN_SYSTEM_PATH_1_0="$D/plugins"
export GST_PLUGIN_PATH_1_0=""
export GST_PLUGIN_SCANNER="$D/gst-plugin-scanner"
export GST_REGISTRY=/run/banana/mikeos-airplay/gst.registry
exec "$D/doubletake.bin" "$@"
''')
launcher.chmod(0o755)
