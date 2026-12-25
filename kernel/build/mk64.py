# mk64.py KERNEL OUT : wrap a zimage64 kernel in the Q78's Android boot header (for RAM boot only)
import struct,hashlib,sys
R=lambda f:open(f,'rb').read(); ps=2048; pad=lambda x:x+b'\0'*(-len(x)%ps)
b=R('boot_now.img'); k=R(sys.argv[1]); rd=b'\0'*512; h=bytearray(b[:ps])
z=struct.unpack('<Q',k[16:24])[0]; end=0x40008000+z
off=struct.unpack('<I',k[0x2c:0x30])[0]; assert k[off:off+4]==b'\xd0\x0d\xfe\xed','device tree is not where the bootloader looks'
top=0x40008000+len(k); u=struct.unpack('<Q',k[72:80])[0]; dst=(top+0x1fffff)&~0x1fffff
print('kernel %.1f MB, unpacks to %#x-%#x'%(len(k)/2**20,dst,dst+u)); assert dst+u<0x43000000,'would overwrite the secure firmware area'
h[8:12]=struct.pack('<I',len(k)); h[16:20]=struct.pack('<I',len(rd)); s=hashlib.sha1()
for p in(k,rd,b'',b''): s.update(p); s.update(struct.pack('<I',len(p)))
h[576:608]=s.digest()+b'\0'*12; h[64:576]=b'bootopt=64S3,32N2,32N2 buildvariant=user'.ljust(512,b'\0')
o=bytes(h)+pad(k)+pad(rd); open(sys.argv[2],'wb').write(o); print(sys.argv[2],len(o))
