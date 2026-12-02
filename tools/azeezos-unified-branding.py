#!/usr/bin/env python3
from pathlib import Path
import hashlib, json, re, shutil, subprocess, sys, wave
root, capture = map(Path, sys.argv[1:3])
src=Path(__file__).resolve().parent.parent
theme=root/'usr/share/banana/themes'
splash=root/'usr/share/banana/splash'
branding=root/'usr/share/banana/branding'
for p in (theme,splash,branding): p.mkdir(parents=True,exist_ok=True)
svg=src/'assets/dungeon_o_badge_preview.svg'
assert hashlib.sha256(svg.read_bytes()).hexdigest()=='044f14247cd91800b36c1970b6bf73a8023346cd55ef9e53e3af3a7b203030bf'
shutil.copyfile(svg,theme/svg.name)
subprocess.run(['rsvg-convert','-o',str(theme/'dungeon-o-badge.png'),str(svg)],check=True)
# Menu derivative only: crop 80 px of unused black canvas from top and
# bottom. The 600x252 badge and all paths remain identical. A 51px-high
# contain box therefore shows the badge exactly 1.5 times larger.
menu_svg=svg.read_text()
outer='width="640" height="480" viewBox="0 0 640 480"'
assert menu_svg.count(outer)==1
menu_svg=menu_svg.replace(outer,'width="640" height="320" viewBox="0 80 640 320"',1)
subprocess.run(['rsvg-convert','-o',str(theme/'dungeon-o-menu-badge.png')],input=menu_svg.encode(),check=True)
assert hashlib.sha256(svg.read_bytes()).hexdigest()=='044f14247cd91800b36c1970b6bf73a8023346cd55ef9e53e3af3a7b203030bf'

subprocess.run([sys.executable,str(src/'tools/azeezos-native-splash-assets.py'),str(splash)],check=True)
subprocess.run([sys.executable,str(src/'tools/azeezos-stack-theme-assets.py'),str(theme),str(splash)],check=True)
for name in ('rgds-ds-classic.json','rgds-stack-dark.json'):
    t=json.loads((src/name).read_text())
    for screen,source in [('home','systems'),('library','games')]:
        assert next(x for x in t['screens'][screen]['bottom'] if x.get('source')==source)['direction']=='column'
    shutil.copyfile(src/name,theme/name)
for mode,color in [('light','#d0d0ca'),('dark','#292929')]:
    # Static dot matrix substrate: one bitmap, no per-frame pattern generation.
    p=theme/('stack-dots-'+mode+'.svg')
    p.write_text('<svg xmlns="http://www.w3.org/2000/svg" width="640" height="480"><defs><pattern id="d" width="8" height="8" patternUnits="userSpaceOnUse"><rect x="1" y="1" width="2" height="2" fill="'+color+'"/></pattern></defs><rect width="640" height="480" fill="url(#d)"/></svg>')
    subprocess.run(['rsvg-convert','-o',str(p.with_suffix('.png')),str(p)],check=True)
    p.unlink()
m=json.loads((src/'tools/stack-challenge/approved-menu-cues.json').read_text())
for key,name in [('movement','move.wav'),('selection','line-clear.wav')]:
    a=m[key]; matches=list(capture.rglob(a['source']))
    assert len(matches)==1,(key,matches)
    with wave.open(str(matches[0]),'rb') as w:
        assert (w.getframerate(),w.getnchannels(),w.getnframes(),w.getsampwidth())==(a['rate'],a['channels'],a['samples'],2)
        assert hashlib.sha256(w.readframes(w.getnframes())).hexdigest()==a['pcm_sha256']
    shutil.copyfile(matches[0],branding/name)
assert m['loading']['status']=='disabled'
p=root/'usr/bin/banana-ui-session'
s=p.read_text()
assert s.startswith('#!')
a,b=s.split('\n',1)
setup="""# AzeezOS unified branding: preserve user-local assets and later theme selections.
if [ -d /data/banana ]; then
    mkdir -p /data/banana/stack-challenge
    for cue in move.wav line-clear.wav; do
        [ -s "/data/banana/stack-challenge/$cue" ] || cp "/usr/share/banana/branding/$cue" "/data/banana/stack-challenge/$cue"
    done
    if [ ! -e /data/banana/.azeez-dot-theme-v1 ] && [ -f /data/banana/settings.conf ]; then
        sed -i '/^[[:space:]]*theme[[:space:]]*=/d' /data/banana/settings.conf
        printf '%s\\n' 'theme = user:rgds-ds-classic' >> /data/banana/settings.conf
        touch /data/banana/.azeez-dot-theme-v1
    fi
fi
"""
p.write_text(a+'\n'+setup+b)
p=root/'etc/banana/settings.conf'
s=re.sub(r'(?m)^\s*theme\s*=.*$','theme = user:rgds-ds-classic',p.read_text())
if 'theme = user:rgds-ds-classic' not in s: s+='\ntheme = user:rgds-ds-classic\n'
p.write_text(s)
