# bark2.py LEN... : set the watchdog's first stage to LEN seconds (dual mode as the kernel has it), feed it once, print every 50 ms that we live
import sys,time; sys.path.insert(0,'/tmp'); from mm import *
b=lambda: sum(int(x) for l in open('/proc/interrupts') if 'wdt_bark' in l for x in l.split()[1:5])
for L in map(float,sys.argv[1:]):
    w(0x10212004,(int(L*64)<<5)|8); w(0x10212008,0x1971); t=time.time(); print('first stage %.2f s, mode %#x, length %#x'%(L,r(0x10212000),r(0x10212004)),flush=True)
    while time.time()-t<16: time.sleep(.05); print('%s alive %.2f barks %d'%(time.strftime('%T'),time.time()-t,b()),flush=True)
    print('SURVIVED',L,flush=True)
