from types import SimpleNamespace
import unittest
from bench_compare import compare, read_result

def sample(play_ms=900, image="1a", rsp="123.4"):
    return f"""RDP OpenGL ES 3.2 renderer=Test GPU binding=pbuffer
steps=187500000 frames=298 rsp=12 ready=1 image={image} audio=2 ram=3 cpu=4
boot_seconds=2.5 nominal_seconds=2 native_ops=1 linked_ops=1
RDP compute batches=500 active=1
[rsp probe] stage=64dd_boot wall_ms=2500 rsp_est_ms=100 samples=30 eligible=100
PASS: authentic empty-drive IPL waits for Start, retains completed image across reset, and produces a new cartridge frame at +187500000 guest cycles
[rsp probe] stage=first_cartridge_frame wall_ms=2500 rsp_est_ms=-1 samples=1 eligible=3
title_steps=180000000 title_frames=57 image=5 audio=6 ram=7
[rsp probe] stage=cartridge_title wall_ms={play_ms} rsp_est_ms={rsp} samples=30 eligible=120
"""

class ReplayTest(unittest.TestCase):
    def test_order_and_results(self):
        opts = SimpleNamespace(baseline="base",candidate="new",ipl="ipl",rom="rom",
                               renderer="hardware",rounds=2,timeout=10)
        labels = []
        def run(args,**kwargs):
            name=args[0]
            labels.append(name)
            return SimpleNamespace(stdout=sample(play_ms=1000 if name=="base" else 800),returncode=0)
        r=compare(opts,run)
        self.assertEqual(labels,["base","new","new","base","base","new"])
        self.assertEqual(r["matching_frames"], {"64dd_boot":298,"cartridge_title":57})
        self.assertEqual(r["phases"]["cartridge_title"]["paired_speedup_median_pct"],25)
        self.assertNotIn("rsp_est_ms",r["raw_timings"]["baseline"][0]["first_cartridge_frame"])
        self.assertEqual(r["renderer_active"],"Test GPU")

    def test_changed_image_and_gpu_fallback_fail_closed(self):
        opts = SimpleNamespace(baseline="base",candidate="new",ipl="ipl",rom="rom",
                               renderer="hardware",rounds=2,timeout=10)
        def run(args,**kwargs):
            return SimpleNamespace(stdout=sample(image="10" if args[0]=="base" else "11"),returncode=0)
        with self.assertRaisesRegex(ValueError,"Replay changed: image"):
            compare(opts,run)
        with self.assertRaisesRegex(ValueError,"Requested GPU"):
            read_result(sample().replace("active=1","active=0"),"hardware")

if __name__ == "__main__":
    unittest.main()
