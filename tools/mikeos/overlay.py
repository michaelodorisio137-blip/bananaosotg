#!/usr/bin/env python3
"""Install one theme from original vector wordmarks, preserving existing themes."""
import hashlib,json,os,re,shutil,subprocess,sys,tempfile
from pathlib import Path
root,original=map(Path,sys.argv[1:3])
assert hashlib.sha256(original.read_bytes()).hexdigest() == 'c3f333ea689f16b90eedc2d4751c6383f7bbc9b9cd2dc6692092daf26c43ec92'
common=root/'usr/share/banana'
themes=common/'themes'
splash=common/'splash'
custom=common/'mikeos-splash'
custom.mkdir(exist_ok=True)
for f in splash.iterdir():
    if f.is_file(): (custom/f.name).symlink_to('../splash/'+f.name)
def cmd(*x): subprocess.run(list(map(str,x)),check=True)
def compound(dst, *args):
    cmd('convert',*args,'PNG32:'+str(dst))
with tempfile.TemporaryDirectory() as d:
    d=Path(d)
    for logo,which in [('stackchallenge','stack'),('radioshack','radio')]:
        out=themes/('mikeos-'+which+'.png')
        cmd('inkscape',original,'--export-id='+logo,'--export-id-only','--export-width=480','--export-filename='+str(out))
        assert out.stat().st_size>1000
    radio=themes/'mikeos-radio.png'; stack=themes/'mikeos-stack.png'
    for filename in ('stack-word-top.png','stack-word-bottom.png','dungeon-o-final.png'):
        (custom/filename).unlink()
    compound(custom/'stack-word-top.png','-size','640x480','xc:none','(',stack,'-resize','360x47',')','-geometry','+10+7','-composite')
    compound(custom/'stack-word-bottom.png','-size','640x480','xc:none','(',radio,'-resize','190x24',')','-geometry','+436+451','-composite')
    compound(custom/'dungeon-o-final.png','-size','640x480','xc:#141d26',
             '(',radio,'-resize','255x48',')','-gravity','North','-geometry','+0+165','-composite',
             '(',stack,'-resize','500x51',')','-gravity','North','-geometry','+0+243','-composite')
    for name in ('stack-word-top.png','stack-word-bottom.png','dungeon-o-final.png'):
        assert subprocess.check_output(['identify','-format','%wx%h',str(custom/name)])==b'640x480'
t=json.loads((themes/'rgds-stack-dark.json').read_text())
t['name']='RadioShack • Stack Challenge'
t['author']='MikeOS'
for screen in t['screens'].values():
    for side,nodes in screen.items():
        for node in nodes:
            f=node.get('src','')
            if f.endswith('/dungeon-word.png'):
                node.update(src='/usr/share/banana/themes/mikeos-stack.png',w=360)
            if f.endswith('/azeez-word.png'):
                node.update(src='/usr/share/banana/themes/mikeos-radio.png',x=436,w=190)
label=next(el for el in t['screens']['launch']['top'] if el.get('type')=='text' and el.get('text')=='' and el.get('y')==434)
label['text']='{sys.emulatorBrand}'
theme=json.dumps(t,ensure_ascii=False,indent=2)+'\n'
assert 'dungeon' not in theme.lower() and 'azeez' not in theme.lower()
(themes/'mikeos-stack-challenge.json').write_text(theme)
(themes/'mikeos-stack-source.txt').write_text('Original traced RadioShack and Stack Challenge wordmark paths from RadioShackStackChallenge.svg in BrickEmuPy (azya52), commit 07fca03ac50ce39e13190de4f058ed65d5b6af22. No game ROM or code included. This is an unofficial theme.\n')
session=root/'usr/bin/banana-ui-session'
s=session.read_text()
old='exec /usr/bin/banana-ui >> $LOG 2>&1'
assert s.count(old)==1
session.write_text(s.replace(old,r"""# Use the selected theme's boot artwork; never overwrite a saved theme.
MIKE_VISUAL_THEME=$(sed -n '/^[[:space:]]*theme[[:space:]]*=/ { s/^[^=]*=[[:space:]]*//; s/[[:space:]]*$//; h; }; ${x;p;}' /data/banana/settings.conf 2>/dev/null)
if [ "$MIKE_VISUAL_THEME" = user:mikeos-stack-challenge ]; then
    exec /usr/bin/banana-ui --splash /usr/share/banana/mikeos-splash >> "$LOG" 2>&1
fi
"""+old))
release=root/'usr/lib/os-release'
s=release.read_text()
s=re.sub(r'^NAME=.*$', 'NAME=MikeOS',s,flags=re.M)
s=re.sub(r'^PRETTY_NAME=.*$', 'PRETTY_NAME="MikeOS"',s,flags=re.M)
release.write_text(s)
# Replace derived display art at the legacy asset locations, so old copies of
# the existing themes keep their palettes and layouts without an Azeez wordmark.
milk=themes/'azeez-word.png'
font='/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'
compound(milk,'-size','552x55','xc:none','-font',font,'-pointsize','49','-fill','#e9efde',
         '-gravity','Center','-annotate','+0+0','MikeOS')
compound(splash/'stack-word-bottom.png','-size','640x480','xc:none','(',milk,'-resize','240x24',')',
         '-geometry','+390+451','-composite')
# Original PNGs are derivatives. Keep the original archival SVG untouched.
for dst in (splash/'dungeon-o-final.png',themes/'dungeon-o-badge.png',themes/'dungeon-o-menu-badge.png'):
    h=320 if 'menu-badge' in dst.name else 480
    compound(dst,'-size',f'640x{h}','xc:#141d26','(',themes/'dungeon-word.png','-resize','500x74',')',
             '-gravity','North','-geometry',f'+0+{h//3}','-composite',
             '(',milk,'-resize','320x42',')','-gravity','North','-geometry',f'+0+{h//3+92}','-composite')
for p in sorted(themes.glob('*.json')):
    s=p.read_text()
    v=re.sub(r'("name"\s*:\s*")AzeezOS(?=\s)',r'\1MikeOS',s,count=1)
    if v!=s:p.write_text(v)
