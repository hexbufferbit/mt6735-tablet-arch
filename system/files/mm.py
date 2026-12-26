import mmap,os,struct,sys,time,ctypes
f=os.open('/dev/mem',os.O_RDWR|os.O_SYNC); M={}
def m(a):
    b=a&~0xfff
    if b not in M: M[b]=mmap.mmap(f,4096,offset=b)
    return M[b]
def _r(a): return ctypes.c_uint32.from_buffer(m(a),a&0xfff)     # always one 32-bit access
r=lambda a: _r(a).value
def w(a,v): _r(a).value=v&0xffffffff
