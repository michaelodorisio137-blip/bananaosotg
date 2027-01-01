import hashlib, pathlib, subprocess, tempfile, os, shutil
import sys
script=pathlib.Path(sys.argv[1]).read_text()
bundle=pathlib.Path(sys.argv[2]).resolve()
with tempfile.TemporaryDirectory() as t:
    t=pathlib.Path(t).resolve()
    parent=t/'data/banana'; parent.mkdir(parents=True)
    ordinary=t/'data/saves';ordinary.mkdir()
    (ordinary/'real.sav').write_bytes(b'ordinary progress')
    base=parent/'viewport-test'
    scratch=base/'scratch-battery'
    manifest=(bundle/'manifest.tsv').read_text().splitlines()
    assert len(manifest)==17
    test=t/'seed-helper'
    test.write_text(script.replace('/data/banana',str(parent)).replace('/usr/share/banana/complete-test-saves',str(bundle)))
    env=dict(os.environ,MIKEOS_VIEWPORT_TEST='1')
    for line in manifest:
        rom,sha,length,name=line.split()
        system='gb' if name.startswith(('sml','smbdx','wl1','wlre','wl2','wl3')) else 'gba'
        ext='sav' if system=='gb' else 'srm'
        old=scratch/system/(rom+'.'+ext);old.parent.mkdir(parents=True,exist_ok=True)
        old.write_bytes(b'old test progress')
        def call():
            r=subprocess.run(['sh',str(test),system,rom],env=env,capture_output=True,text=True,check=True)
            return pathlib.Path(r.stdout.strip())
        new=call()
        assert new!=old and new.parent==old.parent and new.name==f'{rom}.complete-{sha}.{ext}'
        assert hashlib.sha256(new.read_bytes()).hexdigest()==sha
        assert new.stat().st_size==int(length)
        assert old.read_bytes()==b'old test progress'
        new.write_bytes(b'new test scratch progress')
        assert call()==new and new.read_bytes()==b'new test scratch progress'
    assert (ordinary/'real.sav').read_bytes()==b'ordinary progress'
    r=subprocess.run(['sh',str(test),'gb','f'*64],env=env,capture_output=True,text=True)
    assert r.returncode!=0 and not r.stdout.strip()
    r=subprocess.run(['sh',str(test),'gb',manifest[0].split()[0]],env=dict(os.environ,MIKEOS_VIEWPORT_TEST='0'),capture_output=True,text=True)
    assert r.returncode!=0 and not r.stdout.strip()
    print('PASS all 17 seeds, old scratch and ordinary save preservation, exact hash, resumed new scratch, unknown revision and non-WIP refusal')
