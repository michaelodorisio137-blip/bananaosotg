import importlib.util, pathlib, socket, os, select, threading, unittest
from unittest.mock import patch
p=pathlib.Path(__file__).with_name('airplay-source.py')
spec=importlib.util.spec_from_file_location('sender',p)
sender=importlib.util.module_from_spec(spec); spec.loader.exec_module(sender)
class TestBridge(unittest.TestCase):
    def test_top(self):
        with patch.dict(os.environ,{'BANANA_TOP':'DSI-2'}),patch.object(sender.subprocess,'check_output',return_value='/dev/dri/card0 DSI-1 CRTC=2\n/dev/dri/card0 DSI-2 CRTC=7\n'):
            self.assertEqual(sender.top(),('/dev/dri/card0','7'))
        with patch.object(sender.subprocess,'check_output',return_value='/dev/dri/card0 DSI-2 CRTC=7\n/dev/dri/card1 DSI-2 CRTC=9\n'):
            with self.assertRaises(ValueError): sender.top()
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
if __name__=='__main__':unittest.main()
