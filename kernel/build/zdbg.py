# zdbg.py OUR_DTB OUT [payloads] : the bootloader sees the vendor device tree; our stub swaps in OUR_DTB, then enters AArch64
import struct,sys,subprocess
R=lambda f:open(f,'rb').read(); st=bytearray(R('dbg/stub32.bin')); m=R('out/mark64.bin'); d=R(sys.argv[1]); d+=b'\0'*(-len(d)%4)
base=len(R('out/shim.bin'))+8; p=(len(m)+15)&~15
while ((base+p-8)//4)&31!=18 or p%4: p+=4
off=base+p; q=(p+len(st)+15)&~15
def fix(o,n):
    i=st.index(struct.pack('<I',o)); assert st.count(struct.pack('<I',o))==1; st[i:i+4]=struct.pack('<I',n&0xffffffff)
fix(0x00c0ffee,-off); fix(0x0d7bd7bd,q-p); fix(0x0d7b512e,len(d))
open('out/pay.bin','wb').write((m.ljust(p,b'\0')+bytes(st)).ljust(q,b'\0')+d)
subprocess.check_call([sys.executable,'-I','zpack.py','out/Image','out/vendor.dtb',sys.argv[2],'out/pay.bin']+sys.argv[3:])
b=bytearray(R(sys.argv[2])); imm=(off-8)//4; w=0xea000000+imm; assert w&31==18 and imm<2**21 and b[off:off+len(st)]==st and b[base+q:base+q+4]==b'\xd0\x0d\xfe\xed'
b[0:4]=struct.pack('<I',w); b[0x24:0x28]=struct.pack('<I',0x016f2818); open(sys.argv[2],'wb').write(b); print('stub',hex(off),'our dtb',hex(base+q))
