# lt.py [-c] [K=V]... -- CMD... : seconds from start to the first picture of the window (-c: cold, file cache dropped)
import os,re,signal,subprocess as sp,sys,time,threading,glob
a=sys.argv[1:]; cold='-c' in a; i=a.index('--'); env=[x for x in a[:i] if '=' in x]; cmd=a[i+1:]
W=[os.path.basename(p) for p in glob.glob('/run/user/1000/wayland-*') if not p.endswith('.lock')][0]
if cold: sp.run('sync; echo 3 > /proc/sys/vm/drop_caches',shell=True); time.sleep(.5)
e=['runuser','-u','tablet','--','env','XDG_RUNTIME_DIR=/run/user/1000','DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus','WAYLAND_DISPLAY='+W,'XDG_CURRENT_DESKTOP=Phosh:GNOME','XDG_SESSION_TYPE=wayland','HOME=/home/tablet','WAYLAND_DEBUG=client']+env
cpu=lambda: [int(x) for x in open('/proc/stat').readline().split()[1:9]]
c0=cpu(); t=time.time(); p=sp.Popen(e+cmd,stdout=sp.DEVNULL,stderr=sp.PIPE,start_new_session=True,cwd='/home/tablet')
threading.Timer(28,lambda: os.killpg(p.pid,signal.SIGKILL)).start(); top=None; w=None
for l in p.stderr:
    l=l.decode(errors='replace')
    if 'get_toplevel(' in l and top is None: top=time.time()-t
    if top and re.search(r'wl_surface[@#]\d+\.attach\((wl_buffer|new)',l): w=time.time()-t; break
c=[y-x for x,y in zip(c0,cpu())]; s=sum(c) or 1
print('%-26s %s%s window %s picture %s | busy %d%% waiting for storage %d%%'%(os.path.basename(cmd[0])[:26],'cold' if cold else 'warm',' '+' '.join(env) if env else '',top and '%.1f'%top,w and '%.1f'%w,100*(s-c[3]-c[4])/s,100*c[4]/s),flush=True)
try: os.killpg(p.pid,signal.SIGTERM); time.sleep(1); os.killpg(p.pid,signal.SIGKILL)
except ProcessLookupError: pass
os._exit(0)
