# is the picture really read from memory and sent on? (status bits after clearing, picture statistics)
import sys; sys.path.insert(0,"/usr/lib/q78"); from mm import *
w(0x14009004,0); time.sleep(.2); s=r(0x14009004); c=r(0x1400d024); f=r(0x140090f0)
print('RDMA status %#x, statistics %#x, fifo %#x, light %s ->'%(s,c,f,open('/sys/class/backlight/backlight/bl_power').read().strip()),'NO PICTURE (underflow)' if s&0x50 else 'picture flows')
