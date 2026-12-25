#!/usr/bin/python3
# q78-bt : give the Bluetooth radio the tablet's own calibration, the way Android did at every start (the chip forgets it when it is switched off)
import socket,struct,sys,time
def nv():
    for p in('/usr/lib/firmware/mediatek/mt6735/BT_NVRAM','/var/lib/q78/BT_NVRAM'):
        try: b=open(p,'rb').read()
        except OSError: continue
        if len(b)>=30: return b
def main(verbose=False):
    b=nv()
    if not b: print('no calibration file'); return 1
    s=socket.socket(socket.AF_BLUETOOTH,socket.SOCK_RAW,socket.BTPROTO_HCI); s.bind((0,)); s.settimeout(3); s.setsockopt(socket.SOL_HCI,socket.HCI_FILTER,struct.pack('<IIIH2x',1<<4,0xffffffff,0xffffffff,0)); bad=0
    for n,op,d in(('address',0xfc1a,b[0:6][::-1]),('radio',0xfc79,b[12:18]),('power',0xfc93,b[27:30]),('sleep',0xfc7a,b[18:25])):
        s.send(struct.pack('<BHB',1,op,len(d))+d); t=time.time(); r=None
        while time.time()-t<3:
            try: e=s.recv(260)
            except TimeoutError: break
            if e[1]==0x0e and struct.unpack_from('<H',e,4)[0]==op: r=e[6]; break
            if e[1]==0x0f and struct.unpack_from('<H',e,5)[0]==op: r=e[3]; break
        bad|=r!=0; print(n,'ok' if r==0 else f'failed {r}')
    return bad
sys.exit(main())
