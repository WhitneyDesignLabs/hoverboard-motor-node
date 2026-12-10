import json, sys, math, re, itertools
cj=json.load(open(sys.argv[1]))
by=lambda t:[e for e in cj if e['type']==t]
comp={c['source_component_id']:c['name'] for c in by('source_component')}
sport={p['source_port_id']:p for p in by('source_port')}
pport={p['pcb_port_id']:p for p in by('pcb_port')}
holes=by('pcb_plated_hole')
def pname(h):
    if not h.get('pcb_port_id') or h['pcb_port_id'] not in pport: return 'MH@%.1f,%.1f'%(h['x'],h['y'])
    sp=sport[pport[h['pcb_port_id']]['source_port_id']]
    return comp[sp['source_component_id']]+'.pin'+str(sp.get('pin_number'))
pads=[(pname(h),h['x'],h['y'],max(h.get('outer_diameter',0),h.get('outer_width',0),h.get('rect_pad_width',0))/2,h.get('hole_diameter',0)) for h in holes]
print(len(pads),'pads; hole sizes',sorted(set(round(p[4],2) for p in pads)),'pad radii',sorted(set(round(p[3],2) for p in pads)))
par={}
def f(a):
    par.setdefault(a,a)
    while par[a]!=a: par[a]=par[par[a]]; a=par[a]
    return a
def u(a,b): par[f(a)]=f(b)
segs=[]
for ti,t in enumerate(by('pcb_trace')):
    r=[dict(q, x=q['start']['x'], y=q['start']['y']) if 'x' not in q else q for q in t['route']]
    for i,p in enumerate(r):
        u(('t',ti,0),('t',ti,i))
        for (n,x,y,rad,_) in pads:
            if math.hypot(p['x']-x,p['y']-y)<=rad: u(('t',ti,i),('pad',n))
        if i and r[i-1].get('route_type')=='wire' and p.get('route_type')=='wire' and r[i-1].get('layer')==p.get('layer'):
            segs.append((ti,p['layer'],r[i-1]['x'],r[i-1]['y'],p['x'],p['y'],p.get('width',0.4)))
# trace-trace joins: endpoints of one trace lying on another same-layer segment
def dps(px,py,a):
    _,_,x1,y1,x2,y2,_=a; dx,dy=x2-x1,y2-y1; L=dx*dx+dy*dy
    t=0 if L==0 else max(0,min(1,((px-x1)*dx+(py-y1)*dy)/L)); return math.hypot(px-x1-t*dx,py-y1-t*dy)
def dss(a,b):
    return min(dps(a[2],a[3],b),dps(a[4],a[5],b),dps(b[2],b[3],a),dps(b[4],b[5],a)) if not cross(a,b) else 0
def cross(a,b):
    def o(ax,ay,bx,by,cx,cy): return (bx-ax)*(cy-ay)-(by-ay)*(cx-ax)
    d1=o(b[2],b[3],b[4],b[5],a[2],a[3]); d2=o(b[2],b[3],b[4],b[5],a[4],a[5]); d3=o(a[2],a[3],a[4],a[5],b[2],b[3]); d4=o(a[2],a[3],a[4],a[5],b[4],b[5])
    return d1*d2<0 and d3*d4<0
for a,b in itertools.combinations(segs,2):
    if a[0]!=b[0] and a[1]==b[1] and dss(a,b)<1e-3: u(('t',a[0],0),('t',b[0],0))
groups={}
for (n,*_ ) in pads: groups.setdefault(f(('pad',n)),set()).add(n)
src=open(sys.argv[2]).read(); body=src[src.index('const nets'):src.index('const power')]
labels={}
for m in re.finditer(r'const (esp[LR]) = \{([^}]*)\}',src):
    for k,v in re.findall(r'(pin\d+): "(\w+)"',m.group(2)): labels[(m.group(1).upper(),v)]=k
want={}
for net,lst in re.findall(r'(\w+): \[([^\]]*)\]',body,re.S):
    s=set()
    for p in re.findall(r'"([\w.]+)"',lst):
        c,pin=p.split('.'); s.add(c+'.'+labels.get((c,pin),pin))
    want[net]=s
got=sorted(map(frozenset,groups.values()),key=lambda s:-len(s))
ok=True
for net,s in want.items():
    m=[g for g in got if g&s]
    if len(m)!=1 or m[0]!=s: ok=False; print('MISMATCH',net,'want',sorted(s),'got',[sorted(g) for g in m])
used=set().union(*want.values())
stray=[sorted(g) for g in got if len(g)>1 and not (g&used)]
print('nets checked',len(want),'| pins in nets',len(used),'| stray groups',stray)
# clearance: different-group copper on same layer
mind=9
for a,b in itertools.combinations(segs,2):
    if a[1]==b[1] and f(('t',a[0],0))!=f(('t',b[0],0)):
        d=dss(a,b)-a[6]/2-b[6]/2; mind=min(mind,d)
minp=9
for s in segs:
    for (n,x,y,rad,_) in pads:
        if f(('t',s[0],0))!=f(('pad',n)): minp=min(minp,dps(x,y,s)-rad-s[6]/2)
print('min trace-trace gap %.3f mm | min trace-pad gap %.3f mm | widths'%(mind,minp),sorted(set(s[6] for s in segs)))
print('RESULT','PASS' if ok and not stray and mind>=0.15 and minp>=0.15 else 'FAIL')
