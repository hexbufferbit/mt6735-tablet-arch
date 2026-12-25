# mtp.py ls [FOLDER] | put FOLDER FILE... : list or copy files into a folder of the tablet over the cable (existing names are kept, each copy is read back)
import usb.core,usb.util,struct,os,sys
d=usb.core.find(idVendor=0x1d6b,idProduct=0x0103); assert d,'no tablet'
I=None
for c in d:
    for i in c:
        0 and print('interface',i.bInterfaceNumber,'class',hex(i.bInterfaceClass),'name',usb.util.get_string(d,i.iInterface) if i.iInterface else '')
        if i.bInterfaceClass in (6,0xff): I=i
assert I is not None,'no MTP interface'
usb.util.claim_interface(d,I.bInterfaceNumber); E=list(I); bi=[e for e in E if e.bEndpointAddress&128 and e.bmAttributes&3==2][0]; bo=[e for e in E if not e.bEndpointAddress&128][0]
t=[0]
def cont():
    b=bytes(bi.read(65536,20000)); n=struct.unpack('<I',b[:4])[0]
    while len(b)<n: b+=bytes(bi.read(65536,20000))
    return struct.unpack('<HH',b[4:8])+(b[12:n],)
def send(b):
    for o in range(0,len(b),1<<18): assert bo.write(b[o:o+(1<<18)],20000)==len(b[o:o+(1<<18)]),'cable stopped taking data'
    len(b)%512==0 and bo.write(b'')
def op(code,*p,data=None):
    n=t[0]; t[0]+=1; bo.write(struct.pack('<IHHI',12+4*len(p),1,code,n)+b''.join(struct.pack('<I',x) for x in p))
    if data is not None: send(struct.pack('<IHHI',12+len(data),2,code,n)+data)
    out=b''
    while 1:
        k,c,b=cont()
        if k==2: out=b
        else: return c,out,struct.unpack('<%dI'%(len(b)//4),b)
arr=lambda b: struct.unpack_from('<%dI'%struct.unpack_from('<I',b)[0],b,4)
def st(b,o): n=b[o]; return b[o+1:o+1+2*n].decode('utf-16le').rstrip('\0'),o+1+2*n
S=lambda s: bytes([len(s)+1])+(s+'\0').encode('utf-16le')

import hashlib,time
op(0x1002,1); s=arr(op(0x1004)[1])[0]; ROOT=0xffffffff
def info(h): b=op(0x1008,h)[1]; return st(b,52)[0],struct.unpack_from('<H',b,4)[0],struct.unpack_from('<I',b,8)[0]
def ls(par): return {n:(h,f,z) for h in arr(op(0x1007,s,0,par)[1]) for n,f,z in [info(h)]}
def folder(name): return ls(ROOT)[name][0]
if sys.argv[1]=='ls':
    for n,(h,f,z) in sorted(ls(folder(sys.argv[2]) if len(sys.argv)>2 else ROOT).items()): print('%-8s %10d  %s'%('folder' if f==0x3001 else 'file',z,n))
else:
    par=folder(sys.argv[2]); have=ls(par)
    for p in sys.argv[3:]:
        n=os.path.basename(p); D=open(p,'rb').read()
        if n in have: print('already there:',n,'same size' if have[n][2]==len(D) else 'OTHER SIZE'); continue
        t0=time.time(); r=op(0x100C,s,par,data=struct.pack('<IHHIHIIIIIIIHII',s,0x3000,0,len(D),0,0,0,0,0,0,0,0,0,0,0)+S(n)+S('')+S('')+S(''))
        if r[0]!=0x2001: print('REFUSED',hex(r[0]),n); continue
        c=op(0x100D,data=D)[0]; t1=time.time(); g=op(0x1009,r[2][2])[1]
        print('copied, identical' if c==0x2001 and hashlib.sha256(g).digest()==hashlib.sha256(D).digest() else 'BAD COPY','%.1f MB %.0f s'%(len(D)/1e6,t1-t0),n)
op(0x1003)
