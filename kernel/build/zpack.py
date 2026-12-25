# zpack.py IMAGE DTB OUT [PAYLOAD] : same layout as mkzimage64 (shim | payloads | zlib kernel | dtb)
import struct,sys,zlib
R=lambda f:open(f,'rb').read()
img,dtb,shim=R(sys.argv[1]),R(sys.argv[2]),R('out/shim.bin'); assert (len(shim)+8)%4096==0
pl=b''
for p in sys.argv[4:]:
    d=R(p); n=((len(d)+8+4095)&~4095)-8; pl+=struct.pack('<Q',n)+d.ljust(n,b'\0')
pl+=bytes(8); c=zlib.compress(img,9); un=max(struct.unpack('<Q',img[16:24])[0],len(img)); body=c+b'\0'*(-len(c)%16)
h=bytearray(shim); P=lambda i,v: h.__setitem__(slice(i*8,i*8+8),struct.pack('<Q',v))
o=len(shim)+len(pl)+len(body); P(8,len(body)); P(9,un); P(2,len(shim)+len(pl)+len(body)+un+0x1fffff); P(5,o<<32)
out=bytes(h)+pl+body+dtb; open(sys.argv[3],'wb').write(out)
assert zlib.decompressobj().decompress(out[len(shim)+len(pl):])==img and out[o:]==dtb and out[56:60]==b'ARMd'
print(sys.argv[3],len(out),'uncompressed+bss',hex(un))
