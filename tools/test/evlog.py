#!/usr/bin/python3
# evlog.py : raw events of the touch chip with time, to /tmp/ev.log
import struct,glob,fcntl,time
for p in sorted(glob.glob('/dev/input/event*')):
    f=open(p,'rb',buffering=0); b=bytearray(80); fcntl.ioctl(f,0x80504506,b)
    if b'silead' in bytes(b): break
o=open('/tmp/ev.log','w',buffering=1); o.write(p+'\n')
while True:
    s,u,t,c,v=struct.unpack('qqHHi',f.read(24)); o.write(f'{s%1000}.{u//1000:03d} {t} {c:x} {v}\n')
