#!/usr/bin/env python3
"""Headless FlashGBX: no interactive platform prompt, no unconfirmed 5 V mode."""
import sys
from FlashGBX.FlashGBX import main
from FlashGBX.FlashGBX_CLI import FlashGBX_CLI
if "--device-port" in sys.argv:
    port=sys.argv[sys.argv.index("--device-port")+1]
    if port.startswith("azusb:"):
        from ch340_usb import install
        if "--action" not in sys.argv or sys.argv[sys.argv.index("--action")+1] not in ("backup-rom","backup-save"):
            raise SystemExit("Direct USB permits read-only cartridge operations")
        install(port)
old_connect=FlashGBX_CLI.ConnectDevice
def checked_connect(self,*args,**kwargs):
    if not old_connect(self,*args,**kwargs):return False
    dev=self.CONN
    if dev.GetName()!="GBFlash":
        print("Connected serial device is not GBFlash",flush=True)
        self.DisconnectDevice();return False
    arg=self.ARGS["argparsed"]
    state=dev.GetCartModeSwitchState() if dev.FW.get("cart_mode_switch") else False
    if state is not False:
        mode="agb" if state==1 else "dmg"
        if arg.mode and arg.mode!=mode:
            print("MODE_MISMATCH: physical cartridge switch indicates "+mode,flush=True)
            self.DisconnectDevice();return False
        arg.mode=mode
    elif arg.mode is None:
        print("MODE_REQUIRED: choose GB/GBC or GBA from Cartridge menu",flush=True)
        self.DisconnectDevice();return False
    return True
FlashGBX_CLI.ConnectDevice=checked_connect
if __name__=="__main__":sys.exit(main())
