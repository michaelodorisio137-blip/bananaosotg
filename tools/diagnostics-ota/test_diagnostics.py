import http.client
import json
from pathlib import Path
import tempfile
import threading
import unittest
from unittest.mock import patch
from http.server import HTTPServer
from urllib.error import HTTPError

import diagnostics as d
import receiver

class Diagnostics(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        for name, path in {"BASE": self.root/"diag", "LOGROOT": self.root/"logs",
                           "VERSION":self.root/"version"}.items():
            context = patch.object(d,name,path)
            context.start()
            self.addCleanup(context.stop)
        d.LOGROOT.mkdir()
        d.VERSION.write_text("3.0.23")
        self.read = "r"*40
        self.pair = {"endpoint":"https://receiver.example/v1/report","token":"w"*40}
        self.doc = {"schema":1,"id":"a"*32,"firmware":"3.0.23","app":"n64-standalone",
                    "duration_s":30,"exit":0,"metrics":{"lcd_fps":4.2}}

    def test_off_and_repair(self):
        d.add_report(self.doc,self.pair)
        self.assertEqual(d.flush(lambda *a: self.fail("Off should never connect")),"off")
        d.set_pair(self.pair)
        d.add_report(self.doc,self.pair)
        self.assertEqual(d.status(),{"state":"queued","pending":1})
        self.assertEqual(d.flush(lambda *a: self.fail("Paired alone must not upload")),"off")
        self.assertIn("Upload requested", d.request_upload())
        def offline(*a): raise TimeoutError
        self.assertEqual(d.flush(offline),"retry")
        self.assertEqual(d.status(),{"state":"retry","pending":1})
        def unpaired(*a): raise HTTPError(self.pair["endpoint"],401,"",{},None)
        self.assertEqual(d.flush(unpaired),"pairing_required")
        call = []
        self.assertEqual(d.flush(lambda doc, pair: call.append((doc,pair)) or True),"sent")
        self.assertEqual(call,[(self.doc,self.pair)])
        self.assertEqual(d.status(),{"state":"sent","pending":0})
        d.add_report(self.doc,self.pair)
        d.set_pair({"endpoint":self.pair["endpoint"],"token":"x"*40})
        self.assertEqual(d.status()["pending"],0)
        d.set_pair()
        self.assertEqual(d.status()["state"],"off")

    def test_reject_unexpected_fields_and_clear_stale(self):
        for val in [float("inf"),float("nan"),"SECRET",True,1<<9999]:
            self.assertFalse(d.sane_report(dict(self.doc,metrics={"lcd_fps":val})))
        self.assertFalse(d.sane_report(dict(self.doc,raw_log="user@example.com")))
        self.assertFalse(d.valid_endpoint("http://host/v1/report"))
        self.assertFalse(d.valid_endpoint("https://host/v1/report?token=secret"))
        self.assertFalse(d.valid_endpoint("https://user@host/v1/report"))
        p = d.LOGROOT/"n64-experimental.log"
        p.write_text("PRIVATE /data/roms/Mario.z64 token=_secret\n")
        before = d.snapshot("n64-standalone")
        self.assertEqual(d.metrics("n64-standalone",before),{})
        p.write_text("PRIVATE /data/roms/Mario.z64 token=_secret\n"
                     "LCD 4.5 FPS GPU VI 10.0 fields/s CPU 152.0 steps/s RSP 81 inst/s GL batches 42\n"
                     "[profile ms/interval] frames=3 wall=125 guest_other=52 rsp_idle_batches=6 gl=12 resolve=7 emu_pct=12.2 email=111\n")
        expect = {"lcd_fps":4.5,"fields_per_second":10,"cpu_steps_per_second":152,"rsp_steps_per_second":81,
                  "frames":3,"wall":125,"guest_other":52,"rsp_idle_batches":6,"gl":12,"resolve":7,"emu_pct":12.2}
        self.assertEqual(d.metrics("n64-standalone",before),expect)
        p.unlink()
        p.symlink_to(d.VERSION)
        self.assertEqual(d.metrics("n64-standalone",{}),{})

    def test_michael64_split_is_numeric_and_bound_to_one_interval(self):
        p = d.LOGROOT/"n64-experimental.log"
        old = "[profile ms/interval] frames=3 wall=1000 emu_pct=12.2"
        split = "[cpu/rsp ms/interval] frames=3 cpu_io_ms=421.5 rsp_est_ms=120.4 rsp_samples=47 rsp_eligible=6016"
        p.write_text(old + " cpu_io_ms=456\n" + split + "\n")
        result = d.metrics("n64-standalone", {})
        self.assertEqual({key: result[key] for key in d.SPLIT_METRICS},
                         dict(cpu_io_ms=421.5, rsp_est_ms=120.4, rsp_samples=47, rsp_eligible=6016))
        self.assertTrue(d.sane_report(dict(self.doc,metrics=result)))
        for tail in (
            old + "\n",
            old + "\n" + split.replace("frames=3","frames=4") + "\n",
            old + "\n" + split + " path=/data/private\n",
            old + "\n" + split.replace("rsp_samples=47","rsp_samples=9999") + "\n",
            old + "\nOTHER\n" + split + "\n",
        ):
            with self.subTest(tail=tail):
                p.write_text(old + "\n" + split + "\n" + tail)
                self.assertFalse(d.metrics("n64-standalone", {}).keys() & d.SPLIT_METRICS)
        p.write_text(old + "\n" + split + "\n" + old + "\n"
                     "[cpu/rsp ms/interval] frames=3 cpu_io_ms=-1 rsp_est_ms=-1 rsp_samples=1 rsp_eligible=39\n")
        result = d.metrics("n64-standalone", {})
        self.assertEqual(result["rsp_samples"], 1)
        self.assertEqual(result["rsp_eligible"], 39)
        self.assertNotIn("cpu_io_ms", result)
        self.assertNotIn("rsp_est_ms", result)
        newer = d.LOGROOT/"n64-64dd.log"
        newer.write_text(old + "\n" + split + "\n")
        self.assertEqual(d.metrics("64dd-library", {})["rsp_samples"], 47)

    def test_ds_gba_clocks_do_not_copy_file_paths_or_core_names(self):
        text = ("system=nds\ncore=/private/file/player_name\n"
                "/sys/devices/system/cpu/cpufreq/policy0/scaling_cur_freq=1416000\n"
                "/sys/devices/system/cpu/cpufreq/policy4/scaling_cur_freq=1800000\n"
                "/sys/class/devfreq/fde60000.gpu/cur_freq=800000000\n")
        (d.LOGROOT/"nds-performance.log").write_text(text)
        (d.LOGROOT/"gba-performance.log").write_text(text)
        metrics={"cpu_peak_khz":1800000,"gpu_clock_hz":800000000}
        self.assertEqual(d.metrics("nds",{}),metrics)
        self.assertEqual(d.metrics("t2mgba",{}),metrics)
        with patch.dict(d.os.environ,{"BANANA_SYSTEM":"gba"}):
            self.assertEqual(d.metrics("retroarch",{}),metrics)
        with patch.dict(d.os.environ,{"BANANA_SYSTEM":"snes"}):
            self.assertEqual(d.metrics("retroarch",{}),{})

    def test_send_button_authorizes_only_current_reports(self):
        d.set_pair(self.pair)
        d.add_report(self.doc,self.pair)
        d.request_upload()
        d.add_report(dict(self.doc,id="b"*32), self.pair)
        got=[]
        self.assertEqual(d.flush(lambda doc, pair: got.append(doc["id"]) or True),"sent")
        self.assertEqual(got,["a"*32])
        self.assertEqual(d.flush(lambda *a: self.fail("No background upload of later reports")),"off")
        self.assertEqual(d.status()["pending"],1)

    def test_report_limit(self):
        d.set_pair(self.pair)
        with patch.object(d,"MAX_REPORTS",3):
            for n in range(8):
                d.add_report(dict(self.doc,id=f"{n:032x}"),self.pair)
        self.assertEqual(d.status()["pending"],3)

    def test_receiver(self):
        p = d.LOGROOT/"n64-experimental.log"
        p.write_text("[profile ms/interval] frames=3 wall=1023 emu_pct=12.2\n"
                     "[cpu/rsp ms/interval] frames=3 cpu_io_ms=425.5 rsp_est_ms=120.4 rsp_samples=47 rsp_eligible=6016\n")
        self.doc["metrics"] = d.metrics("n64-standalone", {})
        self.assertEqual(self.doc["metrics"]["rsp_est_ms"], 120.4)
        ready = threading.Event()
        port = []
        server = []
        def host():
            s = HTTPServer(("127.0.0.1",0), receiver.make_handler(self.root/"test.db",self.pair["token"],self.read))
            server.append(s)
            port.append(s.server_port)
            ready.set()
            s.serve_forever()
            s.server_close()
        t = threading.Thread(target=host,daemon=True)
        t.start()
        self.assertTrue(ready.wait(4))
        self.addCleanup(t.join,4)
        self.addCleanup(server[0].shutdown)
        def request(method,path,token=None,doc=None):
            conn = http.client.HTTPConnection("127.0.0.1",port[0],timeout=3)
            hdr = {} if token is None else {"Authorization":"Bearer "+token}
            if doc is not None: hdr["Content-Type"]="application/json"
            conn.request(method,path,body=json.dumps(doc) if doc is not None else None,headers=hdr)
            r=conn.getresponse()
            out = (r.status,r.read())
            conn.close()
            return out
        self.assertEqual(request("GET","/healthz")[0],204)
        self.assertEqual(request("POST","/v1/report",None,self.doc)[0],401)
        self.assertEqual(request("POST","/v1/report",self.read,self.doc)[0],401)
        self.assertEqual(request("POST","/v1/report",self.pair["token"],dict(self.doc,raw_log="private"))[0],422)
        self.assertEqual(request("POST","/v1/report",self.pair["token"],self.doc)[0],201)
        self.assertEqual(request("POST","/v1/report",self.pair["token"],self.doc)[0],204)
        self.assertEqual(request("GET","/v1/reports",self.pair["token"])[0],401)
        code,docs=request("GET","/v1/reports",self.read)
        self.assertEqual((code,json.loads(docs)),(200,[self.doc]))

if __name__=="__main__":
    unittest.main(verbosity=2)
