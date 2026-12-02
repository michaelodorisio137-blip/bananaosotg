#!/usr/bin/env python3
"""Pass camera register requests to real Game Boy Camera; preserve scratch RAM."""
import os, sys, time
from pathlib import Path
from FlashGBX.FlashGBX import main
from FlashGBX.FlashGBX_CLI import FlashGBX_CLI
from FlashGBX.PocketCamera import PocketCameraCapture
def atomic(path,data):
    tmp=path.with_suffix(".new")
    tmp.write_bytes(data);tmp.replace(path)
def bridge(self,args):
    d=Path(os.environ["AZ_GB_CAMERA_DIR"])
    original=Path(os.environ["AZ_GB_CAMERA_SAVE"]).read_bytes()
    header=Path(os.environ["AZ_GB_CAMERA_ROM"]).open("rb").read(0x150)
    if len(original)!=131072 or len(header)!=0x150 or header[0x147]!=0xfc:
        raise RuntimeError("Camera backup or ROM invalid")
    dev=self.CONN
    dev.SetMode("DMG")
    camera=PocketCameraCapture(dev)
    try:
        with camera:
            if camera.HEADER!=header: raise RuntimeError("Camera cartridge changed")
            dev._cart_write(0x0000,0x0a)
            dev._cart_write(0x4000,0)
            scratch=bytes(camera.ReadRAM(0,0x1000))
            if scratch!=original[:0x1000]:
                raise RuntimeError("Camera scratch differs from original backup")
            atomic(d/"ready",b"ready")
            touched=False
            try:
                while not (d/"stop").exists():
                    req=d/"request"
                    if not req.exists():
                        time.sleep(.005);continue
                    regs=req.read_bytes();req.unlink()
                    if len(regs)!=0x36: raise RuntimeError("Invalid camera registers")
                    camera.CheckCamera()
                    dev._cart_write(0x4000,0x10)
                    camera.WriteRAM(1,regs[1:])
                    exposure=int.from_bytes(regs[2:4],"big")
                    touched=True
                    camera.WriteRAM(0,[(regs[0]&6)|1])
                    clocks=32446+(0 if regs[1]&0x80 else 512)+16*exposure+1024
                    if dev._clk_toggle(clocks,frequency=1) is False:
                        raise IOError("Camera clock failed")
                    if camera.ReadRAM(0,1)[0]&1:
                        time.sleep(.1)
                        if camera.ReadRAM(0,1)[0]&1:raise TimeoutError("Camera busy")
                    dev._cart_write(0x4000,0)
                    data=bytes(camera.ReadRAM(0x100,0xe00))
                    atomic(d/"response",data)
            finally:
                if touched:
                    # The real sensor writes its last-seen scratch into bank 0.
                    # Restore exactly the pre-session bytes, not any album bank.
                    camera.CheckCamera()
                    dev._cart_write(0x4000,0)
                    camera.WriteRAM(0,scratch)
                    if bytes(camera.ReadRAM(0,0x1000))!=scratch:
                        raise IOError("Camera scratch restore failed; original backup retained")
            dev._cart_write(0x0000,0)
        atomic(d/"closed",b"verified")
        return 0
    except Exception as e:
        atomic(d/"error",str(e).encode());print("Camera error:",e,flush=True)
        return 1
FlashGBX_CLI.CaptureCameraImage=bridge
if __name__=="__main__": main()
