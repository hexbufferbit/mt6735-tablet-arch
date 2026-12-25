#!/usr/bin/python3
"""make.py : writes us.yaml and ir.yaml, the Q78 on-screen keyboard: a whole PC keyboard, 16 keys wide,
with Ins/Home/PgUp/PgDn/End/Del down the right side and a language key next to Alt."""
import os
U,H=50,46
ROWS={'us':(["` 1 2 3 4 5 6 7 8 9 0 - =","q w e r t y u i o p [ ] \\","a s d f g h j k l ; '","z x c v b n m , . /"],
            ["~ ! @ # $ % ^ & * ( ) _ +","Q W E R T Y U I O P { } |","A S D F G H J K L : \"","Z X C V B N M < > ?"]),
      'ir':(["` ۱ ۲ ۳ ۴ ۵ ۶ ۷ ۸ ۹ ۰ - =","ض ص ث ق ف غ ع ه خ ح ج چ \\","ش س ی ب ل ا ت ن م ک گ","ظ ط ز ر ذ د پ و . /"],
            ["÷ ! ٬ ٫ ﷼ ٪ × ، * ) ( ـ +","ْ ٌ ٍ ً ُ ِ َ ّ ] [ } { |","ؤ ئ ي إ أ آ ة » « : ؛","ك ٓ ژ ٰ zwnj ٔ ء > < ؟"])}
q=lambda s:'"'+s.replace('\\','\\\\').replace('"','\\"')+'"'
def view(r):
    k=[x.split() for x in r]
    return [["Esc"]+[f"F{i}" for i in range(1,13)]+["Ins"], k[0]+["BackSpace","Home"], ["Tab"]+k[1]+["PgUp"],
            ["Caps"]+k[2]+["Return","PgDn"], ["Shift"]+k[3]+["↑","Menu","End"], ["Ctrl","Super","Alt","preferences","space","←","↓","→","Del"]]
def make(name):
    base,up=ROWS[name]; o=lambda w,h=H: f"{{ width: {w*U:g}, height: {h} }}"
    y=f"# Q78 keyboard ({name}); written by make.py, change it there\n---\noutlines:\n"
    for n,w in (('default',1),('fn',16/14),('wide15',1.5),('wide175',1.75),('wide2',2),('enter',2.25),('wide3',3),('space',6.5),('side',1)): y+=f"    {n}: {o(w)}\n"
    y+="views:\n"
    for vn,r in (('base',base),('upper',up)):
        y+=f"    {vn}:\n"+"".join("        - "+q(" ".join(row))+"\n" for row in view(r))
    y+="buttons:\n"
    def b(n,**k):
        nonlocal y; y+=f"    {q(n)}:\n"+"".join(f"        {a}: {q(v)}\n" for a,v in k.items())
    for i in range(1,13): b(f"F{i}",outline="fn",keysym=f"F{i}")
    b("Esc",outline="fn",keysym="Escape"); b("Ins",outline="fn",keysym="Insert")
    b("BackSpace",outline="wide2",label="Backspace",action="erase"); b("Tab",outline="wide15",keysym="Tab")
    b("\\",outline="wide15"); b("|",outline="wide15")
    for n,l,ol in (("Caps","Caps","wide175"),("Shift","Shift","wide3")):
        y+=f'    {n}:\n        outline: "{ol}"\n        label: "{l}"\n        action:\n            locking:\n                lock_view: "upper"\n                unlock_view: "base"\n'
    b("Return",outline="enter",label="Enter",keysym="Return")
    b("Ctrl",outline="wide15",modifier="Control",label="Ctrl"); b("Super",outline="wide15",modifier="Mod4",label="Super"); b("Alt",outline="wide15",modifier="Alt",label="Alt")
    b("preferences",outline="side",action="show_prefs",icon="keyboard-mode-symbolic"); b("space",outline="space",text=" ",label="Space")
    for n,k in (("↑","Up"),("↓","Down"),("←","Left"),("→","Right")): b(n,keysym=k)
    for n,k in (("Home","Home"),("End","End"),("Del","Delete"),("PgUp","Page_Up"),("PgDn","Page_Down")): b(n,outline="side",keysym=k)
    b("Menu",keysym="Menu",label="☰")
    if name=='us':
        for c in "abcdefghijklmnopqrstuvwxyz": b(c,label=c.upper(),text=c)
    else: b("zwnj",label="ZWNJ",text="\u200c")
    return y
d=os.path.dirname(os.path.abspath(__file__))
for n in ROWS: open(f"{d}/{n}.yaml","w").write(make(n))
