import struct,glob,select,time,os
F={}
for p in glob.glob('/sys/class/input/event*'):
    n=open(p+'/device/name').read().strip()
    if 'keypad' in n or 'keys' in n: F[os.open('/dev/input/'+p.split('/')[-1],os.O_RDONLY)]=n
end=time.time()+1500
while time.time()<end:
    for f in select.select(list(F),[],[],5)[0]:
        for i in range(0,len(b:=os.read(f,24*32)),24):
            _,_,t,c,v=struct.unpack('qqHHi',b[i:i+24])
            if t in(1,4): print(time.strftime('%T'),F[f],'KEY' if t==1 else 'SCAN',c,v,flush=True)
