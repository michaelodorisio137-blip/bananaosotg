#!/usr/bin/env python3
"""Synthetic end-to-end tests; no ROM assets or network required."""
import argparse
import io
import json
from pathlib import Path
import struct
import subprocess
import sys
import shutil
import tempfile
import unittest
import zipfile
import zlib

import color_hacks as h

def number(n):
    out=bytearray()
    while True:
        x=n&127
        n >>= 7
        if not n:
            out.append(x|128)
            return bytes(out)
        out.append(x)
        n-=1

def bps(src,target,commands):
    b=b"BPS1"+number(len(src))+number(len(target))+number(0)+commands+struct.pack("<II",zlib.crc32(src),zlib.crc32(target))
    return b+struct.pack("<I",zlib.crc32(b))

def literal_bps(src,target):
    return bps(src,target,number(((len(target)-1)<<2)|1)+target)

def sourcecopy_bps(src,target):
    n=lambda l,m:number(((l-1)<<2)|m)
    return bps(src,target,n(2,0)+n(3,2)+number(6)+n(10,3)+number(0))

def row(src,target,patch,source_system="gb",output_system="gbc",**kw):
    return dict(title="Synthetic Palette",author="Synthetic",source_name="Fixture."+source_system,
     url="https://www.marcrobledo.com/fixture.bps",source_system=source_system,output_system=output_system,
     format="bps",source_size=len(src),source_sha1=h.sha1(src),source_crc32=h.crc(src),
     target_crc32=h.crc(target),patch_sha256=h.sha256(patch),**kw)

def fixture():
    src=bytes([0x31])*512
    target=bytearray(src);target[0x143]=0xc0;target[10:16]=b"abcdef"
    return src,bytes(target)

class TestColorHacks(unittest.TestCase):
    def test_bps_all_copy_modes(self):
        src=b"ABCDEFGH"
        dst=b"ABDEFABDEFABDEF"
        patch=sourcecopy_bps(src,dst)
        self.assertEqual(h.bps_apply(src,patch),dst)
        with self.assertRaises(ValueError):h.bps_apply(src[:-1]+b"I",patch)
        with self.assertRaises(ValueError):h.bps_apply(src,patch[:-1]+b"X")
        self.assertEqual(h.bps_apply(src,literal_bps(src,b"XYZ")),b"XYZ")
    def test_ips(self):
        patch=b"PATCH"+bytes.fromhex("00000400025859")+"".encode()+bytes.fromhex("00000a0000000341")+b"EOF"
        self.assertEqual(h.ips_apply(b"0123456789",patch),b"0123XY6789AAA")
        with self.assertRaises(ValueError):h.ips_apply(b"012",b"PATCH\x00")
    def test_bad_source_and_target(self):
        src,target=fixture();p=literal_bps(src,target);r=row(src,target,p)
        self.assertEqual(h.patch_rom(src,r,p),target)
        for bad in (b"x"+src[1:],src[:-1]):
            with self.assertRaises(ValueError):h.patch_rom(bad,r,p)
        with self.assertRaises(ValueError):h.patch_rom(src,{**r,"target_crc32":"00000000"},p)
        with self.assertRaises(ValueError):h.patch_rom(src,r,p[:-1]+b"X")
    def test_cli_zip_and_dedup(self):
        src,target=fixture();p=literal_bps(src,target)
        # Patch zip contains exact member; archive hash pinned before any extraction.
        with tempfile.TemporaryDirectory() as td:
            base=Path(td);root=base/"roms";state=base/"state"
            (root/"gb").mkdir(parents=True);state.mkdir()
            with zipfile.ZipFile(root/"gb"/"renamed.zip","w") as z:z.writestr("inner.gb",src)
            with zipfile.ZipFile(root/"gb"/"ambiguous.zip","w") as z:
                z.writestr("one.gb",src);z.writestr("two.gb",src)
            # Duplicate exact original not repeated.
            (root/"gb"/"original.gb").write_bytes(src)
            (root/"gb"/"wrong.gb").write_bytes(b"Q"*len(src))
            archive=io.BytesIO()
            with zipfile.ZipFile(archive,"w") as z:z.writestr("fixture.bps",p)
            body=archive.getvalue()
            r=row(src,target,p,archive_sha256=h.sha256(body),member="fixture.bps")
            (state/("patch-"+h.sha256(body)+".cache")).write_bytes(body)
            cat=base/"catalog.json";cat.write_text(json.dumps({"schema":1,"verified":[r],"candidates":[{"title":"pending"}]}))
            cmd=[sys.executable,str(Path(h.__file__)),"--catalog",str(cat),"--rom-root",str(root),"--state",str(state)]
            dry=subprocess.run(cmd+["--scan-only"],check=True,capture_output=True,text=True)
            self.assertEqual(json.loads(dry.stdout)["matching"],1)
            self.assertFalse((root/"gbc").exists())
            proc=subprocess.run(cmd,check=True,capture_output=True,text=True)
            report=json.loads(proc.stdout)
            self.assertEqual(report["installed"],1)
            self.assertEqual(report["catalog_candidates"],1)
            self.assertEqual(report["matching"],1)
            output=root/"gbc"/"Fixture (Color Hack Synthetic Palette).gbc"
            self.assertEqual(output.read_bytes(),target)
            self.assertEqual((root/"gb"/"original.gb").read_bytes(),src)
            report=json.loads(subprocess.run(cmd,check=True,capture_output=True,text=True).stdout)
            self.assertEqual(report["already_present"],1)
            self.assertEqual(report["installed"],0)
            self.assertEqual(json.loads((state/"status.json").read_text()),report)
            self.assertNotIn("renamed", (state/"status.json").read_text())
            self.assertNotIn("Fixture", (state/"status.json").read_text())
            output.write_bytes(b"do not overwrite")
            proc=subprocess.run(cmd,capture_output=True,text=True)
            self.assertEqual(proc.returncode,2)
            self.assertEqual(output.read_bytes(),b"do not overwrite")
            self.assertEqual(len(json.loads(proc.stdout)["errors"]),1)
    def test_offline_retry_and_no_partial(self):
        src,target=fixture();p=literal_bps(src,target);r=row(src,target,p)
        with tempfile.TemporaryDirectory() as td:
            base=Path(td);root=base/"roms";state=base/"state";state.mkdir()
            (root/"gb").mkdir(parents=True)
            original=root/"gb"/"orig.gb";original.write_bytes(src)
            cat={"schema":1,"verified":[r],"candidates":[]}
            calls=[]
            def fetch(_r,_s):
                calls.append(1)
                raise OSError("offline")
            report=h.scan(cat,[root],state,fetch=fetch)
            self.assertEqual(report["installed"],0)
            self.assertEqual(len(report["errors"]),1)
            self.assertEqual(list((root/"gbc").glob("*.gbc")),[])
            report=h.scan(cat,[root],state,fetch=lambda _r,_s:p)
            self.assertEqual(report["installed"],1)
            self.assertEqual(original.read_bytes(),src)
    def test_gba(self):
        source=b"x"*512;dest=b"y"*512;p=literal_bps(source,dest)
        r=row(source,dest,p,"gba","gba")
        with tempfile.TemporaryDirectory() as td:
            root=Path(td);(root/"gba").mkdir();original=root/"gba"/"gba.gba";original.write_bytes(source)
            report=h.scan({"verified":[r]},[root],root,fetch=lambda _r,_s:p)
            self.assertEqual(report["installed"],1)
            self.assertEqual((root/"gba"/"Fixture (Color Hack Synthetic Palette).gba").read_bytes(),dest)
            self.assertEqual(original.read_bytes(),source)
    @unittest.skipUnless(shutil.which("7zz"),"7-Zip not installed on test host")
    def test_7z_single_member(self):
        src,target=fixture();p=literal_bps(src,target);r=row(src,target,p)
        with tempfile.TemporaryDirectory() as td:
            root=Path(td);(root/"gb").mkdir();orig=root/"a.gb";orig.write_bytes(src)
            z=root/"gb"/"archive.7z"
            subprocess.run(["7zz","a","-t7z",str(z),str(orig)],check=True,capture_output=True)
            self.assertEqual(len(list(h.iter_roms(root,{"gb":{len(src)}},{("gb",len(src),h.crc(src))}))),1)
            report=h.scan({"verified":[r]},[root],root,fetch=lambda _r,_s:p)
            self.assertEqual(report["installed"],1)
            self.assertEqual((root/"gbc"/"Fixture (Color Hack Synthetic Palette).gbc").read_bytes(),target)
            orig2=root/"b.gb";orig2.write_bytes(src)
            subprocess.run(["7zz","a","-t7z",str(z),str(orig2)],check=True,capture_output=True)
            self.assertIsNone(h.seven_member(z))
    def test_preexisting_renamed_target(self):
        src,target=fixture();p=literal_bps(src,target);r=row(src,target,p,target_sha256=h.sha256(target),target_size=len(target))
        with tempfile.TemporaryDirectory() as td:
            root=Path(td);(root/"gb").mkdir();(root/"gbc").mkdir()
            (root/"gb"/"orig.gb").write_bytes(src)
            (root/"gbc"/"unrelated filename.gbc").write_bytes(target)
            def no_fetch(*_):raise AssertionError("existing target must not download")
            report=h.scan({"verified":[r]},[root],root,fetch=no_fetch)
            self.assertEqual(report["already_present"],1)
            self.assertEqual(report["installed"],0)
    def test_url_and_pin(self):
        for url in ("http://www.marcrobledo.com/x.bps","https://www.marcrobledo.com.evil.invalid/x.bps","https://evil.invalid/x.bps","https://user@github.com/file"):
            with self.assertRaises(ValueError):h.check_url(url)
        src,target=fixture();p=literal_bps(src,target);r=row(src,target,p)
        with tempfile.TemporaryDirectory() as td:
            cat=Path(td)/"catalog.json";cat.write_text(json.dumps({"schema":1,"verified":[{**r,"patch_sha256":"bad"}]}))
            with self.assertRaises(ValueError):h.load_catalog(cat)

if __name__=="__main__":unittest.main(verbosity=2)
