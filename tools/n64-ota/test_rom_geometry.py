import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
import zipfile

from rom_geometry import identify, reference


def header(code, rev, crc1, crc2, mask=0):
    b = bytearray(64)
    b[:4] = bytes.fromhex("80371240")
    b[0x10:0x18] = bytes.fromhex(crc1 + crc2)
    b[0x3b:0x3f] = code.encode("ascii")
    b[0x3f] = rev
    return bytes(b[i ^ mask] for i in range(64))


class GeometryTest(unittest.TestCase):
    def test_wave_race_all_orders_and_modes(self):
        for mask in (0, 1, 3):
            ref = reference(header("NWRE", 1, "492F4B61", "04E5146A", mask))
            self.assertEqual(ref["framebuffer"], (320, 240))
            self.assertEqual(ref["areas"]["title_attract_single_player"]["content_size"], (303, 199))
            self.assertEqual(ref["areas"]["title_attract_single_player"]["margins_ltrb"], (8, 20, 9, 21))
            self.assertEqual(ref["areas"]["two_player_frame"]["content_size"], (303, 217))

    def test_mario_main_gameplay(self):
        ref = reference(header("NSME", 0, "635A2BFF", "8B022326"))
        self.assertEqual(ref["areas"]["main_gameplay_scissor"]["content_size"], (320, 224))

    def test_bad_or_unknown_identity(self):
        for key in [("NWRE",0,"492F4B61","04E5146A"),
                    ("NWRP",1,"492F4B61","04E5146A"),
                    ("NWRE",1,"492F4B61","00000000")]:
            ref = reference(header(*key))
            self.assertEqual(ref["status"], "unknown")
            self.assertNotIn("areas", ref)
        with self.assertRaises(ValueError):
            identify(b"\0" * 64)
        with self.assertRaises(ValueError):
            identify(b"\x80\x37\x12\x40")

    def test_bulk_lookup_raw_and_zip(self):
        with tempfile.TemporaryDirectory() as directory:
            raw = Path(directory, "unrelated filename.n64")
            archive = Path(directory, "compressed.zip")
            raw.write_bytes(header("NWRE", 1, "492F4B61", "04E5146A", 3))
            with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as z:
                z.writestr("nested/mario.v64", header("NSME", 0, "635A2BFF", "8B022326", 1))
            script = Path(__file__).with_name("rom_geometry.py")
            result = subprocess.check_output([sys.executable, str(script), str(raw), str(archive)], text=True)
            self.assertEqual([json.loads(line)["id"] for line in result.splitlines()], ["NWRE", "NSME"])


if __name__ == "__main__":
    unittest.main()
