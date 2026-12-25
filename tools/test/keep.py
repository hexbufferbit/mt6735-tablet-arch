# keep.py [clear] : all kept lock-up notes, merged over the cores, timer and interrupt controller left out
import mmap,os,struct,sys
f=os.open('/dev/mem',os.O_RDWR|os.O_SYNC); R=128; S=R*112+16; M=b'\x31\x30\x2d\x42\x48\x38\x37\x51'
nm=lambda x:x.split(b'\0')[0].decode('latin1')
for k in range(9):
    m=mmap.mmap(f,0x10000,offset=0x43f10000+k*0x10000 if k<8 else 0x43fa0000); b=b''.join(struct.pack('<I',struct.unpack_from('<I',m,i)[0]) for i in range(0,0x10000,4))
    if b[0xfff8:]!=M: continue
    if sys.argv[1:]==['clear']: struct.pack_into('<I',m,0xfff8,0); struct.pack_into('<I',m,0xfffc,0); continue
    L=[];T=[]; print(f'##### place {k} text {struct.unpack_from("<Q",b,0xfff0)[0]:#x} counter at kernel start {struct.unpack_from("<Q",b,0xffd8)[0]/1e9:.3f} own restart {struct.unpack_from("<I",b,0xffe8)[0]:#x}')
    for c in range(4):
        for i in range(R):
            q=c*S+i*64; t,ph,ip,v,seq,rw,dn,pid=struct.unpack_from('<QQQQIIII',b,q)
            if t: L.append((t,c,ph,'W' if rw&256 else 'R',v,ip,dn,nm(b[q+48:q+64])))
            q=c*S+R*64+i*48; t,pc,lr,pid,_=struct.unpack_from('<QQQII',b,q)
            if t: T.append((t,c,pc,lr,nm(b[q+32:q+48])))
    if not L: continue
    L.sort(); T.sort(); print('last access per core',[f'{max([x[0] for x in L if x[1]==c] or [0])/1e9:.6f}' for c in range(4)],'unfinished',[(x[1],hex(x[2])) for x in L if not x[6]])
    for t,c,ph,r,v,ip,d,n in [x for x in L if x[2]>>12 not in (0x10004,0x10222,0x10223)][-45:]: print(f'{t/1e9:.6f} c{c} {r} {ph:#x} {v:#x} {ip:#x} {"" if d else "UNFINISHED"} {n}')
    for t,c,pc,lr,n in T[-10:]: print(f'tick {t/1e9:.6f} c{c} {pc:#x} {lr:#x} {n}')
