#!/usr/bin/env python3
import source as m
import socket,threading,struct,unittest
class Test(unittest.TestCase):
    def test_negotiation(self):
        server=socket.socket();server.bind(('127.0.0.1',0));server.listen()
        result=[];errors=[]
        def test_source():
            try:
                c,(peer,_)=server.accept()
                with c:m.negotiate(c,peer,'127.0.0.1',lambda rt,peer,addr,port,udp,session:result.append((peer,port)))
            except Exception as e:errors.append(e)
        t=threading.Thread(target=test_source);t.start()
        with socket.create_connection(server.getsockname(),timeout=3) as c:
            r=m.RTSP(c);a,h,b=r.recv();self.assertTrue(a.startswith('OPTIONS '))
            # M2 before M1 response must be accepted.
            r.send('OPTIONS * RTSP/1.0',{'CSeq':'77','Require':'org.wfa.wfd1.0'})
            a2,h2,b2=r.recv();self.assertEqual(h2['cseq'],'77')
            r.respond(h)
            a,h,b=r.recv();self.assertTrue(a.startswith('GET_PARAMETER '))
            r.respond(h,body='wfd_video_formats: 00 00 01 01 00000001 00000000 00000000 00 0000 0000 00 none none\r\nwfd_client_rtp_ports: RTP/AVP/UDP;unicast 19000 0 mode=play\r\n')
            a,h,b=r.recv();self.assertIn('wfd_presentation_URL: rtsp://127.0.0.1',b);r.respond(h)
            a,h,b=r.recv();self.assertIn('wfd_trigger_method: SETUP',b);r.respond(h)
            r.send('SETUP rtsp://127.0.0.1/wfd1.0/streamid=0 RTSP/1.0',{'CSeq':'78','Transport':'RTP/AVP/UDP;unicast;client_port=19000-19001'})
            a,h,b=r.recv();self.assertIn('server_port=',h['transport'])
            r.send('PLAY rtsp://127.0.0.1/wfd1.0/streamid=0 RTSP/1.0',{'CSeq':'79','Session':h['session'].split(';')[0]})
            a,h,b=r.recv();self.assertEqual(a,'RTSP/1.0 200 OK')
        t.join(4);server.close()
        self.assertFalse(t.is_alive());self.assertFalse(errors);self.assertEqual(result,[('127.0.0.1',19000)])
    def test_rtp(self):
        ts=(b'\x47'+bytes(187))*7
        p=m.rtp_packet(ts,65537,90000,123)
        self.assertEqual(struct.unpack('!BBHII',p[:12]),(128,33,1,90000,123))
        self.assertEqual(p[12:],ts)
        with self.assertRaises(ValueError):m.rtp_packet(bytes(188),1,1,1)
    def test_bad_sink(self):
        with self.assertRaises(RuntimeError):m.capabilities('wfd_video_formats: none')
if __name__=='__main__':unittest.main()
