"""GBFlash L13 user-space CH340 transport; no kernel tty required.
USB control requests follow the CH340 serial interface. Only an unbound,
explicitly selected 1a86:7523 device is opened; no detach or device reset.
"""
import time
import serial
import usb.core
import usb.util
import usb.backend.libusb1
from pathlib import Path

PREFIX="azusb:"
def usb_candidates():
    result=[]
    for p in Path("/sys/bus/usb/devices").glob("*"):
        try:
            if ((p/"idVendor").read_text().strip(),(p/"idProduct").read_text().strip())!=("1a86","7523"):continue
            if any((i/"driver").is_symlink() for i in p.glob(p.name+":*")):continue
            bus=int((p/"busnum").read_text())
            address=int((p/"devnum").read_text())
            result.append((PREFIX+p.name,str(p.resolve()),bus,address))
        except (OSError,ValueError):continue
    return result

def divisor(baud):
    # CH340 48 MHz source, fixed 8N1. Supported tested arithmetic for
    # FlashGBX's 1/2 Mbps rates; do not guess other serial parameters.
    if baud not in (1000000,2000000):raise ValueError("Unsupported CH340 rate")
    return ((256-48000000//(8*baud))<<8)|3

class CH340:
    def __init__(self,port,baudrate,timeout=.1,exclusive=True,**kwargs):
        self.port=port;self.baudrate=baudrate;self.timeout=timeout
        self.write_timeout=5;self.is_open=False;self.buffer=bytearray()
        self.dev=None;self.interface=None;self.claimed=False
        matches=[x for x in usb_candidates() if x[0]==port]
        if len(matches)!=1:raise serial.SerialException("CH340 device disappeared or is bound")
        _,_,bus,address=matches[0]
        try:
            backend=usb.backend.libusb1.get_backend(find_library=lambda name: "/usr/lib/azeez-cart/lib/libusb-1.0.so.0")
            if backend is None:raise serial.SerialException("Packaged ARM64 libusb failed to load")
            self.dev=usb.core.find(backend=backend,idVendor=0x1a86,idProduct=0x7523,bus=bus,address=address)
            if self.dev is None:raise serial.SerialException("CH340 USB device not found")
            config=self.dev.get_active_configuration()
            candidates=[]
            for intf in config:
                if intf.bAlternateSetting!=0:continue
                ep_in=[e for e in intf if usb.util.endpoint_type(e.bmAttributes)==2 and usb.util.endpoint_direction(e.bEndpointAddress)==0x80]
                ep_out=[e for e in intf if usb.util.endpoint_type(e.bmAttributes)==2 and usb.util.endpoint_direction(e.bEndpointAddress)==0]
                if len(ep_in)==len(ep_out)==1:candidates.append((intf,ep_in[0],ep_out[0]))
            if len(candidates)!=1:raise serial.SerialException("Unexpected CH340 USB endpoint layout")
            intf,self.rx,self.tx=candidates[0];self.interface=intf.bInterfaceNumber
            if self.dev.is_kernel_driver_active(self.interface):raise serial.SerialException("CH340 interface already owned by kernel")
            usb.util.claim_interface(self.dev,self.interface);self.claimed=True
            version=self.dev.ctrl_transfer(0xc0,0x5f,0,0,2,timeout=1000)
            if len(version)!=2:raise serial.SerialException("CH340 version reply invalid")
            self.control(0xa1,0,0)
            value=divisor(baudrate)|(0x80 if version[0]>0x27 else 0)
            self.control(0x9a,0x1312,value)
            if version[0]>=0x30:self.control(0x9a,0x2518,0xc3)
            self.control(0xa4,0xff9f,0)
            self.is_open=True
            print("Direct CH340 USB transport open",port,"version",hex(version[0]),"baud",baudrate,flush=True)
        except Exception as e:
            self.close()
            raise serial.SerialException(str(e)) from e
    def control(self,request,value,index):
        self.dev.ctrl_transfer(0x40,request,value,index,None,timeout=1000)
    def isOpen(self):return self.is_open
    def close(self):
        self.is_open=False
        if self.dev is not None:
            try:
                if self.claimed:usb.util.release_interface(self.dev,self.interface)
            except usb.core.USBError:pass
            finally:
                usb.util.dispose_resources(self.dev)
                self.dev=None;self.claimed=False
    def _receive(self,ms):
        if not self.is_open:raise serial.SerialException("USB device closed")
        try:
            self.buffer.extend(self.rx.read(max(64,self.rx.wMaxPacketSize),timeout=max(1,ms)))
        except usb.core.USBTimeoutError:pass
        except usb.core.USBError as e:raise serial.SerialException(str(e)) from e
    @property
    def in_waiting(self):
        if not self.buffer:self._receive(1)
        return len(self.buffer)
    def read(self,size=1):
        if size<=0:return b""
        deadline=time.monotonic()+(5 if self.timeout is None else self.timeout)
        while len(self.buffer)<size:
            ms=int((deadline-time.monotonic())*1000)
            if ms<=0:break
            self._receive(ms)
        data=bytes(self.buffer[:size]);del self.buffer[:size]
        return data
    def write(self,data):
        if not self.is_open:raise serial.SerialException("USB device closed")
        try:
            count=self.tx.write(bytes(data),timeout=5000)
        except usb.core.USBError as e:raise serial.SerialException(str(e)) from e
        if count!=len(data):raise serial.SerialTimeoutException("Short USB write")
        return count
    def flush(self):pass
    def reset_output_buffer(self):pass
    def reset_input_buffer(self):
        self.buffer.clear()
        for _ in range(32):
            self._receive(2)
            if not self.buffer:break
            self.buffer.clear()

def install(port):
    """Restrict the selected raw USB device to the GBFlash driver."""
    from FlashGBX import hw_GBFlash
    from FlashGBX import FlashGBX_CLI
    if not port.startswith(PREFIX):return
    FlashGBX_CLI.HW_DEVICES=[hw_GBFlash]
    hw_GBFlash.GbxDevice._OpenSerial=lambda self,*a,**kw:CH340(*a,**kw)
    hw_GBFlash.GbxDevice.GetUSBPorts=staticmethod(lambda:[
        {"device":p,"vid":0x1a86,"pid":0x7523,"location":loc}
        for p,loc,_,_ in usb_candidates()])
