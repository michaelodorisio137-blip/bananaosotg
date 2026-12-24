#!/usr/bin/env python3
"""Assemble only the libraries and GStreamer plugins required by raw Matroska
input, H.264 sender, optional v4l2 hardware encoding. Never overwrite target
system libraries or ship GLIBC from host."""
import pathlib,re,shutil,subprocess,sys
binary=pathlib.Path(sys.argv[1]);stage=pathlib.Path(sys.argv[2])
lib=stage/'lib';plugins=stage/'plugins'
lib.mkdir(parents=True);plugins.mkdir()
base=pathlib.Path('/usr/lib/aarch64-linux-gnu/gstreamer-1.0')
wanted=['coreelements','app','playback','matroska','typefindfunctions','videoconvertscale','audioconvert','audioresample','videorate','audiorate','rawparse','audioparsers','x264','video4linux2','videoparsersbad','rtp','rtpmanager','rtponvif']
rootfiles=[]
packaged=[]
for n in wanted:
    p=base/f'libgst{n}.so'
    if not p.exists():raise SystemExit('Required plugin missing '+str(p))
    shutil.copy2(p,plugins/p.name);rootfiles.append(p);packaged.append(p)
# Resolve from the complete package list, not an assumed Debian path.
paths=subprocess.check_output(['dpkg','-L','libgstreamer1.0-0'],text=True).splitlines()
scanner=next(pathlib.Path(p) for p in paths if p.endswith('/gst-plugin-scanner'))
shutil.copy2(scanner,stage/'gst-plugin-scanner');rootfiles.append(scanner);packaged.append(scanner)
shutil.copy2(binary,stage/'doubletake.bin');rootfiles.append(binary)
# FDK-AAC is loaded at runtime by the upstream sender.
fdk=pathlib.Path('/usr/lib/aarch64-linux-gnu/libfdk-aac.so.2')
if fdk.exists():
    shutil.copy2(fdk,lib/fdk.name);rootfiles.append(fdk);packaged.append(fdk)
GLIBC=re.compile(r'^(?:ld-linux-aarch64\.so\.1|lib(?:c|m|dl|pthread|rt|resolv|util|anl|BrokenLocale|nss_.*)\.so(?:\.\d+)?)$')
for p in rootfiles:
    ld=subprocess.check_output(['ldd',str(p)],text=True)
    if 'not found' in ld:raise RuntimeError(ld)
    for name,src in re.findall(r'^\s*([^ ]+)\s+=>\s+(/\S+)\s+\(',ld,re.M):
        if GLIBC.fullmatch(name):continue
        if '/' in name:raise ValueError('Invalid SONAME')
        dst=lib/name
        if not dst.exists():shutil.copy2(src,dst);packaged.append(pathlib.Path(src))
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
# Exact binary-package/source receipts for license/source compliance.
packages=set()
for p in packaged:
    variants=[str(p),str(p.resolve()),str(p).replace('/lib/aarch64-linux-gnu/','/usr/lib/aarch64-linux-gnu/',1)]
    owner=None
    for v in variants:
        ret=subprocess.run(['dpkg-query','-S',v],capture_output=True,text=True)
        if ret.returncode==0:
            owner=ret.stdout.split(': ',1)[0];break
    if not owner:raise RuntimeError('Missing package provenance: '+str(p))
    packages.add(owner)
receipts=subprocess.check_output(['dpkg-query','-W','-f=${binary:Package}\t${Version}\t${source:Package}\t${source:Version}\n',*sorted(packages)],text=True)
(stage/'PACKAGE-SOURCES.tsv').write_text(receipts)


notices=stage/'licenses'
notices.mkdir(exist_ok=True)
for pkg in sorted(packages):
    n=pkg.split(':',1)[0]
    doc=pathlib.Path('/usr/share/doc')/n/'copyright'
    if not doc.is_file():raise RuntimeError('Missing copyright notice: '+pkg)
    shutil.copy2(doc,notices/(n+'.copyright'))
