#!/usr/bin/python3
# cal.py : full-screen crosses; logs where each tap lands (surface pixels) next to where the cross is
import gi,sys,time
gi.require_version('Gtk','3.0'); gi.require_version('GtkLayerShell','0.1')
from gi.repository import Gtk,Gdk,GtkLayerShell as L,GLib
P=[(x,y) for y in (80,360,640,920,1200) for x in (60,400,740)]*2
w=Gtk.Window(); L.init_for_window(w); L.set_layer(w,L.Layer.OVERLAY)
for e in (L.Edge.TOP,L.Edge.BOTTOM,L.Edge.LEFT,L.Edge.RIGHT): L.set_anchor(w,e,True)
L.set_exclusive_zone(w,-1); d=Gtk.DrawingArea(); w.add(d); n=[0]; out=open('/tmp/cal.log','a',buffering=1)
def draw(_,c):
    a=d.get_allocation(); c.set_source_rgb(.08,.08,.1); c.paint()
    if n[0]>=len(P):
        c.set_source_rgb(.3,.9,.4); c.set_font_size(48); c.move_to(250,640); c.show_text('Done, thanks'); return
    x,y=P[n[0]]; c.set_source_rgb(1,1,1); c.set_line_width(3)
    c.move_to(x-40,y); c.line_to(x+40,y); c.move_to(x,y-40); c.line_to(x,y+40); c.stroke(); c.arc(x,y,14,0,6.3); c.stroke()
    c.set_source_rgb(1,.3,.3); c.arc(x,y,3,0,6.3); c.fill()
    c.set_source_rgb(.7,.7,.7); c.set_font_size(30); c.move_to(170,560 if y>700 or y<500 else 300); c.show_text(f'Tap the centre of the cross  {n[0]+1}/{len(P)}')
    if n[0]==0: out.write(f'size {a.width} {a.height}\n')
def touch(_,e):
    if e.type==Gdk.EventType.TOUCH_END and n[0]<len(P):
        out.write(f"{P[n[0]][0]} {P[n[0]][1]} {e.x:.1f} {e.y:.1f} {time.time()%1000:.3f}\n"); n[0]+=1; d.queue_draw()
        if n[0]>=len(P): out.write('END\n'); GLib.timeout_add(2500,Gtk.main_quit)
    return True
d.add_events(Gdk.EventMask.TOUCH_MASK); d.connect('draw',draw); d.connect('touch-event',touch); w.show_all(); Gtk.main()
