# lt2.py BUSID CMD... : the app waits ready as a service; seconds from tapping it to its first picture, and what waiting costs
import os,re,signal,subprocess as sp,sys,time,threading,glob
bus,plain,cmd=sys.argv[1],sys.argv[2]=='plain',sys.argv[3:]; R='/run/user/1000'; W=[os.path.basename(p) for p in glob.glob(R+'/wayland-*') if not p.endswith('.lock')][0]
e=['runuser','-u','tablet','--','env','XDG_RUNTIME_DIR='+R,'DBUS_SESSION_BUS_ADDRESS=unix:path=%s/bus'%R,'WAYLAND_DISPLAY='+W,'XDG_CURRENT_DESKTOP=Phosh:GNOME','XDG_SESSION_TYPE=wayland','HOME=/home/tablet']
p=sp.Popen(e+['WAYLAND_DEBUG=client','LD_PRELOAD=/tmp/hold.so']+(['Q78_READY_PLAIN=1'] if plain else [])+cmd+['--gapplication-service'],stdout=sp.DEVNULL,stderr=sp.PIPE,start_new_session=True,cwd='/home/tablet'); ev=[]
def rd():
    for l in p.stderr:
        l=l.decode(errors='replace')
        if re.search(r'get_toplevel\(|wl_surface[@#]\d+\.attach\((wl_buffer|new)|destroy\(\)',l): ev.append((time.time(),l))
threading.Thread(target=rd,daemon=True).start(); time.sleep(14); alive=p.poll() is None; kids=sp.run(['pgrep','-f',cmd[0]+'.*gapplication-service'],capture_output=True,text=True).stdout.split(); pss=0
for k in kids:
    try: pss+=int(re.search(r'\nPss: +(\d+)',open('/proc/%s/smaps_rollup'%k).read())[1])
    except Exception: pass
tick=lambda: sum(sum(map(int,open('/proc/%s/stat'%k).read().rsplit(')',1)[1].split()[11:13])) for k in kids if os.path.exists('/proc/%s'%k))
c0=tick(); time.sleep(10); idle=tick()-c0
ev.clear(); t=time.time(); sp.run(e+['gdbus','call','--session','-d',bus,'-o','/'+bus.replace('.','/'),'-m','org.freedesktop.Application.Activate','{}'],stdout=sp.DEVNULL,stderr=sp.DEVNULL); time.sleep(4)
w=next((x for x,l in ev if 'get_toplevel' in l),None); a=next((x for x,l in ev if w and x>=w and '.attach(' in l),None)
print('%-22s %-5s waiting=%s %3d MB, cpu while waiting %d ms/10 s | window %s picture %s'%(cmd[0],'plain' if plain else 'warm',alive,pss//1024,idle*10,w and '%.2f'%(w-t),a and '%.2f'%(a-t)),flush=True)
os.killpg(p.pid,signal.SIGKILL); os._exit(0)
