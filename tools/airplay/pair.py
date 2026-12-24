#!/usr/bin/env python3
"""Pair a selected AirPlay receiver. The PIN is supplied only via an owner-only
temporary file in /run, never argv, persistent config or a log."""
import os,pathlib,pty,re,select,signal,stat,termios,time
def pair(command,env,credentials,pin_path,status,stop,timeout=90):
    # PTY satisfies upstream interactive code reader without displaying PIN.
    pid,fd=pty.fork()
    if pid==0:
        try:
            os.umask(0o077)
            t=termios.tcgetattr(0);t[3]&=~termios.ECHO;termios.tcsetattr(0,termios.TCSANOW,t)
            os.execve(str(command[0]),[str(x) for x in command],env)
        except BaseException:os._exit(127)
    sent=False; asked=False; transcript=''; paired=False
    try:
        deadline=time.monotonic()+timeout
        status('Connecting to selected AirPlay receiver')
        while time.monotonic()<deadline and not stop():
            ready,_,_=select.select([fd],[],[],.1)
            if ready:
                try:b=os.read(fd,4096)
                except OSError:break
                if not b:break
                transcript=(transcript+b.decode('utf8','replace'))[-8192:]
                low=transcript.lower()
                # Keep private output ephemeral; no raw log or credentials.
                if ('enter' in low or 'input' in low or 'provide' in low) and ('pin' in low or 'code' in low):
                    if not asked:status('Enter the code displayed on your TV')
                    asked=True
                if 'pairing complete' in low and credentials.exists():
                    st=credentials.lstat()
                    if not stat.S_ISREG(st.st_mode) or st.st_mode&0o077 or st.st_uid!=os.geteuid():
                        raise RuntimeError('Unsafe credential file')
                    paired=True;break
            if asked and not sent and pin_path.exists():
                try:
                    pfd=os.open(pin_path,os.O_RDONLY|os.O_NOFOLLOW)
                    try:
                        st=os.fstat(pfd)
                        if not stat.S_ISREG(st.st_mode) or st.st_mode&0o077 or st.st_uid!=os.geteuid():raise RuntimeError('Unsafe PIN file')
                        pin=os.read(pfd,32).strip()
                    finally:os.close(pfd)
                    if not re.fullmatch(rb'[0-9]{4,8}',pin):raise RuntimeError('Invalid numeric AirPlay code')
                    os.write(fd,pin+b'\n');sent=True
                    status('Verifying TV pairing')
                finally:pin_path.unlink(missing_ok=True)
        if not paired:
            status('Stopped' if stop() else 'Pairing ended; check TV and try again')
            return False
        status('TV paired; ready to start AirPlay')
        return True
    finally:
        pin_path.unlink(missing_ok=True)
        try:os.close(fd)
        except OSError:pass
        try:os.kill(pid,signal.SIGTERM)
        except ProcessLookupError:pass
        for _ in range(20):
            try:
                done,_=os.waitpid(pid,os.WNOHANG)
                if done:break
            except ChildProcessError:break
            time.sleep(.05)
        else:
            try:os.kill(pid,signal.SIGKILL);os.waitpid(pid,0)
            except (ProcessLookupError,ChildProcessError):pass
