#!/usr/bin/env python3
"""Physical GBFlash cartridge session; never flash ROM; verified save writeback."""
import fcntl, hashlib, os, shutil, subprocess, sys, tempfile, time
from pathlib import Path

DATA=Path("/data/banana/cartridges")
RUN=Path("/run/banana")
RUNTIME=Path("/usr/lib/azeez-cart")
LOG=Path("/data/banana/launch-logs/cartridge.log")
USB_IDS={("16c0","27dd"),("1a86","7523")}
def status(message):
    print(message,flush=True)
    RUN.mkdir(parents=True,exist_ok=True)
    (RUN/"cartridge-status").write_text(message+"\n")
def digest(path):
    with path.open("rb") as f:
        return hashlib.file_digest(f,"sha256").hexdigest()
def usb_inventory():
    out=[]
    for p in Path("/sys/bus/usb/devices").glob("*"):
        try:
            pair=((p/"idVendor").read_text().strip().lower(),(p/"idProduct").read_text().strip().lower())
        except OSError:continue
        desc=[]
        for k in ("manufacturer","product","speed"):
            try:desc.append((p/k).read_text().strip())
            except OSError:pass
        out.append((p,pair," ".join(desc)))
    return out
def devices():
    out=[]
    for node in Path("/sys/class/tty").glob("tty*"):
        if not node.name.startswith(("ttyACM","ttyUSB")):continue
        resolved=node.resolve()
        for parent in (resolved,*resolved.parents):
            try:pair=((parent/"idVendor").read_text().strip().lower(),(parent/"idProduct").read_text().strip().lower())
            except OSError:continue
            if pair in USB_IDS:
                dev=Path("/dev")/node.name
                if not dev.exists():
                    # Some minimal rootfs hotplug configurations omit serial nodes.
                    # Use the kernel-assigned device number, never a guessed number.
                    try:
                        import stat
                        major,minor=map(int,(node/"dev").read_text().strip().split(":"))
                        os.mknod(dev,stat.S_IFCHR|0o600,os.makedev(major,minor))
                        print("Created missing serial node",dev,major,minor,flush=True)
                    except (OSError,ValueError) as e:print("Serial node creation:",e,flush=True)
                if dev.exists():out.append((str(dev),str(parent)))
            break
    # Native tty wins. Fall back only for a specifically unbound CH340 device.
    if not out:
        from ch340_usb import usb_candidates
        out.extend((port,physical) for port,physical,_,_ in usb_candidates())
    return sorted(set(out))

def recover_serial():
    # Do not unbind or reset the hub, storage, or any unrelated USB device.
    # Retry the kernel's normal matching for an unbound reader interface only.
    for p,pair,desc in usb_inventory():
        if pair not in USB_IDS:continue
        try:(p/"power/control").write_text("on")
        except OSError:pass
        for interface in p.glob(p.name+":*"):
            if (interface/"driver").is_symlink():continue
            try:
                (Path("/sys/bus/usb/drivers_probe")).write_text(interface.name)
                print("Reprobed reader interface",interface.name,flush=True)
            except OSError as e:print("Reader interface reprobe",interface.name,e,flush=True)

def usb_diagnostics():
    for p,pair,desc in usb_inventory():
        print("USB",p.name,":".join(pair),desc,flush=True)
        if pair in USB_IDS:
            for interface in p.glob(p.name+":*"):
                print("Reader interface",interface.name,"driver",
                      str((interface/"driver").resolve()) if (interface/"driver").is_symlink() else "UNBOUND",flush=True)
    for item in ("usbserial","ch341","cdc_acm"):
        print("Kernel module",item,(Path("/sys/module")/item).exists(),flush=True)
    try:
        r=subprocess.run(["dmesg"],capture_output=True,text=True,timeout=3)
        print("Kernel USB/serial messages:",flush=True)
        print("\n".join(line for line in r.stdout.splitlines() if any(k in line.lower() for k in ("usb","ch341","cdc_acm","ttyacm","ttyusb")))[-12000:],flush=True)
    except (OSError,subprocess.TimeoutExpired) as e:print("Kernel diagnostics:",e,flush=True)

def discover():
    status("Detecting USB reader and loading serial drivers")
    for mod in ("usbserial","ch341","cdc_acm"):
        try:
            r=subprocess.run(["modprobe",mod],capture_output=True,text=True,timeout=5)
            print("modprobe",mod,r.returncode,r.stderr.strip(),flush=True)
        except (OSError,subprocess.TimeoutExpired) as e:print("modprobe",mod,e,flush=True)
    end=time.monotonic()+12
    last_reprobe=0
    while True:
        found=devices()
        if found or time.monotonic()>=end:break
        if time.monotonic()-last_reprobe>=2:
            recover_serial()
            last_reprobe=time.monotonic()
        time.sleep(.25)
    usb_diagnostics()
    print("Serial readers",found,flush=True)
    if not found:
        if any(pair in USB_IDS for _,pair,_ in usb_inventory()):
            raise RuntimeError("GBFlash USB detected but no serial interface. Check kernel CH341 or CDC ACM support. See cartridge.log.")
        raise RuntimeError("GBFlash not enumerated on USB. Check data connection or OTG host mode. See cartridge.log.")
    return found
def cli(port,action,target,mode=None):
    if action not in {"backup-rom","backup-save","restore-save"}: raise ValueError("invalid action")
    args=[sys.executable,"/usr/share/azeez-cart/flash_cli.py",
          "--cli","--no-plugins","--language","en","--cfgdir","appdata",
          "--device-port",port,"--action",action]
    if mode: args += ["--mode",mode]
    if action=="restore-save": args += ["--overwrite"]
    args += [str(target)]
    env=os.environ.copy()
    env.update(HOME=str(DATA),XDG_CONFIG_HOME=str(DATA/"config"),PYTHONDONTWRITEBYTECODE="1")
    # Keep actual CLI output and a readable error, including the platform prompt.
    env["PYTHONUNBUFFERED"]="1"
    print("FlashGBX",action,"port",port,"mode",mode,flush=True)
    with tempfile.TemporaryFile() as output:
        result=subprocess.run(args,env=env,stdin=subprocess.DEVNULL,stdout=output,stderr=subprocess.STDOUT,timeout=900)
        output.seek(0); raw=output.read().decode("utf-8",errors="replace")
    print(raw,flush=True)
    if result.returncode:
        if "MODE_REQUIRED:" in raw:raise RuntimeError("Select Play GB or GBC or Play GBA in Cartridge menu.")
        if "MODE_MISMATCH:" in raw:raise RuntimeError("Selected platform does not match the GBFlash switch.")
        if "firmware version" in raw and "not supported" in raw:raise RuntimeError("GBFlash firmware unsupported by FlashGBX. See cartridge.log.")
        raise RuntimeError("FlashGBX "+action+" failed (exit "+str(result.returncode)+"). See cartridge.log.")
def rom_file(folder):
    files=[p for p in folder.iterdir() if p.is_file() and p.suffix.lower() in (".gb",".gbc",".gba")]
    if len(files)!=1: raise RuntimeError("Expected exactly one cartridge ROM")
    p=files[0]
    with p.open("rb") as f: head=f.read(0x150)
    if p.suffix.lower()==".gba":
        if len(head)<0xc0 or head[0xb2]!=0x96 or ((-sum(head[0xa0:0xbd])-0x19)&255)!=head[0xbd] or not 32768<=p.stat().st_size<=33554432:
            raise RuntimeError("Invalid GBA header or ROM length")
        return p,"gba","agb"
    if len(head)<0x150 or ((-sum(head[0x134:0x14d])-25)&255)!=head[0x14d]:
        raise RuntimeError("Invalid GB/GBC header")
    sizes={**{i:32768<<i for i in range(9)},0x52:72*16384,0x53:80*16384,0x54:96*16384}
    if sizes.get(head[0x148])!=p.stat().st_size: raise RuntimeError("Unexpected GB ROM size")
    return p,("gbc" if head[0x143] in (0x80,0xc0) else "gb"),"dmg"
def safe_save(path):
    return path.is_file() and 0<path.stat().st_size<=1024*1024
def unchanged_cart(port,physical,mode,session,romhash,original):
    if devices()!=[(port,physical)]: raise RuntimeError("Reader disconnected or changed; refusing write")
    recheck=session/"recheck"; recheck.mkdir()
    cli(port,"backup-rom",recheck,mode)
    p,_,_=rom_file(recheck)
    if digest(p)!=romhash: raise RuntimeError("Cartridge changed; refusing write")
    current=session/"before-write.sav"
    cli(port,"backup-save",current,mode)
    if not safe_save(current) or digest(current)!=digest(original):
        raise RuntimeError("Physical save changed or could not be verified; refusing write")
    if devices()!=[(port,physical)]: raise RuntimeError("Reader disconnected; refusing write")

def export_album(save,backup):
    """Only export non-deleted, nonempty album photos, never upload automatically."""
    from FlashGBX.PocketCamera import PocketCamera
    if save.stat().st_size!=131072:return
    camera=PocketCamera()
    camera.IMAGES=[None]*32
    if not camera.LoadFile(str(save)):return
    camera.SetPalette(0)
    out=Path("/data/screenshots/Game Boy Camera")/backup.name
    out.mkdir(parents=True,exist_ok=True)
    for n in range(30):
        if camera.IsDeleted(n) or camera.IsEmpty(n):continue
        camera.ExportPicture(n,str(out/("Photo-%02d.png"%(n+1))),scale=1)
        camera.ExportPicture(n,str(out/("Photo-%02d-upload.png"%(n+1))),scale=8)
    os.sync()
    status("Game Boy Camera album exported to "+str(out))
def run_camera(cmd,env,port,rom,original,tmp):
    d=tmp/"camera";d.mkdir()
    env.update(AZ_GB_CAMERA_DIR=str(d),AZ_GB_CAMERA_ROM=str(rom),AZ_GB_CAMERA_SAVE=str(original),
               HOME=str(DATA),XDG_CONFIG_HOME=str(DATA/"config"))
    worker=subprocess.Popen([sys.executable,"/usr/share/azeez-cart/camera.py",
        "--cli","--no-plugins","--language","en","--cfgdir","appdata",
        "--device-port",port,"--mode","dmg","--action","gbcamera-live-image"],
        env=env,stdin=subprocess.DEVNULL)
    try:
        end=time.monotonic()+30
        while not (d/"ready").exists():
            if worker.poll() is not None or (d/"error").exists() or time.monotonic()>=end:
                raise RuntimeError("Physical camera initialization failed; GBFlash firmware L16+ and CLK required")
            time.sleep(.05)
        result=subprocess.run(cmd,env=env)
    finally:
        (d/"stop").touch()
        try: rc=worker.wait(timeout=60)
        except subprocess.TimeoutExpired:
            worker.terminate();worker.wait(timeout=10);rc=1
    if rc or not (d/"closed").exists():
        raise RuntimeError("Camera scratch verification failed; original backup and local emulator save retained")
    return result

def session(link=None,requested_mode=None):
    DATA.mkdir(parents=True,exist_ok=True); RUN.mkdir(parents=True,exist_ok=True)
    with (RUN/"cartridge.lock").open("w") as lock:
        fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
        status("Detecting GBFlash USB reader")
        try:found=discover()
        except RuntimeError:
            if link and link[0]=="transfer":
                return subprocess.run(link[1:],env={**os.environ,"AZ_CART_ACTIVE":"1"}).returncode
            raise
        if len(found)!=1:raise RuntimeError("Connect exactly one GBFlash reader")
        port,physical=found[0]
        if port.startswith("azusb:") and link:raise RuntimeError("Direct USB prototype supports standalone cartridge play only")
        status("Reading inserted cartridge — leave it connected")
        with tempfile.TemporaryDirectory(prefix="azcart-",dir=RUN) as d:
            tmp=Path(d); dump=tmp/"rom";dump.mkdir()
            cli(port,"backup-rom",dump,requested_mode)
            p,system,mode=rom_file(dump); romhash=digest(p)
            persistent=DATA/romhash
            persistent.mkdir(exist_ok=True)
            backup=Path(tempfile.mkdtemp(prefix=time.strftime("%Y%m%d-%H%M%S")+"-",dir=persistent))
            original=backup/"original.sav"
            status("Reading original cartridge save")
            with p.open("rb") as f: header=f.read(0x150)
            no_save=(mode=="dmg" and header[0x149]==0 and header[0x147] not in (5,6,0x0f,0x10,0x20,0x22,0xfc,0xfd,0xfe,0xff))
            if not no_save:cli(port,"backup-save",original,mode)
            has_save=safe_save(original)
            if not has_save and not no_save and mode=="dmg":
                raise RuntimeError("Could not read physical cartridge save; no write attempted")
            # For ambiguous/unrecognized save chips, permit play but do not write.
            if not has_save: status("No readable cartridge save; game will run without cartridge writeback")
            name="azcart-"+backup.name+"-"+romhash[:12]
            rom=tmp/(name+"."+system);p.rename(rom)
            if link:
                if link[0]=="transfer" and system not in ("gb","gbc"):raise RuntimeError("Transfer Pak requires a GB/GBC cartridge")
                if link[0]=="slot2" and system!="gba":raise RuntimeError("DS Slot-2 requires a GBA cartridge")
                if not has_save:raise RuntimeError("Linked cartridge requires a verified original save")
                save=backup/"linked.sav";cmd=link[1:]
            elif system=="gba":
                save=Path("/data/saves/gba")/(name+".srm")
                cmd=["/usr/libexec/banana/run-retroarch","mgba_integer",str(rom)]
            else:
                save=backup/"emulator.sav"
                try: res=Path("/data/banana/gameman.mode").read_text().strip()
                except OSError: res="240"
                if res not in ("144","240","480"):res="240"
                cmd=["/usr/bin/gameman",str(rom),res,"/usr/share/gameman",str(save)]
            save.parent.mkdir(parents=True,exist_ok=True)
            if save.exists(): raise RuntimeError("Unexpected existing session save")
            if has_save: shutil.copyfile(original,save)
            os.sync()
            env=os.environ.copy()
            if link:
                env["AZ_CART_ACTIVE"]="1"
                if link[0]=="transfer":env.update(AZ_TRANSFER_ROM=str(rom),AZ_TRANSFER_SAVE=str(save),BANANA_SYSTEM="n64")
                else:env.update(AZ_SLOT2_ROM=str(rom),AZ_SLOT2_SAVE=str(save),AZ_DS_SLOT2="physical",BANANA_SYSTEM="nds")
            else:env["BANANA_SYSTEM"]=system
            env["SDL_VIDEODRIVER"]="kmsdrm"
            # Cartridge launcher is a standalone application, not a DRM-lease game panel.
            if not link:
                for k in ("BANANA_DRM_LEASE_FD","BANANA_RA_CMD","BANANA_RA_OUT"):env.pop(k,None)
            status("Playing "+p.stem+" — leave cartridge connected until save verification finishes")
            with rom.open('rb') as f: header=f.read(0x150)
            camera=(not link and mode=='dmg' and header[0x147]==0xfc)
            if camera and port.startswith("azusb:"):raise RuntimeError("Direct USB live camera requires separate hardware validation")
            if camera and (not has_save or original.stat().st_size!=131072):
                raise RuntimeError('Camera requires a verified 128 KiB original album backup')
            result=run_camera(cmd,env,port,rom,original,tmp) if camera else subprocess.run(cmd,env=env)
            if result.returncode:raise RuntimeError("Emulator launch or exit failed (code "+str(result.returncode)+"); original save preserved.")
            if safe_save(save):
                updated=backup/"updated.sav";shutil.copyfile(save,updated);os.sync()
            else:
                if has_save: raise RuntimeError("Emulator did not produce a save; original preserved")
                return
            if camera:
                try: export_album(updated,backup)
                except Exception as e: print('Album export failed:',e,flush=True)
            if result.returncode: raise RuntimeError("Emulator did not exit cleanly; local save retained, no cartridge write")
            if not has_save: return
            if port.startswith("azusb:"):
                status("Save preserved locally; direct USB physical writeback disabled pending hardware validation")
                return
            if digest(updated)==digest(original): status("Save unchanged");return
            if updated.stat().st_size!=original.stat().st_size:
                raise RuntimeError("Save layout/size differs; local save retained; refusing unsafe cartridge write")
            status("Checking cartridge identity and original save before write")
            unchanged_cart(port,physical,mode,tmp,romhash,original)
            status("Writing updated save — do not unplug")
            cli(port,"restore-save",updated,mode)
            verified=backup/"verified.sav"
            cli(port,"backup-save",verified,mode)
            if not safe_save(verified) or digest(verified)!=digest(updated):
                raise RuntimeError("Cartridge save verification failed; both backup files retained")
            status("Cartridge save written and verified")
            os.sync()
if __name__=="__main__":
    try:
        args=sys.argv[1:]
        explicit=args[0] if args and args[0] in ("dmg","agb") else None
        link=args if args and args[0] in ("transfer","slot2") else None
        sys.exit(session(link,explicit) or 0)
    except Exception as e:
        import traceback
        traceback.print_exc()
        message="Cartridge error: "+str(e)
        status(message)
        try:
            subprocess.run([sys.executable,"/usr/share/azeez-cart/error_screen.py",message],timeout=20)
        except Exception as display_error:print("Error display:",display_error,flush=True)
        sys.exit(1)
