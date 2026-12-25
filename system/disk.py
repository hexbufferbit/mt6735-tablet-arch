# disk.py IMAGE : serve a disk image to the tablet over the USB cable (bulk endpoints 1 out, 2 in of the vendor interface)
import os,sys,time,struct,usb.core,usb.util
f=os.open(sys.argv[1],os.O_RDWR); size=os.fstat(f).st_size; rd=wr=0
def say(*a): print(time.strftime('%T'),*a,flush=True)
while True:
    d=usb.core.find(idVendor=0x1d6b,idProduct=0x0104)
    try:
        n=[(i.bInterfaceNumber,[e.bEndpointAddress for e in i]) for i in d.get_active_configuration() if (i.bInterfaceClass,i.bInterfaceSubClass)==(255,0x51)] if d else []
        if not n: time.sleep(0.5); continue
        n,ep=n[0]; O=min(ep); I=max(ep); usb.util.claim_interface(d,n); q=bytearray()
        def tx(b):
            if len(b)%512==0: d.write(O,b[:-1],60000); d.write(O,b[-1:],60000)
            else: d.write(O,b,60000)
        def rx(n):
            global q
            while len(q)<n:
                try: q+=d.read(I,65536,1000).tobytes()
                except usb.core.USBTimeoutError: pass
            b=bytes(q[:n]); del q[:n]; return b
        tx(b'Q78DISK!'+struct.pack('>Q',size)); say('disk attached'); t=time.time()
        while True:
            g,fl,ty,hd,off,n=struct.unpack('>IHHQQI',rx(28)); r=struct.pack('>IIQ',0x67446698,0,hd)
            if g!=0x25609513: raise OSError('out of step')
            if ty==0: tx(r+os.pread(f,n,off)); rd+=n
            elif ty==1: os.pwrite(f,rx(n),off); tx(r); wr+=n
            elif ty==2: say('detached'); break
            else: tx(r)
            if time.time()-t>20: say('read %d MB, wrote %d MB'%(rd>>20,wr>>20)); t=time.time()
    except (usb.core.USBError,OSError) as e: say('closed:',e); time.sleep(1)
