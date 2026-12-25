# lt3.py NAME WAITCMD -- TAPCMD : does the app wait without a window, and does a normal start then show the waiting one? how fast?
import os,re,signal,subprocess as sp,sys,time,threading,glob
a=sys.argv[1:]; name=a[0]; k=a.index('--'); wait,tap=a[1:k],a[k+1:]; R='/run/user/1000'; W=[os.path.basename(p) for p in glob.glob(R+'/wayland-*') if not p.endswith('.lock')][0]
e=['runuser','-u','tablet','--','env','XDG_RUNTIME_DIR='+R,'DBUS_SESSION_BUS_ADDRESS=unix:path=%s/bus'%R,'WAYLAND_DISPLAY='+W,'XDG_CURRENT_DESKTOP=Phosh:GNOME','XDG_SESSION_TYPE=wayland','HOME=/home/tablet']
p=sp.Popen(e+['WAYLAND_DEBUG=client','LD_PRELOAD=/tmp/hold.so']+wait,stdout=sp.DEVNULL,stderr=sp.PIPE,start_new_session=True,cwd='/home/tablet'); ev=[]
def rd():
    for l in p.stderr:
        l=l.decode(errors='replace')
        if re.search(r'get_toplevel\(|wl_surface[@#]\d+\.attach\((wl_buffer|new)',l): ev.append((time.time(),l))
threading.Thread(target=rd,daemon=True).start(); time.sleep(16); alive=p.poll() is None; early=sum('get_toplevel' in l for _,l in ev)
kids=sp.run(['pgrep','-s',str(p.pid)],capture_output=True,text=True).stdout.split(); pss=0
for c in kids:
    try: pss+=int(re.search(r'\nPss: +(\d+)',open('/proc/%s/smaps_rollup'%c).read())[1])
    except Exception: pass
tick=lambda: sum(sum(map(int,open('/proc/%s/stat'%c).read().rsplit(')',1)[1].split()[11:13])) for c in kids if os.path.exists('/proc/%s'%c))
c0=tick(); time.sleep(6); idle=(tick()-c0)*10
ev.clear(); t=time.time(); q=sp.Popen(e+tap,stdout=sp.DEVNULL,stderr=sp.DEVNULL,start_new_session=True,cwd='/home/tablet'); time.sleep(6)
w=next((x for x,l in ev if 'get_toplevel' in l),None); pic=next((x for x,l in ev if w and x>=w and '.attach(' in l),None); gone=q.poll() is not None
print('%-24s waits=%s windows-while-waiting=%d %3d MB cpu %4d ms/6 s | tap: window %s picture %s, starter-left=%s'%(name,alive,early,pss//1024,idle,w and '%.2f'%(w-t),pic and '%.2f'%(pic-t),gone),flush=True)
for g in (p.pid,q.pid):
    try: os.killpg(g,signal.SIGKILL)
    except OSError: pass
os._exit(0)
