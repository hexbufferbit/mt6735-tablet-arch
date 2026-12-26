"""Parts of the home page and the keyboard row, used by q78-navbar: weather, calendar, notes, music, emoji, the blurred wallpaper.
The set of widgets and the row over the keyboard follow omamobile (MIT, github.com/omamobile/omamobile); the code is our own."""
import calendar,datetime,json,os,subprocess,threading,time,urllib.parse,urllib.request
import gi
from gi.repository import Gdk,GdkPixbuf,Gio,GLib,Gtk,Pango,GtkLayerShell as L

CONF=os.path.expanduser('~/.config/q78/home.json'); CACHE=os.path.expanduser('~/.cache/q78'); NOTES=os.path.expanduser('~/.local/share/q78/notes.txt')
def write(path,text):
    os.makedirs(os.path.dirname(path),exist_ok=True); new=f'{path}.{threading.get_ident()}'      # two threads may write at once
    with open(new,'w') as f: f.write(text)
    os.replace(new,path)
def read(path,otherwise):
    try: return json.load(open(path))
    except (OSError,ValueError): return otherwise
conf={'widgets':['weather','calendar','notes','music'],'first':None,'city':None,'tile':False}
_c=read(CONF,{}); conf.update({k:v for k,v in _c.items() if k in conf} if isinstance(_c,dict) else {})
def keep(**k): conf.update(k); write(CONF,json.dumps(conf,ensure_ascii=False,indent=1))

def label(text='',cls=None,**k):
    l=Gtk.Label(label=text,xalign=0,**k)
    for c in (cls or '').split(): l.get_style_context().add_class(c)
    return l
def icon(name,size): i=Gtk.Image.new_from_icon_name(name,Gtk.IconSize.DIALOG); i.set_pixel_size(size); return i
def flat(name,size,do,tip):
    b=Gtk.Button(); b.add(icon(name,size)); b.set_can_focus(False); b.get_style_context().add_class('round'); b.get_accessible().set_name(tip); b.connect('clicked',lambda *_: do()); return b
show=lambda: None      # brings the on-screen keyboard; q78-navbar sets it
def reveal(w):
    """scrolls the page so that the card being written in stands above the keyboard"""
    c=w
    while c and not isinstance(c,Card): c=c.get_parent()
    p=c and c.get_ancestor(Gtk.ScrolledWindow)
    if p and w.has_focus():
        y=c.translate_coordinates(p.get_child().get_child(),0,0); a=p.get_vadjustment()
        if y: a.clamp_page(y[1]-8,y[1]+min(c.get_allocated_height()+8,a.get_page_size()))
    return False
def typed(w):
    """takes the keyboard only once it is tapped, so that going home never brings the on-screen keyboard up"""
    at=[None]
    def press(e,v):
        if e.has_focus(): return False
        at[0]=(v.x_root,v.y_root); return True      # taken here: GTK would leave a dark box, its text handle, on the page
    def release(e,v):
        # only a tap: a finger that moves on is pulling the top bar, and must not bring the keyboard up under it
        p,at[0]=at[0],None
        if not p: return False
        if abs(v.x_root-p[0])<20 and abs(v.y_root-p[1])<20: e.set_can_focus(True); e.grab_focus(); isinstance(e,Gtk.Entry) and e.set_position(-1); show(); [GLib.timeout_add(t,reveal,e) for t in(700,1500)]
        return True
    w.connect('button-release-event',release)
    w.set_can_focus(False); w.connect('button-press-event',press); return w

class Card(Gtk.Box):
    NAME=''; ICON=''
    def __init__(self):
        super().__init__(orientation=Gtk.Orientation.VERTICAL,spacing=6); self.get_style_context().add_class('widget'); self.set_size_request(100,216)
        h=Gtk.Box(spacing=8); h.pack_start(icon(self.ICON,16),False,False,0); self.head=label(self.NAME,'head',ellipsize=Pango.EllipsizeMode.END); h.pack_start(self.head,True,True,0); self.bar=h; self.pack_start(h,False,False,0); self.build()
    def build(self): pass
    def tick(self): """about every two seconds while the home page is in front"""
    def leave(self): """the home page was opened anew: give the keyboard back"""

class Weather(Card):
    """Open-Meteo: free, no account. Nothing is asked before a city was typed in; only its place (to about 1 km) is sent, every half hour while the home page is seen"""
    NAME='Weather'; ICON='weather-few-clouds-symbolic'
    KIND=((0,0,'Clear','weather-clear'),(1,2,'Partly cloudy','weather-few-clouds'),(3,3,'Overcast','weather-overcast'),(45,48,'Fog','weather-fog'),(51,57,'Drizzle','weather-showers-scattered'),(61,67,'Rain','weather-showers'),(71,77,'Snow','weather-snow'),(80,82,'Showers','weather-showers'),(85,86,'Snow','weather-snow'),(95,99,'Storm','weather-storm'))
    def build(self):
        self.file=CACHE+'/weather.json'; self.data=read(self.file,None); self.busy=False; self.tried=0; self.body=None; self.show_()
    def kind(self,c,night=False):
        t,i=next(((t,i) for a,b,t,i in self.KIND if a<=c<=b),('','weather-overcast')); return t,i+('-night' if night and i in('weather-clear','weather-few-clouds') else '')+'-symbolic'
    def page(self):
        if self.body: self.body.destroy()
        self.body=Gtk.Box(orientation=Gtk.Orientation.VERTICAL,spacing=8); self.pack_start(self.body,True,True,0); return self.body
    def ask(self,text='Type a city. Only its place is sent, to open-meteo.com.'):
        b=self.page(); self.head.set_text(self.NAME); e=typed(Gtk.Entry(placeholder_text='City')); e.connect('activate',lambda e: e.get_text().strip() and self.find(e.get_text().strip()))
        self.say=label(text,'dim',wrap=True); b.pack_start(e,False,False,6); b.pack_start(self.say,False,False,0); b.show_all()
    def show_(self):
        if not conf['city']: return self.ask()
        self.head.set_text(conf['city']['name']); b=self.page(); d=self.data
        try: n,day=d['current'],d['daily']; t,i=self.kind(n['weather_code'],not n['is_day']); rows=[(day['time'][k],*self.kind(day['weather_code'][k]),day['temperature_2m_max'][k],day['temperature_2m_min'][k]) for k in range(3)]; now=f"{n['temperature_2m']:.0f}°"
        except (KeyError,TypeError,IndexError,ValueError): b.pack_start(label('Asking for the weather…','dim'),False,False,0); b.show_all(); return
        h=Gtk.Box(spacing=14); h.pack_start(icon(i,46),False,False,0); h.pack_start(label(now,'big'),False,False,0); v=Gtk.Box(orientation=Gtk.Orientation.VERTICAL,valign=Gtk.Align.CENTER)
        v.pack_start(label(t,ellipsize=Pango.EllipsizeMode.END),False,False,0); v.pack_start(label(f'{rows[0][3]:.0f}° / {rows[0][4]:.0f}°','dim'),False,False,0); h.pack_start(v,True,True,0); b.pack_start(h,False,False,2)
        for d,t,i,hi,lo in rows[1:]:
            h=Gtk.Box(spacing=10); h.pack_start(label(datetime.date.fromisoformat(d).strftime('%A')),True,True,0); h.pack_start(icon(i,18),False,False,0); x=label(f'{hi:.0f}° / {lo:.0f}°','dim'); x.set_width_chars(9); x.set_xalign(1); h.pack_start(x,False,False,0); b.pack_start(h,False,False,0)
        if time.time()-self.data.get('at',0)>3*3600: b.pack_start(label(time.strftime('from %H:%M, %e %b',time.localtime(self.data['at'])),'dim'),False,False,0)
        b.show_all()
    def tick(self):
        if conf['city'] and not self.busy and time.time()-(self.data or {}).get('at',0)>1800 and time.time()-self.tried>300: self.tried=time.time(); self.later(self.forecast,conf['city'],then=self.got)
    def later(self,f,*a,then):
        self.busy=True
        def run():
            try: r=f(*a)
            except Exception as e: print('weather:',type(e).__name__,flush=True); r=None
            GLib.idle_add(lambda: (setattr(self,'busy',False),then(r)) and False)
        threading.Thread(target=run,daemon=True).start()
    @staticmethod
    def get(host,**q):
        with urllib.request.urlopen(f'https://{host}?'+urllib.parse.urlencode(q),timeout=12) as r: return json.load(r)
    def place(self,name):
        r=self.get('geocoding-api.open-meteo.com/v1/search',name=name,count=1,language='en').get('results') or []
        return {'name':r[0]['name'],'lat':round(r[0]['latitude'],2),'lon':round(r[0]['longitude'],2)} if r else {}
    def forecast(self,c):
        d=self.get('api.open-meteo.com/v1/forecast',latitude=c['lat'],longitude=c['lon'],current='temperature_2m,weather_code,is_day',daily='weather_code,temperature_2m_max,temperature_2m_min',timezone='auto',forecast_days=3)
        return {'at':int(time.time()),'current':d['current'],'daily':d['daily']}
    def find(self,name):
        if self.busy: return
        self.say.set_text('Looking for it…')
        def found(c):
            if not c: return self.say.set_text('No connection, try again.' if c is None else 'No such city found.')
            keep(city=c); self.data=None; self.tried=0; self.show_(); self.tick()
        self.later(self.place,name,then=found)
    def got(self,d):
        if d: self.data=d; write(self.file,json.dumps(d)); self.show_()

class Calendar(Card):
    NAME='Calendar'; ICON='x-office-calendar-symbolic'
    def build(self):
        self.off=0; self.day=None; self.grid=Gtk.Grid(column_homogeneous=True,row_homogeneous=True); self.pack_start(self.grid,True,True,0)
        for n,d in(('go-previous-symbolic',-1),('go-next-symbolic',1)): self.bar.pack_start(flat(n,16,lambda d=d: self.turn(d),'Month before' if d<0 else 'Month after'),False,False,0)
        self.tick()
    def turn(self,d): self.off+=d; self.day=None; self.tick()
    def leave(self):
        if self.off: self.turn(-self.off)
    def tick(self):
        t=datetime.date.today()
        if t==self.day: return
        self.day=t; m=t.year*12+t.month-1+self.off; y,m=m//12,m%12+1; self.head.set_text(datetime.date(y,m,1).strftime('%B %Y'))
        try: iran=os.readlink('/etc/localtime').endswith('Tehran')
        except OSError: iran=False
        c=calendar.Calendar(5 if iran else 0); rest=(4,) if iran else (5,6)
        for x in self.grid.get_children(): x.destroy()
        for k,d in enumerate(c.iterweekdays()): l=label(calendar.day_abbr[d][:2],'dim day'); l.set_xalign(.5); self.grid.attach(l,k,0,1,1)
        for r,w in enumerate(c.monthdatescalendar(y,m)):
            for k,d in enumerate(w):
                l=label(str(d.day),'day'+(' today' if d==t else ' other' if d.month!=m else ' rest' if d.weekday() in rest else '')); l.set_xalign(.5); l.set_halign(Gtk.Align.CENTER); l.set_size_request(28,-1); self.grid.attach(l,k,r+1,1,1)
        self.grid.show_all()

class Notes(Card):
    NAME='Notes'; ICON='document-edit-symbolic'
    def build(self):
        self.t=typed(Gtk.TextView(wrap_mode=Gtk.WrapMode.WORD_CHAR)); self.b=self.t.get_buffer(); self.late=0
        try: self.b.set_text(open(NOTES).read())
        except OSError: pass
        self.b.connect('changed',self.changed); s=Gtk.ScrolledWindow(hscrollbar_policy=Gtk.PolicyType.NEVER); s.add(self.t); self.pack_start(s,True,True,0)
        self.hint=label('Tap to write','dim'); self.pack_end(self.hint,False,False,0); self.hint.set_no_show_all(True); self.hint.set_visible(not self.b.get_char_count())
    def changed(self,*_):
        self.hint.set_visible(not self.b.get_char_count())
        if self.late: GLib.source_remove(self.late)
        self.late=GLib.timeout_add(700,self.save)
    def save(self): self.late=0; write(NOTES,self.b.get_text(*self.b.get_bounds(),True)); return False
    def leave(self): self.late and (GLib.source_remove(self.late),self.save()); self.t.set_can_focus(False)

class Music(Card):
    """whatever plays (MPRIS): the browser, a player"""
    NAME='Music'; ICON='audio-x-generic-symbolic'; P='org.mpris.MediaPlayer2'
    def build(self):
        self.bus=Gio.bus_get_sync(Gio.BusType.SESSION,None); self.who=None; h=Gtk.Box(spacing=14); self.art=Gtk.Image(); self.art.set_pixel_size(64); h.pack_start(self.art,False,False,0)
        v=Gtk.Box(orientation=Gtk.Orientation.VERTICAL,spacing=2,valign=Gtk.Align.CENTER); self.a=label('','title',ellipsize=Pango.EllipsizeMode.END); self.b=label('','dim',ellipsize=Pango.EllipsizeMode.END); v.pack_start(self.a,False,False,0); v.pack_start(self.b,False,False,0); h.pack_start(v,True,True,0); self.pack_start(h,True,True,0)
        k=Gtk.Box(spacing=18,halign=Gtk.Align.CENTER); self.keys=k; self.play=flat('media-playback-start-symbolic',28,lambda: self.do('PlayPause'),'Play or pause')
        for x in(flat('media-skip-backward-symbolic',22,lambda: self.do('Previous'),'Previous'),self.play,flat('media-skip-forward-symbolic',22,lambda: self.do('Next'),'Next')): k.pack_start(x,False,False,0)
        self.pack_start(k,False,False,0)
        self.bus.signal_subscribe(None,'org.freedesktop.DBus.Properties','PropertiesChanged','/org/mpris/MediaPlayer2',None,0,lambda c,s,*_: self.look(s))
        self.bus.signal_subscribe('org.freedesktop.DBus','org.freedesktop.DBus','NameOwnerChanged',None,self.P,Gio.DBusSignalFlags.MATCH_ARG0_NAMESPACE,lambda *_: self.look()); self.look()
    def call(self,to,path,iface,m,arg,done):
        def end(b,r):
            try: v=b.call_finish(r).unpack()
            except GLib.Error: v=None
            done(v)
        self.bus.call(to,path,iface,m,arg,None,Gio.DBusCallFlags.NO_AUTO_START,2000,None,end)
    def look(self,who=None):
        """the one that spoke last, else any that is there"""
        def ask(n): self.call(n,'/org/mpris/MediaPlayer2','org.freedesktop.DBus.Properties','GetAll',GLib.Variant('(s)',(self.P+'.Player',)),lambda v: self.set(n,v[0]) if v else self.set(None,{}))
        if who: return ask(who)
        self.call('org.freedesktop.DBus','/org/freedesktop/DBus','org.freedesktop.DBus','ListNames',None,lambda v: (lambda n: ask(n[0]) if n else self.set(None,{}))([x for x in (v or [[]])[0] if x.startswith(self.P+'.')]))
    def do(self,m): self.who and self.call(self.who,'/org/mpris/MediaPlayer2',self.P+'.Player',m,None,lambda v: None)
    def set(self,who,v):
        self.who=who; m=v.get('Metadata') or {}; on=v.get('PlaybackStatus')=='Playing'; self.keys.set_sensitive(bool(who)); self.a.set_text(m.get('xesam:title') or ('Nothing playing' if not who else 'Unknown title')); self.b.set_text(', '.join(m.get('xesam:artist') or []))
        self.play.get_child().set_from_icon_name('media-playback-'+('pause' if on else 'start')+'-symbolic',Gtk.IconSize.DIALOG); self.play.get_child().set_pixel_size(28); u=m.get('mpris:artUrl') or ''
        try: self.art.set_from_pixbuf(GdkPixbuf.Pixbuf.new_from_file_at_scale(GLib.filename_from_uri(u)[0],64,64,True))
        except GLib.Error: self.art.set_from_icon_name('audio-x-generic-symbolic',Gtk.IconSize.DIALOG); self.art.set_pixel_size(44)

WIDGETS={'weather':Weather,'calendar':Calendar,'notes':Notes,'music':Music}

class Board(Gtk.Grid):
    """the chosen widgets in two columns (three when the tablet lies)"""
    def __init__(self,edit):
        super().__init__(column_homogeneous=True,column_spacing=14,row_spacing=14,margin_start=20,margin_end=20,margin_bottom=16); self.have={}; self.edit=edit; self.cols=2; self.connect('size-allocate',self.sized)
    def sized(self,_,a):
        n=3 if a.width>=1000 else 2
        if n!=self.cols: self.cols=n; GLib.idle_add(lambda: self.fill() and False)
    def fill(self):
        for c in self.get_children(): self.remove(c)
        for n in [n for n in self.have if n not in conf['widgets']]: self.have.pop(n).destroy()
        for k,n in enumerate(n for n in conf['widgets'] if n in WIDGETS):
            if n not in self.have:
                w=self.have[n]=WIDGETS[n](); g=Gtk.GestureLongPress.new(w); g.set_propagation_phase(Gtk.PropagationPhase.BUBBLE); g.connect('pressed',lambda *_: self.edit()); w.hold=g
            self.attach(self.have[n],k%self.cols,k//self.cols,1,1)
        self.show_all()
    def tick(self): [w.tick() for w in self.have.values()]
    def leave(self): [w.leave() for w in self.have.values()]

EMOJI='😀😁😂🤣😊😇🙂😉😍🥰😘😋😜🤪🤔🤗🤫😐🙄😏😴😌😔😢😭😤😠😡🤯😱😳🥺😎🥳🤒🤧🤮🥶🥵🤝👍👎👌✌🤞🙏👏🙌💪👋🤙👉👈👆👇✋🫶🫡🤷🤦👀🧠❤🧡💛💚💙💜🖤🤍💔💕💯🔥✨⭐🌟⚡💥🎉🎊🎁🎂🏆🥇⚽🎮🎵🎶🎧📷🎬📱💻⌨🔋🔌💡🔧🔨⚙🔒🔑🔍📌📎📝📚📖📅⏰⏳✅❌❗❓⚠🚫♻➕➖➡⬅⬆⬇🔄🏠🏢🏥🚗🚕🚌🚲✈🚀⛵🗺🌍🌙☀⛅☁🌧⛈❄🌈🌊🌸🌹🌻🌲🌴🍀🍎🍊🍋🍉🍇🍓🍑🥑🍅🌶🍞🧀🍕🍔🍟🌮🍣🍚🍰🍫🍪☕🍵🥤🐶🐱🐭🐰🦊🐻🐼🐯🦁🐸🐵🐔🐧🐦🦋🐝🐢🐟🐬'
class KeyRow(Gtk.Window):
    """Paste, Emoji and Hide over the on-screen keyboard. On the BOTTOM layer: the keyboard then has its place first and this lies on top of it, and the app gets what is left"""
    def __init__(self,paste,hide,css):
        super().__init__(); self.get_style_context().add_class('keyrow'); L.init_for_window(self); L.set_namespace(self,'q78-keyrow'); L.set_layer(self,L.Layer.BOTTOM); L.set_keyboard_mode(self,L.KeyboardMode.NONE); self.paste=paste
        for e in(L.Edge.BOTTOM,L.Edge.LEFT,L.Edge.RIGHT): L.set_anchor(self,e,True)
        L.auto_exclusive_zone_enable(self); v=Gtk.Box(orientation=Gtk.Orientation.VERTICAL); self.add(v); self.more=None; self.v=v; h=Gtk.Box(spacing=8,homogeneous=True,margin=4)
        for t,i,do in(('Paste','edit-paste-symbolic',paste),('Emoji','face-smile-symbolic',self.emoji),('Hide','go-down-symbolic',hide)):
            b=Gtk.Button(); x=Gtk.Box(spacing=8,halign=Gtk.Align.CENTER); x.pack_start(icon(i,18),False,False,0); x.pack_start(label(t),False,False,0); b.add(x); b.set_can_focus(False); b.connect('clicked',lambda _,do=do: do()); h.pack_start(b,True,True,0)
        v.pack_end(h,False,False,0); v.show_all()
    def emoji(self):
        if self.more: self.more.set_visible(not self.more.get_visible())
        else:
            f=Gtk.FlowBox(homogeneous=True,selection_mode=Gtk.SelectionMode.NONE,min_children_per_line=10,max_children_per_line=20); f.get_style_context().add_class('emoji')
            for c in EMOJI: b=Gtk.Button(label=c); b.set_can_focus(False); b.connect('clicked',lambda _,c=c: self.put(c)); f.add(b)
            self.more=Gtk.ScrolledWindow(hscrollbar_policy=Gtk.PolicyType.NEVER); self.more.set_size_request(-1,190); self.more.add(f); self.v.pack_start(self.more,False,False,0); self.more.show_all()
        self.resize(1,1)
    def put(self,c):
        """typed by way of the clipboard; the text that was copied before comes back"""
        def go():
            old=subprocess.run(['wl-paste','-n','-t','text/plain;charset=utf-8'],capture_output=True,timeout=2)
            copy=lambda b: subprocess.run(['wl-copy'],input=b,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,timeout=2)
            copy(c.encode()); time.sleep(.12); GLib.idle_add(lambda: self.paste() and False); time.sleep(.6)
            if old.returncode==0 and old.stdout: copy(old.stdout)
        threading.Thread(target=go,daemon=True).start()
    def up(self,on):
        if self.more: self.more.hide()
        self.set_visible(on)

def blur(path):
    """a small soft copy of the wallpaper, for behind the terminal; made once per wallpaper"""
    out=CACHE+'/blur.png'; mark=CACHE+'/blur.of'; now=f'{path} {os.path.getmtime(path)} 5'
    try:
        if os.path.exists(out) and open(mark).read()==now: return out
    except OSError: pass
    B=GdkPixbuf.InterpType.BILINEAR; p=GdkPixbuf.Pixbuf.new_from_file(path); w,h=p.get_width(),p.get_height(); k=40/min(w,h)
    for s in(1,2,1,4,1,8): p=p.scale_simple(max(1,round(w*k*s)),max(1,round(h*k*s)),B)
    os.makedirs(CACHE,exist_ok=True); new=f'{out}.{threading.get_ident()}'; p.savev(new,'png',[],[]); os.replace(new,out); write(mark,now); return out
