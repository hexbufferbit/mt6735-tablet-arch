# mtptest.py : talk MTP to the tablet as another computer would: open a session, list storages and the first level, write/read/delete one test file
import usb.core,usb.util,struct,os,sys
d=usb.core.find(idVendor=0x1d6b,idProduct=0x0103); assert d,'no tablet'
I=None
for c in d:
    for i in c:
        print('interface',i.bInterfaceNumber,'class',hex(i.bInterfaceClass),'name',usb.util.get_string(d,i.iInterface) if i.iInterface else '')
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
print('open',hex(op(0x1002,1)[0])); r=op(0x1004); L=arr(r[1]); print('storages',[hex(x) for x in L])
for s in L:
    b=op(0x1005,s)[1]; cap,free=struct.unpack_from('<QQ',b,6); n,o=st(b,26); print(' storage',hex(s),n or st(b,o)[0],'%.1f GB, free %.1f GB'%(cap/1e9,free/1e9))
    h=arr(op(0x1007,s,0,0xffffffff)[1]); print('  entries on the first level:',len(h))
D=os.urandom(3000000); s=L[0]; h=arr(op(0x1007,s,0,0xffffffff)[1]); par=0xffffffff
info=struct.pack('<IHHIHIIIIIIIHII',s,0x3000,0,len(D),0,0,0,0,0,0,0,0,0,0,0)+S('q78-mtp-test.bin')+S('')+S('')+S('')
r=op(0x100C,s,par,data=info); print('announce',hex(r[0]),r[2]); r2=op(0x100D,data=D); print('sent',hex(r2[0])); hd=r[2][2]; g=op(0x1009,hd); print('read back identical:',g[1]==D); print('delete',hex(op(0x100B,hd,0)[0])); op(0x1003)
