"""Independent check of the FAB FILES: rasterise the copper Gerbers, find connected copper, join layers at drilled
holes, and compare with the intended netlist. Usage: gerber_verify.py gerbers.zip circuit.json board.circuit.tsx"""
import sys, json, re, zipfile, tempfile, os, math
import numpy as np
from PIL import Image
from scipy import ndimage
from pygerber.gerberx3.api.v2 import GerberFile
Image.MAX_IMAGE_PIXELS=None
DPMM=50; CLEAR=0.18
zp,cjp,src=sys.argv[1:4]
tmp=tempfile.mkdtemp(); zipfile.ZipFile(zp).extractall(tmp)
def layer(name):
    p=GerberFile.from_file(os.path.join(tmp,name)).parse(); i=p.get_info()
    out=os.path.join(tmp,name+'.png'); p.render_raster(out,dpmm=DPMM)
    im=np.array(Image.open(out).convert('L'))>40
    return im,(float(i.min_x_mm),float(i.max_y_mm))
def px(frame,x,y): return int(round((frame[1]-y)*DPMM)),int(round((x-frame[0])*DPMM))
layers={n:layer(n) for n in ('F_Cu.gbr','B_Cu.gbr')}
# drill hits
hits=[];dia={};t=None
for ln in open(os.path.join(tmp,'drill-L1-L2.drl')):
    m=re.match(r'T(\d+)C([\d.]+)',ln)
    if m: dia[m.group(1)]=float(m.group(2)); continue
    m=re.match(r'T(\d+)\s*$',ln)
    if m: t=m.group(1); continue
    m=re.match(r'X(-?[\d.]+)Y(-?[\d.]+)',ln)
    if m: hits.append((float(m.group(1)),float(m.group(2)),dia[t]))
def analyse(grow):
    par={}
    def f(a):
        par.setdefault(a,a)
        while par[a]!=a: par[a]=par[par[a]]; a=par[a]
        return a
    lab={}
    for n,(im,fr) in layers.items():
        m=ndimage.binary_dilation(im,iterations=grow) if grow else im
        lab[n]=(ndimage.label(m,structure=np.ones((3,3)))[0],fr)
    def at(n,x,y):
        l,fr=lab[n]; r,c=px(fr,x,y)
        return l[r,c] if 0<=r<l.shape[0] and 0<=c<l.shape[1] else 0
    miss=0
    for x,y,d in hits:
        a,b=at('F_Cu.gbr',x,y),at('B_Cu.gbr',x,y)
        if not a or not b: miss+=1; continue
        par[f(('F',a))]=f(('B',b))
    return f,at,miss
cj=json.load(open(cjp)); by=lambda t:[e for e in cj if e['type']==t]
comp={c['source_component_id']:c['name'] for c in by('source_component')}
sport={p['source_port_id']:p for p in by('source_port')}; pport={p['pcb_port_id']:p for p in by('pcb_port')}
pads={}
for h in by('pcb_plated_hole'):
    if h.get('pcb_port_id') in pport:
        sp=sport[pport[h['pcb_port_id']]['source_port_id']]; pads[comp[sp['source_component_id']]+'.pin'+str(sp['pin_number'])]=(h['x'],h['y'])
s=open(src).read(); body=s[s.index('const nets'):s.index('const power')]
labels={}
for m in re.finditer(r'const (esp[LR]) = \{([^}]*)\}',s):
    for k,v in re.findall(r'(pin\d+): "(\w+)"',m.group(2)): labels[(m.group(1).upper(),v)]=k
want={}
for net,lst in re.findall(r'(\w+): \[([^\]]*)\]',body,re.S):
    want[net]={c+'.'+labels.get((c,p),p) for c,p in (q.split('.') for q in re.findall(r'"([\w.]+)"',lst))}
def groups(grow):
    f,at,miss=analyse(grow); g={}
    for n,(x,y) in pads.items():
        a=at('F_Cu.gbr',x,y)
        g.setdefault(f(('F',a)) if a else ('none',n),set()).add(n)
    return g,miss
g,miss=groups(0); ok=True
print('pads',len(pads),'| drill hits',len(hits),'| hits without copper on both layers',miss,'| hole sizes',sorted(set(dia.values())))
if miss: ok=False
allp=set().union(*want.values())
for net,sset in want.items():
    m=[x for x in g.values() if x&sset]
    if len(m)!=1 or m[0]!=sset: ok=False; print('MISMATCH',net,'missing',sorted(sset-m[0]) if m else sset,'extra',sorted(set().union(*m)-sset))
unl=[sorted(x) for x in g.values() if not (x&allp)]
print('nets',len(want),'pins',len(allp),'| pads not in any net:',sorted(sum(unl,[])))
f,at,_=analyse(0)
name_of={}
for net,sset in want.items():
    x,y=pads[next(iter(sset))]; name_of[f(('F',at('F_Cu.gbr',x,y)))]=net
worst=[]
for n,(im,fr) in layers.items():
    l,_=ndimage.label(im,structure=np.ones((3,3))); k='F' if n[0]=='F' else 'B'
    ids=np.unique(l)[1:]; root={i:f((k,i)) for i in ids}
    gid={r:j+1 for j,r in enumerate(sorted(set(root.values()),key=str))}
    lut=np.zeros(l.max()+1,int)
    for i in ids: lut[i]=gid[root[i]]
    gm=lut[l]
    for r,j in gid.items():
        other=(gm>0)&(gm!=j)
        if not (gm==j).any() or not other.any(): continue
        d=ndimage.distance_transform_edt(gm!=j); dd=np.where(other,d,1e9); pos=np.unravel_index(dd.argmin(),dd.shape)
        r2=[q for q,jj in gid.items() if jj==gm[pos]][0]
        worst.append((dd[pos]/DPMM,n[:4],name_of.get(r,'?'),name_of.get(r2,'?'),round(fr[0]+pos[1]/DPMM,2),round(fr[1]-pos[0]/DPMM,2)))
worst.sort(); mg=worst[0][0]
print('smallest copper gaps between different nets (mm, layer, netA, netB, x, y):')
for w in worst[:6]: print('   %.3f'%w[0],*w[1:])
bad=mg<CLEAR
print('RESULT','PASS' if ok and not bad else 'FAIL','(gap limit %.2f mm, raster step %.3f mm)'%(CLEAR,1/DPMM))
