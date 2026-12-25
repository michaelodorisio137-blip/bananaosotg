import importlib.util, pathlib, socket, os, select, threading, unittest
from unittest.mock import patch
p=pathlib.Path(__file__).with_name('airplay-source.py')
spec=importlib.util.spec_from_file_location('sender',p)
sender=importlib.util.module_from_spec(spec); spec.loader.exec_module(sender)
class TestBridge(unittest.TestCase):
    def test_top(self):
        with patch.dict(os.environ,{'BANANA_TOP':'DSI-2'}),patch.object(sender.subprocess,'check_output',return_value='/dev/dri/card0 7 99 0 0 640 480 1 640 480\n'):
            self.assertEqual(sender.top(),('/dev/dri/card0','7','99',0,0,640,480,1,640,480))
        with patch.object(sender.subprocess,'check_output',return_value='/dev/dri/card0 7 99 0 0 640 480 1 640 480\n/dev/dri/card1 9 100 0 0 640 480 1 640 480\n'):
            with self.assertRaises(ValueError): sender.top()
    def test_rotation(self):
        m=('/dev/dri/card0','7','99',4,6,480,640,2,640,480)
        self.assertEqual(sender.filters('bgr0',m),'hwdownload,format=bgr0,crop=480:640:4:6,transpose=cclock,format=yuv420p')
        self.assertIn('-plane_id',sender.video_args(m))
    def test_speaker_audio_route(self):
        with patch.object(pathlib.Path,'read_text',return_value='pcm.!default { type asym playback.pcm { type plug slave { pcm { type banana_eq slave.pcm "hw:1" } } } }'):
            self.assertTrue(sender.speaker_route())
        with patch.object(pathlib.Path,'read_text',return_value='pcm.!default { type hw }'):
            self.assertFalse(sender.speaker_route())
        with patch.object(pathlib.Path,'read_text',side_effect=OSError):
            self.assertFalse(sender.speaker_route())
    def test_target(self):
        with patch.object(sender.subprocess,'check_output',return_value='192.168.1.5 dev wlan0 src 192.168.1.10'):
            self.assertEqual(sender.local_target('192.168.1.5'),'192.168.1.5')
        for ip in ('127.0.0.1','224.0.0.1','0.0.0.0','169.254.1.2'):
            with self.assertRaises(ValueError):sender.local_target(ip)
        with patch.object(sender.subprocess,'check_output',return_value='8.8.8.8 via 192.168.1.1 dev wlan0'):
            with self.assertRaises(ValueError):sender.local_target('8.8.8.8')
    def test_pump(self):
        a,b=socket.socketpair(socket.AF_UNIX,socket.SOCK_DGRAM)
        r,w=os.pipe();stop=threading.Event()
        t=threading.Thread(target=sender.pump,args=(a,w,stop))
        try:
            t.start();b.send(bytes(1920))
            ready,_,_=select.select([r],[],[],1)
            self.assertTrue(ready)
            self.assertEqual(os.read(r,1920),bytes(1920))
            # Leave the pipe full for a while, then confirm thread stops.
            stop.wait(.1)
        finally:
            stop.set();t.join(timeout=1);os.close(r);a.close();b.close()
        self.assertFalse(t.is_alive())
    def test_capture_handoff(self):
        import time,sys
        end=threading.Event(); frames=sender.CaptureFrames(end)
        a=('/dev/dri/card0','7','99',0,0,640,480,1,640,480)
        b=('/dev/dri/card0','7','100',0,0,480,640,2,640,480)
        state=[a]
        spawned=[]
        real_popen=sender.subprocess.Popen
        def capture(cmd,**kw):
            marker=33 if '99' in cmd else 77
            proc=real_popen([sys.executable,'-u','-c','import os,time; f=bytes(['+str(marker)+'])*460800\nwhile True:\n os.write(1,f);time.sleep(.03)'],**kw)
            spawned.append(proc)
            return proc
        def wait_frame(marker):
            deadline=time.monotonic()+4
            while time.monotonic()<deadline:
                if frames.frame[0]==marker:return
                time.sleep(.025)
            self.fail('frame not recovered: '+str(marker))
        with patch.object(sender,'top',side_effect=lambda:state[0]),patch.object(sender.subprocess,'Popen',side_effect=capture):
            worker=threading.Thread(target=frames.run);worker.start()
            try:
                wait_frame(33)
                state[0]=None;wait_frame(16)
                state[0]=b;wait_frame(77)
                # Producer loss without geometry change also reopens capture.
                spawned[-1].terminate();spawned[-1].wait(timeout=3)
                wait_frame(16);wait_frame(77)
                self.assertGreaterEqual(len(spawned),3)
                state[0]=a;wait_frame(33)
            finally:
                end.set();worker.join(5)
            self.assertFalse(worker.is_alive())
            self.assertTrue(all(p.poll() is not None for p in spawned))
if __name__=='__main__':unittest.main()
