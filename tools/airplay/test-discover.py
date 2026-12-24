import struct, unittest
import discover
class TestDNS(unittest.TestCase):
    def test_records(self):
        service=discover.wire_name(discover.SERVICE)
        n=discover.wire_name('Living Room._airplay._tcp.local.')
        host=discover.wire_name('tv.local.')
        def rr(name,typ,data):
            return name+struct.pack('!HHIH',typ,1,120,len(data))+data
        def txt(x):x=x.encode(); return bytes([len(x)])+x
        pkt=struct.pack('!6H',0,0x8400,0,4,0,0)+rr(service,12,n)+rr(n,33,struct.pack('!HHH',0,0,7000)+host)+rr(n,16,txt('deviceid=AA:BB:CC:DD:EE:FF'))+rr(host,1,bytes([192,168,1,15]))
        rec=discover.records(pkt)
        self.assertEqual(rec[0],(discover.SERVICE,12,'Living Room._airplay._tcp.local.'))
        self.assertEqual(rec[1][2],(7000,'tv.local.'))
        self.assertEqual(rec[2][2]['deviceid'],'AA:BB:CC:DD:EE:FF')
        self.assertEqual(rec[3][2],'192.168.1.15')
    def test_pointer(self):
        self.assertEqual(discover.name(b'\x03foo\x00\xc0\x00',5),('foo.',7))
        with self.assertRaises(ValueError):discover.name(b'\xc0\x00',0)
if __name__=='__main__':unittest.main()
