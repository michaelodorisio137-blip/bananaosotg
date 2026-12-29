#!/usr/bin/env python3
"""Use exact 28.67 scripts as input; all writes confined to tmp fixture."""
import hashlib, os, pathlib, subprocess, tempfile, zipfile, shutil, sys
HERE=pathlib.Path(__file__).resolve().parent
source=pathlib.Path(sys.argv[1]).resolve()
def sha(b): return hashlib.sha256(b).hexdigest()
def put(path,data,exe=False):
    path.parent.mkdir(parents=True,exist_ok=True)
    path.write_bytes(data if isinstance(data,bytes) else data.encode())
    if exe: path.chmod(0o755)
with tempfile.TemporaryDirectory(prefix='viewport-test-save-fixture-') as td:
    p=pathlib.Path(td); fs=p/'fs'; fs.mkdir()
    prefix=fs/'usr/libexec/banana'; prefix.mkdir(parents=True)
    for name in ['run-gameman','run-t2mgba']:
        shutil.copyfile(source/name,prefix/name)
    subprocess.run(['patch','-p1','-i',str(HERE/'launchers.patch')],cwd=fs,check=True)
    # Test only paths and args: real emulator replaced with recorder, no game/disk writes.
    def rewrite(s):
        return s.replace('/data/',str(fs/'data')+'/').replace('/usr/bin/',str(fs/'usr/bin')+'/').replace('/usr/libexec/',str(fs/'usr/libexec')+'/').replace('/usr/share/',str(fs/'usr/share')+'/').replace('\nsync\n','\n:\n')
    for name in ['run-gameman','run-t2mgba']:
        f=prefix/name; put(f,rewrite(f.read_text()),True)
    put(prefix/'viewport-test-save',rewrite((HERE/'viewport-test-save').read_text()),True)
    put(fs/'usr/bin/banana-perf','#!/bin/sh\nexit 0\n',True)
    put(prefix/'azeez-perf-snapshot','#!/bin/sh\nexit 0\n',True)
    put(fs/'usr/bin/t2mgba','#!/bin/sh\nprintf "%s\\n" "$2" > "$TEST_CAPTURE"\n',True)
    put(fs/'usr/bin/gameman','#!/bin/sh\nprintf "%s\\n" "$4" > "$TEST_CAPTURE"\n',True)
    put(prefix/'dual-display-sdl/libSDL2-2.0.so.0',b'')
    (fs/'data/bios').mkdir(parents=True)
    put(fs/'data/banana/settings.conf','')
    put(prefix/'unpack-viewport-rom','#!/bin/sh\nunzip -p "$2" > "$3" || exit 1\nprintf "Game.gbc\\n"\n',True)
    # An exFAT-like fixture: any attempted hard link is denied.
    put(p/'bin/ln','#!/bin/sh\nexit 1\n',True)
    os.environ['PATH']=str(p/'bin')+':'+os.environ['PATH']
    capture=p/'capture'; log=fs/'data/banana/launch-logs'
    pack=fs/'data/banana/viewport-test/complete-saves'; scratch=pack.parent/'scratch-battery'
    pack.mkdir(parents=True)
    manifest=pack/'manifest.tsv'
    n=0
    for system,suffix,launcher,ext in [('gb','gbc','run-gameman','sav'),('gba','gba','run-t2mgba','srm')]:
        rom=p/('Game '+system+'.'+suffix)
        data=('rom '+system).encode()*100; put(rom,data)
        seed=b'\xa5'*8192; seedname=system+'.sav'; put(pack/seedname,seed)
        row=f'{sha(data)}\t{sha(seed)}\t{len(seed)}\t{seedname}\n'
        put(manifest,row)
        target=scratch/system/(sha(data)+'.'+ext)
        def launch(mode,romfile=rom):
            env=dict(os.environ,MIKEOS_VIEWPORT_TEST=str(mode),TEST_CAPTURE=str(capture))
            args=['/bin/sh',str(prefix/launcher)]+(['gbc'] if system=='gb' else [])+[str(romfile)]
            subprocess.run(args,env=env,check=True)
            return pathlib.Path(capture.read_text().strip())
        normal=launch(0); put(normal,b'normal progress')
        assert not target.exists(); n+=1
        assert launch(1)==target and target.read_bytes()==seed and normal.read_bytes()==b'normal progress'; n+=1
        assert 'verified complete-save seed' in (log/('gameman.log' if system=='gb' else 't2mgba.log')).read_text(); n+=1
        put(target,b'test progress')
        assert launch(1)==target and target.read_bytes()==b'test progress'; n+=1
        manifest.unlink()
        assert launch(1)==target and target.read_bytes()==b'test progress'; n+=1
        renamed=p/('Renamed '+system+'.'+suffix); put(renamed,data)
        assert launch(1,renamed)==target; n+=1
        z=p/('Renamed '+system+'.zip')
        with zipfile.ZipFile(z,'w') as zip: zip.writestr('Game.'+suffix,data)
        assert launch(1,z)==target; n+=1
        assert launch(0)==normal and normal.read_bytes()==b'normal progress'; n+=1
        target.unlink()
        put(manifest,row+row); assert launch(1)==normal and not target.exists(); n+=1
        put(manifest,row.replace(sha(seed),'f'*64)); assert launch(1)==normal and not target.exists(); n+=1
        put(manifest,row.replace(str(len(seed)),str(len(seed)+1))); assert launch(1)==normal and not target.exists(); n+=1
        put(manifest,row.replace(seedname,'../'+seedname)); assert launch(1)==normal and not target.exists(); n+=1
        put(manifest,row)
        (pack/seedname).unlink(); (pack/seedname).symlink_to(normal)
        assert launch(1)==normal and not target.exists(); n+=1
        (pack/seedname).unlink(); put(pack/seedname,seed)
        target.symlink_to(normal)
        assert launch(1)==normal and target.is_symlink(); n+=1
        target.unlink()
        # A distinct file/revision must not consume the source seed.
        different=p/('Different '+system+'.'+suffix); put(different,data+b'X')
        assert launch(1,different)!=target and not target.exists(); n+=1
        assert normal.read_bytes()==b'normal progress'; n+=1
        # Concurrent helper requests all succeed on one atomic copy.
        env=dict(os.environ,MIKEOS_VIEWPORT_TEST='1')
        jobs=[subprocess.Popen([str(prefix/'viewport-test-save'),system,sha(data)],env=env,stdout=subprocess.PIPE,stderr=subprocess.PIPE) for _ in range(8)]
        for job in jobs:
            out,err=job.communicate(); assert job.returncode==0,(out,err); assert out.decode().strip()==str(target)
        assert target.read_bytes()==seed and not list(target.parent.glob('.seed.*')); n+=1
        target.unlink()
        stale=target.parent/('.'+sha(data)+'.lock')
        stale.mkdir()
        assert launch(1)==normal and not target.exists() and stale.exists(); n+=1
        stale.rmdir()
    print(f'{n} test-save routing/verification cases passed (both exact rooted launcher scripts, synthetic files only)')
