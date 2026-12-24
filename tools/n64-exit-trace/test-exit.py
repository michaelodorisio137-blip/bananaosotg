#!/usr/bin/env python3
import importlib.machinery, importlib.util, pathlib, os, stat, sys, tempfile, time
loader=importlib.machinery.SourceFileLoader('mike_dd',sys.argv[1]);spec=importlib.util.spec_from_loader(loader.name,loader);m=importlib.util.module_from_spec(spec);loader.exec_module(m)
with tempfile.TemporaryDirectory() as td:
 d=pathlib.Path(td);status=d/'status'; trace=d/'n64-exit-v1'
 status.write_text('Paired - waiting');status.chmod(0o600);m.record_exit(123,-11,0,td);assert not trace.exists()
 status.write_text('Connected - remote assistance active\n');status.chmod(0o644);m.record_exit(123,-11,0,td);assert not trace.exists();status.chmod(0o600)
 d.chmod(0o755);m.record_exit(123,-11,0,td);assert not trace.exists();d.chmod(0o700)
 m.record_exit(123,-11,0,td);v=list(map(int,trace.read_text().split()));assert v[0]==1 and abs(v[1]-int(time.time()))<=1 and v[2:]==[123,-11,0];assert stat.S_IMODE(trace.stat().st_mode)==0o600
 trace.unlink();actual=m.record_exit;m.record_exit=lambda pid,rc,sig:actual(pid,rc,sig,td)
 assert m.run_child(['/bin/sh','-c','exit 7','fixture','-L','mupen64plus_next_libretro.so'],dict(os.environ))==7
 assert list(map(int,trace.read_text().split()))[3:]==[7,0]
 trace.unlink();assert m.run_child(['/bin/sh','-c','kill -SEGV $$','fixture','-L','mupen64plus_next_libretro.so'],dict(os.environ))==-11
 assert list(map(int,trace.read_text().split()))[3:]==[-11,0]
 trace.unlink();assert m.run_child(['/bin/sh','-c','exit 7','fixture','-L','other.so'],dict(os.environ))==7;assert not trace.exists()
 status.unlink();target=d/'target';target.write_text('Connected');target.chmod(0o600);status.symlink_to(target);actual(123,-11,0,td);assert not trace.exists()
print('PASS: private session only, real normal/signal exits, no non-Mupen trace, symlinks rejected')
