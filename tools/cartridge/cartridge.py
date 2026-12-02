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
def devices():
    out=[]
    for node in Path("/sys/class/tty").glob("tty*"):
        if not node.name.startswith(("ttyACM","ttyUSB")): continue
        for parent in (node.resolve(),*node.resolve().parents):
            try: pair=((parent/"idVendor").read_text().strip(),(parent/"idProduct").read_text().strip())
            except OSError: continue
            if pair in USB_IDS and (Path("/dev")/node.name).exists():
                out.append(("/dev/"+node.name,str(parent)))
            break
    return out
def cli(port,action,target,mode=None):
    if action not in {"backup-rom","backup-save","restore-save"}: raise ValueError("invalid action")
    args=[sys.executable,"-c","from FlashGBX.FlashGBX import main; main()",
          "--cli","--no-plugins","--language","en","--cfgdir","appdata",
          "--device-port",port,"--action",action]
    if mode: args += ["--mode",mode]
    if action=="restore-save": args += ["--overwrite"]
    args += [str(target)]
    env=os.environ.copy()
    env.update(HOME=str(DATA),XDG_CONFIG_HOME=str(DATA/"config"),PYTHONDONTWRITEBYTECODE="1")
    subprocess.run(args,env=env,stdin=subprocess.DEVNULL,check=True,timeout=900)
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

def session(link=None):
    DATA.mkdir(parents=True,exist_ok=True); RUN.mkdir(parents=True,exist_ok=True)
    with (RUN/"cartridge.lock").open("w") as lock:
        fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
        for mod in ("usbserial","ch341","cdc_acm"):
            try: subprocess.run(["modprobe",mod],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
            except OSError: pass
        time.sleep(1)
        found=devices()
        if len(found)!=1:
            if link and link[0]=="transfer":
                return subprocess.run(link[1:],env={**os.environ,"AZ_CART_ACTIVE":"1"}).returncode
            raise RuntimeError("Connect exactly one supported GBFlash USB serial reader")
        port,physical=found[0]
        status("Reading inserted cartridge — leave it connected")
        with tempfile.TemporaryDirectory(prefix="azcart-",dir=RUN) as d:
            tmp=Path(d); dump=tmp/"rom";dump.mkdir()
            cli(port,"backup-rom",dump)
            p,system,mode=rom_file(dump); romhash=digest(p)
            persistent=DATA/romhash
            persistent.mkdir(exist_ok=True)
            backup=Path(tempfile.mkdtemp(prefix=time.strftime("%Y%m%d-%H%M%S")+"-",dir=persistent))
            original=backup/"original.sav"
            status("Reading original cartridge save")
            cli(port,"backup-save",original,mode)
            has_save=safe_save(original)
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
            if camera and (not has_save or original.stat().st_size!=131072):
                raise RuntimeError('Camera requires a verified 128 KiB original album backup')
            result=run_camera(cmd,env,port,rom,original,tmp) if camera else subprocess.run(cmd,env=env)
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
    try: sys.exit(session(sys.argv[1:] or None) or 0)
    except Exception as e:
        status("Cartridge error: "+str(e));sys.exit(1)
