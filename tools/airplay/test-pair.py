#!/usr/bin/env python3
import os,pathlib,subprocess,sys,tempfile,time
from pair import pair
sender=pathlib.Path(sys.argv[1]).resolve()
receiver=pathlib.Path(sys.argv[2]).resolve()
device='AB:CD:EF:12:34:56'
with tempfile.TemporaryDirectory() as tmp:
    tmp=pathlib.Path(tmp)
    cred=tmp/'cred.json'
    pin=tmp/'pin'
    with (tmp/'rx.log').open('wb') as log:
        rx=subprocess.Popen([receiver,'-profile','modern','-device-id',device,'-auth','pin','-code','1234'],stdout=log,stderr=log)
        try:
            time.sleep(2)
            assert rx.poll() is None
            status_list=[]
            def status(s):
                print(s,flush=True);status_list.append(s)
                if s=='Enter the code displayed on your TV':
                    fd=os.open(pin,os.O_WRONLY|os.O_CREAT|os.O_EXCL,0o600)
                    try:os.write(fd,b'1234')
                    finally:os.close(fd)
            cmd=[sender,'-pair','-test','-no-audio','-target','127.0.0.1','-port','7000','-device-id',device,'-creds',cred,'-s','640x480@30']
            assert pair(cmd,dict(os.environ),cred,pin,status,lambda:False,timeout=20)
            assert 'Enter the code displayed on your TV' in status_list
            assert not pin.exists()
            assert cred.is_file() and not cred.stat().st_mode&0o077
            print('PASS: actual protocol PIN pairing via private local relay')
        finally:
            rx.terminate();rx.wait(timeout=5)
