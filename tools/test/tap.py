# tap.py x y [x y ...] : taps, 1.2 s apart
import fcntl,os,struct,sys,time
f=os.open('/dev/uinput',os.O_WRONLY); I=lambda n,v:fcntl.ioctl(f,n,v)
for t in(1,3): I(0x40045564,t)
I(0x40045565,330)
I(0x4004556e,1)
for c in(0,1,0x2f,0x35,0x36,0x39): I(0x40045567,c)
for c,m in((0,799),(1,1279),(0x2f,1),(0x35,799),(0x36,1279),(0x39,65535)): fcntl.ioctl(f,0x401c5504,struct.pack('HxxIiiiii'[:9],c,0,0,m,0,0,8))
fcntl.ioctl(f,0x405c5503,struct.pack('HHHH80sI',3,0x78,2,1,b'Q78 test touch',0)); fcntl.ioctl(f,0x5501); time.sleep(1.5)
e=lambda t,c,v:os.write(f,struct.pack('qqHHi',0,0,t,c,v))
a=list(map(int,sys.argv[1:])); e(3,0x2f,0); e(3,0x39,7); n=30
a=list(map(int,sys.argv[1:]))
for i in range(0,len(a),2):
    x,y=a[i],a[i+1]; e(3,0x2f,0); e(3,0x39,i+7); e(3,0x35,x); e(3,0x36,y); e(3,0,x); e(3,1,y); e(1,330,1); e(0,0,0); time.sleep(.08); e(3,0x39,-1); e(1,330,0); e(0,0,0); time.sleep(1.2)
