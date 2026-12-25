#!/usr/bin/python3 -I
"""merge.py PORT TREE : three-way merge of the tablet's files into a public kernel tree; stops if a human is needed"""
import os,re,subprocess,sys,shutil
P,T=sys.argv[1:]; bad=[]; n=dict(merged=0,added=0,upstream=0)
for r,_,fs in os.walk(P+'/tablet'):
    for f in fs:
        t=os.path.join(r,f); rel=os.path.relpath(t,P+'/tablet'); b=f'{P}/base/{rel}'; d=f'{T}/{rel}'
        if not os.path.exists(b):
            if os.path.exists(d): n['upstream']+=1; print('now part of the public kernel, its version is used:',rel)
            else: os.makedirs(os.path.dirname(d),exist_ok=True); shutil.copy(t,d); n['added']+=1
        elif not os.path.exists(d): bad.append(rel+' (moved or removed)')
        else:
            x=subprocess.run(['git','merge-file','-p',d,b,t],stdout=subprocess.PIPE)
            sym=lambda q:set(re.findall(r'(?:^config |CONFIG_)(\w+)',open(q).read(),re.M))
            if x.returncode and os.path.basename(rel) in('Kconfig','Makefile') and sym(t)-sym(b)<=sym(d): n['upstream']+=1; print('already listed in the public kernel:',rel)
            elif x.returncode: bad.append(rel+f' ({x.returncode} conflicts)')
            else: open(d,'wb').write(x.stdout); n['merged']+=1
print(n)
if bad: print('NEEDS A HUMAN:\n  '+'\n  '.join(bad)); sys.exit(1)
