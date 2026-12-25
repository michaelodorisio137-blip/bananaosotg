#!/usr/bin/env python3
"""Native settings backend: discover, select, pair, start, stop, status.
Each action is explicit. No automatic scans, starts, or remote control."""
import importlib.util, json, os,pathlib,signal,sys,fcntl,subprocess
import discover
from pair import pair
DIR=pathlib.Path('/run/banana/mikeos-airplay')
STATE=pathlib.Path('/run/banana/mikeos-airplay/private')
BIN=pathlib.Path('/usr/libexec/banana/airplay/doubletake')
spec=importlib.util.spec_from_file_location('bridge',pathlib.Path(__file__).with_name('airplay-source.py'))
bridge=importlib.util.module_from_spec(spec); spec.loader.exec_module(bridge)
def safe_dir(p):
    p.mkdir(mode=0o700,exist_ok=True)
    if p.is_symlink() or p.stat().st_uid!=os.geteuid() or p.stat().st_mode&0o077:
        raise RuntimeError('Unsafe AirPlay private directory')
def write(name,value):
    p=DIR/(name+'.new');p.write_text(value);p.replace(DIR/name)
def status(s):write('status',s+'\n')
def devices():
    p=DIR/'devices.json'
    if not p.exists():return []
    return json.loads(p.read_text())
def select_next(delta=0):
    ds=devices()
    if not ds:raise RuntimeError('No AirPlay TVs; scan the Wi-Fi network')
    path=DIR/'selection'
    i=(int(path.read_text()) if path.exists() else 0)
    i=(i+delta)%len(ds)
    write('selection',str(i))
    d=ds[i]
    status('TV '+str(i+1)+' of '+str(len(ds))+': '+d['name'])
    write('target',d['name']+'\n')
    return d
def main():
    os.umask(0o077)
    safe_dir(DIR)
    action=sys.argv[1] if len(sys.argv)==2 else 'status'
    stop=DIR/'stop'
    if action=='stop':
        stop.touch()
        return
    if action=='status':
        print((DIR/'status').read_text() if (DIR/'status').exists() else 'Stopped')
        return
    with (DIR/'control.lock').open('a') as lock:
        try:fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
        except BlockingIOError:return
        stop.unlink(missing_ok=True)
        def stop_signal(sig,frame):stop.touch()
        signal.signal(signal.SIGINT,stop_signal);signal.signal(signal.SIGTERM,stop_signal);signal.signal(signal.SIGHUP,stop_signal)
        try:
            if not BIN.is_file():raise RuntimeError('AirPlay runtime is not installed')
            if action=='scan':
                status('Scanning current Wi-Fi for AirPlay TVs')
                ds=discover.browse()
                write('devices.json',json.dumps(ds))
                write('selection','0')
                if ds:select_next()
                else:
                    write('target','')
                    status('No AirPlay TVs found')
                return
            if action=='next':
                select_next(1);return
            if action not in ('pair','start','start60'):raise RuntimeError('Unknown AirPlay action')
            d=select_next()
            host=bridge.local_target(d['ip'])
            if action=='pair':
                safe_dir(STATE)
                cred=STATE/'credentials.json'
                pin=DIR/'pair.pin'
                pin.unlink(missing_ok=True)
                (DIR/'pair.pin.new').unlink(missing_ok=True)
                env=os.environ.copy()
                env['HOME']=str(STATE);env.pop('DOUBLETAKE_CODE',None)
                command=[BIN,'-pair','-test','-no-audio','-target',host,'-device-id',d['device_id'],'-port',str(d['port']),'-creds',cred,'-s','640x480@30']
                ok=pair(command,env,cred,pin,status,stop.exists)
                if ok:
                    p=STATE/'paired-id.new';p.write_text(d['device_id']);p.replace(STATE/'paired-id')
                return
            safe_dir(STATE)
            # Direct transient pairing is permitted for the selected advertised
            # identity. Upstream refuses replacing any previously saved identity
            # with transient pairing. PIN-required TVs ask for the Pair action.
            bridge.cast(host,'rawvideo',d['device_id'],str(d['port']),60 if action=='start60' else 30)
        except (RuntimeError,ValueError) as e:status(str(e));raise SystemExit(1)
        except (OSError,KeyError,subprocess.SubprocessError) as e:status('AirPlay capture, Wi-Fi or receiver setup failed');raise SystemExit(1)
if __name__=='__main__':main()
